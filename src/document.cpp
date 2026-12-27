#include "document.h"
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
Document::Document(QObject* parent)
    : QObject(parent)
{
    textFont.setPixelSize(24);
}
void Document::reset(const QImage& source, const QSizeF& size, const QPoint& origin)
{
    ++revision;
    windowFrames.clear();
    selected = -1;
    history.clear();
    renderedCount = 0;
    composite = {};
    image = source;
    image.setDevicePixelRatio(1);
    logicalSize = size;
    desktopOrigin = origin;
    selection = {};
    marks.clear();
    undone.clear();
    clearResultData();
    tool = Select;
    emit resultsChanged();
    emit selectionChanged();
    emit changed();
}
QPoint Document::pixelAt(QPointF logical) const
{
    if (image.isNull() || logicalSize.isEmpty())
        return { -1, -1 };
    // Sample the pixel under the pointer, even in the last fraction of a logical pixel.
    return { qFloor(logical.x() * image.width() / logicalSize.width()),
        qFloor(logical.y() * image.height() / logicalSize.height()) };
}
QRect Document::pixelRect(const QRectF& logical) const
{
    if (image.isNull() || logicalSize.isEmpty())
        return {};
    const auto r = logical.normalized().intersected(QRectF(QPointF(), logicalSize));
    const qreal sx = image.width() / logicalSize.width(), sy = image.height() / logicalSize.height();
    // Round both edges consistently. Expanding outwards picks up a neighbouring
    // pixel when both edges land at a fractional coordinate.
    const int left = qRound(r.left() * sx), top = qRound(r.top() * sy);
    return QRect(left, top, qRound(r.right() * sx) - left, qRound(r.bottom() * sy) - top)
        .intersected(image.rect());
}
namespace
{
QBrush pixelatedBrush(const QImage& base, const QSizeF& size)
{
    if (base.isNull() || size.isEmpty())
        return {};
    constexpr qreal cellSize = 12; // Logical pixels; the grid stays fixed across strokes and display scales.
    const auto sample = base.scaled(qMax(1, qCeil(size.width() / cellSize)),
        qMax(1, qCeil(size.height() / cellSize)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QBrush brush(sample);
    brush.setTransform(QTransform::fromScale(size.width() / sample.width(), size.height() / sample.height()));
    return brush;
}
}
void paintMark(QPainter& p, const Mark& m, const QBrush& mosaic)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (!m.clip.isEmpty())
        p.setClipRect(m.clip, Qt::IntersectClip);
    p.setPen(QPen(m.kind == Mark::Mosaic ? mosaic : QBrush(m.color), m.width, Qt::SolidLine, Qt::RoundCap,
        Qt::RoundJoin));
    if (m.kind == Mark::Mosaic)
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    const QRectF box = QRectF(m.start, m.end).normalized();
    switch (m.kind) {
    case Mark::Pen:
    case Mark::Mosaic:
        if (m.path.elementCount() <= 1)
            p.drawPoint(m.start);
        else
            p.drawPath(m.path);
        break;
    case Mark::Line:
        p.drawLine(m.start, m.end);
        break;
    case Mark::Redact:
        p.fillRect(box, Qt::black);
        break;
    case Mark::Text: {
        auto f = m.font;
        if (f.pixelSize() <= 0)
            f.setPixelSize(24);
        p.setFont(f);
        p.drawText(m.start, m.text);
        break;
    }
    }
    p.restore();
}
QImage Document::rendered() const
{
    if (image.isNull() || logicalSize.isEmpty())
        return {};
    if (marks.isEmpty())
        return image;
    if (composite.isNull())
        composite = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // Append only the new strokes. Earlier edits invalidate the dependent mosaic samples.
    while (renderedCount < marks.size()) {
        const auto& mark = marks.at(renderedCount++);
        const auto brush = mark.kind == Mark::Mosaic ? pixelatedBrush(composite, logicalSize) : QBrush();
        QPainter painter(&composite);
        painter.scale(image.width() / logicalSize.width(), image.height() / logicalSize.height());
        paintMark(painter, mark, brush);
    }
    return composite;
}
QBrush Document::mosaicBrush() const
{
    return pixelatedBrush(rendered(), logicalSize);
}
QImage Document::crop() const
{
    const auto pixels = pixelRect(selection);
    if (selection.isEmpty() || pixels.isEmpty())
        return {};
    const auto frame = rendered();
    if (pixels == frame.rect())
        return frame;
    return frame.copy(pixels).convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
void Document::invalidateContent()
{
    ++revision;
    clearResultData();
    emit resultsChanged();
    emit changed();
}
void Document::commit(const Change& change)
{
    history.append(change);
    undone.clear();
    apply(change, true);
}
void Document::apply(const Change& change, bool forward)
{
    if (change.index < renderedCount) {
        composite = {};
        renderedCount = 0;
    }
    const auto& from = forward ? change.before : change.after;
    const auto& to = forward ? change.after : change.before;
    if (from)
        marks.removeAt(change.index);
    if (to)
        marks.insert(change.index, *to);
    selected = from && to && tool == Select ? change.index : -1;
    invalidateContent();
}
void Document::addMark(const Mark& mark)
{
    // A click with the rectangle tool has no area and must not block live capture.
    if (mark.kind == Mark::Redact && mark.bounds().isEmpty())
        return;
    commit({ int(marks.size()), {}, mark });
}
void Document::updateMark(const Mark& value)
{
    if (currentMark() && value != *currentMark())
        commit({ selected, *currentMark(), value });
}
void Document::removeMark()
{
    if (currentMark())
        commit({ selected, *currentMark(), {} });
}
void Document::undo()
{
    if (history.isEmpty())
        return;
    const auto change = history.takeLast();
    undone.append(change);
    apply(change, false);
}
void Document::redo()
{
    if (undone.isEmpty())
        return;
    const auto change = undone.takeLast();
    history.append(change);
    apply(change, true);
}
bool Document::hasMasks() const
{
    return std::any_of(marks.begin(), marks.end(), [this](const auto& m) {
        return (m.kind == Mark::Redact || m.kind == Mark::Mosaic) && selection.intersects(m.bounds());
    });
}
bool Document::selectAt(QPointF point, bool cycle)
{
    const int count = marks.size();
    const int first = cycle && selected >= 0 ? selected - 1 : count - 1;
    int found = -1;
    if (selection.contains(point)) {
        for (int i = 0; i < count; ++i) {
            const int index = (first - i + count) % count;
            if (marks.at(index).hits(point)) {
                found = index;
                break;
            }
        }
    }
    if (selected != found) {
        selected = found;
        emit changed();
    }
    return selected >= 0;
}
void Document::deselect()
{
    if (selected < 0)
        return;
    selected = -1;
    emit changed();
}
void Document::clearResultData()
{
    blocks.clear();
    qrResult = false;
    descriptionText.clear();
    textRegion = {};
    showTranslation = false;
}
bool Document::hasTranslation() const
{
    return std::any_of(
        blocks.begin(), blocks.end(), [](const TextBlock& block) { return !block.translation.isEmpty(); });
}
void Document::setTextBlocks(const QList<TextBlock>& value, bool translated)
{
    blocks = value;
    textRegion = blocks.isEmpty() ? QRectF() : selection;
    showTranslation = translated && hasTranslation();
    selected = -1;
    tool = blocks.isEmpty() ? Select : ReadText;
    emit resultsChanged();
    emit changed();
}
void Document::setDescription(const QString& value, bool qr)
{
    qrResult = qr && !value.isEmpty();
    descriptionText = value;
    emit resultsChanged();
    emit changed();
}
void Document::clearDescription()
{
    if (descriptionText.isEmpty())
        return;
    setDescription({});
}
void Document::clearTranslations()
{
    if (!hasTranslation())
        return;
    for (auto& block : blocks)
        block.translation.clear();
    showTranslation = false;
    emit resultsChanged();
    emit changed();
}
void Document::setTranslationVisible(bool translated)
{
    if (translated && !hasTranslation())
        return;
    showTranslation = translated;
    selected = -1;
    tool = ReadText;
    emit resultsChanged();
    emit changed();
}
QString Document::readableText() const
{
    QStringList lines;
    for (const auto& block : blocks)
        lines << (showTranslation && !block.translation.isEmpty() ? block.translation : block.source);
    return lines.join('\n');
}
void Document::setSelection(const QRectF& r)
{
    const auto bounded = r.normalized().intersected(QRectF(QPointF(), logicalSize));
    if (bounded == selection)
        return;
    ++revision;
    selection = bounded;
    selected = -1;
    clearResultData();
    emit resultsChanged();
    emit selectionChanged();
    emit changed();
}
void Document::setTool(Tool value)
{
    if (tool == value)
        return;
    selected = -1;
    tool = value;
    emit changed();
}
QImage Document::stitch(const QList<QImage>& images, bool horizontal, int gap, const QSize& maximumSize)
{
    if (images.isEmpty())
        return {};
    qint64 w = 0, h = 0;
    for (const auto& i : images) {
        if (i.isNull())
            return {};
        if (horizontal) {
            w += i.width();
            h = qMax(h, qint64(i.height()));
        } else {
            h += i.height();
            w = qMax(w, qint64(i.width()));
        }
    }
    if (horizontal)
        w += qint64(qMax(0, gap)) * (images.size() - 1);
    else
        h += qint64(qMax(0, gap)) * (images.size() - 1);
    if (w < 1 || h < 1 || w > 32768 || h > 32768 || w * h > 100000000)
        return {};
    const QSize fullSize { int(w), int(h) };
    auto outputSize = maximumSize.isEmpty() ? fullSize : fullSize.scaled(maximumSize, Qt::KeepAspectRatio);
    outputSize.setWidth(qMax(1, outputSize.width()));
    outputSize.setHeight(qMax(1, outputSize.height()));
    QImage result(outputSize, QImage::Format_ARGB32_Premultiplied);
    if (result.isNull())
        return {};
    result.fill(Qt::white);
    QPainter p(&result);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(qreal(outputSize.width()) / w, qreal(outputSize.height()) / h);
    QPoint pos;
    for (const auto& i : images) {
        p.drawImage(QRectF(pos, i.size()), i, i.rect());
        pos += horizontal ? QPoint(i.width() + qMax(0, gap), 0) : QPoint(0, i.height() + qMax(0, gap));
    }
    return result;
}
