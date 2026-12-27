#include "overlay.h"
#include "annotationinput.h"
#include "editortoolbar.h"
#include "readingpanel.h"
#include "textoverlay.h"
#include <LayerShellQt/Window>
#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QWindow>
#include <functional>
namespace
{
QRectF sizeBadge(const QRectF& selection)
{
    return { selection.left(), qMax(8., selection.top() - 34), 160, 28 };
}
QList<QPointF> handles(const QRectF& r)
{
    return { r.topLeft(), { r.center().x(), r.top() }, r.topRight(), { r.right(), r.center().y() },
        r.bottomRight(), { r.center().x(), r.bottom() }, r.bottomLeft(), { r.left(), r.center().y() } };
}
}
Overlay::Overlay(Document* d, QScreen* screen, bool demo)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , doc(d)
{
    setWindowTitle("Mokou Screenshot · 框选与编辑");
    setObjectName("captureOverlay");
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_DeleteOnClose);
    offset = screen->geometry().topLeft() - doc->desktopOrigin;
    resize(screen->size());
    winId();
    windowHandle()->setScreen(screen);
    if (!demo && QGuiApplication::platformName().startsWith("wayland")) {
        auto layer = LayerShellQt::Window::get(windowHandle());
        layer->setLayer(LayerShellQt::Window::LayerOverlay);
        layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop)
            | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
            | LayerShellQt::Window::AnchorRight);
        layer->setExclusiveZone(-1);
        layer->setScope("mokou-screenshot-capture");
        layer->setScreen(screen);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    }
    hint = new QLabel(this);
    hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    if (!doc->windowFrames.isEmpty())
        hint->setText("单击选窗口    拖动自由框选    Ctrl+A 选全屏    Esc 退出");
    else
        hint->setText("拖动框选    Ctrl+A 选全屏    Enter 保存并复制    Esc 退出");
    hint->setVisible(doc->showHints);
    hint->setStyleSheet("background:#1b252d;color:#dfe9e6;padding:12px 20px;border-radius:12px;");
    hint->adjustSize();
    hint->move(qMax(8, (width() - hint->width()) / 2), 28);
    buildToolbar();
    reading = new ReadingPanel(this);
    connect(reading, &ReadingPanel::dismissed, this, [this] {
        doc->clearDescription();
        setFocus();
        setStatus("已关闭结果 · Ctrl+C 复制 · Enter 保存");
    });
    connect(reading, &ReadingPanel::copied, this, [this] { setStatus("已复制结果到剪贴板"); });
    textLayer = new TextOverlay(this);
    connect(doc, &Document::resultsChanged, this, &Overlay::syncResults);
    connect(doc, &Document::changed, this, [this] {
        textLayer->setMergeParagraphs(doc->mergeParagraphs);
        if (readingOpacity != doc->readingOpacity)
            syncResults();
        textLayer->setReadingVisible(doc->tool == Document::ReadText && !doc->textBlocks().isEmpty());
        if (textInput)
            textInput->configure(doc->textFont, doc->textColor, doc->textBackgroundOpacity);
        layoutToolbar();
        updateCursor();
        if (!dragging)
            update();
    });
    auto shortcut = [this](QKeySequence key, std::function<void()> fn) {
        auto s = new QShortcut(key, this);
        connect(s, &QShortcut::activated, this, fn);
    };
    const auto canEdit = [this] { return !dragging && !drawing && markDrag == DragMark::None; };
    shortcut(QKeySequence::Undo, [d, canEdit] {
        if (canEdit())
            d->undo();
    });
    shortcut(QKeySequence::Redo, [d, canEdit] {
        if (canEdit())
            d->redo();
    });
    const QList<QPair<int, Document::Tool>> keys { { Qt::Key_S, Document::Select },
        { Qt::Key_B, Document::Pen }, { Qt::Key_L, Document::Line }, { Qt::Key_M, Document::Mosaic },
        { Qt::Key_D, Document::Redact }, { Qt::Key_T, Document::Text }, { Qt::Key_C, Document::Picker } };
    for (const auto& k : keys)
        shortcut(QKeySequence(k.first), [this, k] { chooseTool(k.second); });
    shortcut(QKeySequence(Qt::Key_P), [this] {
        if (!doc->selection.isEmpty() && !drawing && !dragging && markDrag == DragMark::None) {
            if (!bar->finishMarkEdit())
                return;
            finishText();
            emit pinRequested();
        }
    });
    syncResults();
}
void Overlay::buildToolbar()
{
    toolbarViewport = new QScrollArea(this);
    toolbarViewport->setObjectName("toolbarViewport");
    toolbarViewport->setCursor(Qt::ArrowCursor);
    toolbarViewport->setFrameShape(QFrame::NoFrame);
    toolbarViewport->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    toolbarViewport->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    toolbarViewport->viewport()->setAutoFillBackground(false);
    toolbarViewport->setStyleSheet(
        "QScrollArea{background:transparent;border:0;}"
        "QScrollBar:horizontal{background:#1b252d;height:6px;border:0;}"
        "QScrollBar::handle:horizontal{background:#617c72;min-width:24px;border-radius:3px;}"
        "QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal{width:0;}"
        "QScrollBar::add-page:horizontal,QScrollBar::sub-page:horizontal{background:transparent;}");
    bar = new EditorToolbar(doc, this);
    toolbarViewport->setWidget(bar);
    bar->setAutoFillBackground(false);
    connect(bar, &EditorToolbar::toolRequested, this, &Overlay::chooseTool);
    connect(bar, &EditorToolbar::pinRequested, this, [this] {
        finishText();
        emit pinRequested();
    });
    connect(bar, &EditorToolbar::copyRequested, this, [this] {
        finishText();
        emit copyRequested();
    });
    connect(bar, &EditorToolbar::scrollRequested, this, [this] {
        finishText();
        emit scrollRequested();
    });
    connect(bar, &EditorToolbar::qrRequested, this, [this] {
        finishText();
        emit qrRequested();
    });
    connect(bar, &EditorToolbar::ocrRequested, this, [this] {
        finishText();
        emit ocrRequested();
    });
    connect(bar, &EditorToolbar::translateRequested, this, [this] {
        finishText();
        emit translateRequested();
    });
    connect(bar, &EditorToolbar::describeRequested, this, [this] {
        finishText();
        emit describeRequested();
    });
    connect(bar, &EditorToolbar::collageRequested, this, [this] {
        finishText();
        emit collageRequested();
    });
    connect(bar, &EditorToolbar::settingsRequested, this, [this] {
        finishText();
        emit settingsRequested();
    });
    connect(bar, &EditorToolbar::recordRequested, this, [this](bool system, bool microphone) {
        finishText();
        emit recordRequested(system, microphone);
    });
    connect(bar, &EditorToolbar::copyTextRequested, this, [this] {
        const auto selected = textLayer->selectedText();
        QApplication::clipboard()->setText(textLayer->copyText(true));
        setStatus(selected.isEmpty() ? "已复制全部文字" : "已复制所选文字");
    });
    connect(bar, &EditorToolbar::accepted, this, &Overlay::acceptCapture);
    connect(bar, &EditorToolbar::canceled, this, &Overlay::canceled);
    connect(bar, &EditorToolbar::cancelRecognitionRequested, this, &Overlay::cancelRecognitionRequested);
    connect(bar, &EditorToolbar::preferencesChanged, this, &Overlay::preferencesChanged);
    connect(bar, &EditorToolbar::layoutChanged, this, &Overlay::layoutToolbar);
    toolbarViewport->hide();
}
void Overlay::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (hint) {
        hint->adjustSize();
        hint->move(qMax(8, (width() - hint->width()) / 2), 28);
    }
    if (bar)
        layoutToolbar();
    if (textLayer)
        syncResults();
}
void Overlay::layoutToolbar()
{
    const QRectF local = doc->selection.translated(-offset);
    QScreen* owner = nullptr;
    qreal largestArea = -1;
    for (auto screen : QGuiApplication::screens()) {
        const auto overlap
            = doc->selection.intersected(QRectF(screen->geometry().translated(-doc->desktopOrigin)));
        const qreal area = overlap.width() * overlap.height();
        if (area > largestArea) {
            largestArea = area;
            owner = screen;
        }
    }
    const bool visible = !doc->selection.isEmpty() && owner == windowHandle()->screen() && !dragging
        && !drawing && markDrag == DragMark::None;
    toolbarViewport->setVisible(visible);
    hint->setVisible(doc->showHints && doc->selection.isEmpty() && !dragging && !drawing);
    if (!visible) {
        bar->closeOptions();
        if (reading)
            reading->hide();
        return;
    }
    bar->adjustSize();
    const int available = qMax(1, width() - 16);
    toolbarViewport->setHorizontalScrollBarPolicy(
        bar->width() > available ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
    const int scrollHeight
        = bar->width() > available ? toolbarViewport->horizontalScrollBar()->sizeHint().height() : 0;
    toolbarViewport->resize(qMin(available, bar->width()), bar->height() + scrollHeight);
    const auto visiblePart = local.intersected(QRectF(rect()));
    const int x = qBound(8, qRound(visiblePart.right()) - toolbarViewport->width(),
        qMax(8, width() - toolbarViewport->width() - 8));
    int y = qRound(visiblePart.bottom()) + 16;
    if (y + toolbarViewport->height() > height() - 8)
        y = qRound(visiblePart.top()) - toolbarViewport->height() - 16;
    if (y < 8)
        y = height() - toolbarViewport->height() - 12;
    toolbarViewport->move(x, qMax(8, y));
    toolbarViewport->raise();
    layoutReadingPanel();
    bar->positionOptions();
}
void Overlay::setStatus(const QString& s)
{
    bar->setStatus(s);
}
void Overlay::setRecognitionBusy(bool busy)
{
    recognitionBusy = busy;
    bar->setBusy(busy);
}
QPointF Overlay::docPoint(const QPointF& p) const
{
    auto value = p + offset;
    return { qBound(0.0, value.x(), doc->logicalSize.width()),
        qBound(0.0, value.y(), doc->logicalSize.height()) };
}
int Overlay::hitEdges(const QPointF& p) const
{
    const auto& r = doc->selection;
    if (r.isEmpty() || !r.adjusted(-9, -9, 9, 9).contains(p))
        return 0;
    // For narrow selections the two hit areas can overlap. Keep the centre draggable.
    const auto edge = [](qreal pos, qreal low, qreal high) {
        if (pos < low + qMin(9., (high - low) / 3))
            return 1;
        if (pos > high - qMin(9., (high - low) / 3))
            return 2;
        return 0;
    };
    return edge(p.x(), r.left(), r.right()) | (edge(p.y(), r.top(), r.bottom()) << 2);
}
QRectF Overlay::pickerPopup(QPointF cursor) const
{
    const int zoom = qMin(doc->pickerZoom, qMax(2, qMin((width() - 32) / 15, (height() - 62) / 15)));
    const int side = 15 * zoom, popupWidth = qMax(160, side + 16), popupHeight = side + 46;
    QPointF pos;
    const QList<QPointF> positions { cursor + QPointF(24, 24), cursor + QPointF(24, -popupHeight - 24),
        cursor + QPointF(-popupWidth - 24, -popupHeight - 24), cursor + QPointF(-popupWidth - 24, 24) };
    for (auto candidate : positions) {
        candidate.setX(qBound(0.0, candidate.x(), qMax(0.0, double(width() - popupWidth - 8))));
        candidate.setY(qBound(0.0, candidate.y(), qMax(0.0, double(height() - popupHeight - 8))));
        pos = candidate;
        const QRectF popup(pos, QSizeF(popupWidth, popupHeight));
        if ((!toolbarViewport->isVisible() || !popup.intersects(toolbarViewport->geometry()))
            && (!reading->isVisible() || !popup.intersects(reading->geometry())))
            break;
    }
    return QRectF(pos, QSizeF(popupWidth, popupHeight));
}
void Overlay::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), QColor("#131a21"));
    p.save();
    p.translate(-offset);
    const QRectF whole(QPointF(), doc->logicalSize);
    const auto image = doc->rendered();
    p.drawImage(whole, image);
    p.save();
    p.translate(offset);
    textLayer->paintBackgrounds(p);
    p.restore();
    p.setClipRect(doc->selection);
    if (drawing)
        paintMark(p, preview, mosaicPreview);
    p.setClipping(false);
    QPainterPath shade;
    shade.addRect(whole);
    const auto snap = !dragging && rect().contains(pointer.toPoint()) ? snapAt(docPoint(pointer)) : QRectF();
    if (!doc->selection.isEmpty())
        shade.addRect(doc->selection);
    else if (!snap.isEmpty())
        shade.addRect(snap);
    p.fillPath(shade, QColor(5, 13, 20, doc->shadeOpacity));
    if (!snap.isEmpty()) {
        p.setPen(QPen(QColor("#91eac5"), 2));
        p.drawRect(snap.adjusted(1, 1, -1, -1));
    }
    if (!doc->selection.isEmpty()) {
        drawMarkSelection(p);
        p.setPen(QPen(QColor("#9ee0bf"), 1));
        p.drawRect(doc->selection);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#c7f3df"));
        for (const auto& pt : handles(doc->selection))
            p.drawRoundedRect(QRectF(pt - QPointF(3, 3), QSizeF(6, 6)), 1, 1);
        const auto pixels = doc->pixelRect(doc->selection);
        const QString size = QString("%1 × %2 px").arg(pixels.width()).arg(pixels.height());
        const auto badge = sizeBadge(doc->selection);
        p.setBrush(QColor("#1b252d"));
        p.drawRoundedRect(badge, 6, 6);
        p.setPen(QColor("#e7f1ed"));
        p.drawText(badge, Qt::AlignCenter, size);
    }
    p.restore();
    if (doc->tool == Document::Picker && QRectF(rect()).contains(pointer)) {
        const auto pixel = doc->pixelAt(docPoint(pointer));
        if (image.rect().contains(pixel)) {
            const auto color = image.pixelColor(pixel);
            const QRectF popup = pickerPopup(pointer);
            const auto pos = popup.topLeft();
            const int popupWidth = qRound(popup.width()), popupHeight = qRound(popup.height());
            const int side = popupHeight - 46, zoom = side / 15;
            p.fillRect(QRectF(pos, QSizeF(popupWidth, popupHeight)), QColor("#1b252d"));
            QImage sample(15, 15, QImage::Format_RGB32);
            sample.fill(QColor("#53616b"));
            {
                QPainter samplePainter(&sample);
                samplePainter.drawImage(QPoint(7, 7) - pixel, image);
            }
            const QRectF view(pos + QPointF((popupWidth - side) / 2.0, 8), QSizeF(side, side));
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(view, sample);
            const auto center = view.center();
            for (const auto& pen : { QPen(Qt::black, 3), QPen(Qt::white, 1) }) {
                p.setPen(pen);
                p.drawLine(
                    QPointF(view.left(), center.y()), QPointF(center.x() - zoom / 2.0 - 1, center.y()));
                p.drawLine(
                    QPointF(center.x() + zoom / 2.0 + 1, center.y()), QPointF(view.right(), center.y()));
                p.drawLine(QPointF(center.x(), view.top()), QPointF(center.x(), center.y() - zoom / 2.0 - 1));
                p.drawLine(
                    QPointF(center.x(), center.y() + zoom / 2.0 + 1), QPointF(center.x(), view.bottom()));
                p.drawRect(QRectF(center - QPointF(zoom / 2.0, zoom / 2.0), QSizeF(zoom, zoom)));
            }
            p.fillRect(QRectF(pos + QPointF(10, side + 20), QSizeF(18, 18)), color);
            p.setPen(Qt::white);
            p.drawText(QRectF(pos + QPointF(34, side + 16), QSizeF(popupWidth - 42, 28)), Qt::AlignCenter,
                color.name().toUpper());
        }
    }
}
void Overlay::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::RightButton) {
        chooseTool(Document::Select);
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    if (textInput)
        finishText();
    setFocus();
    pointer = e->position();
    anchor = docPoint(pointer);
    if (doc->tool == Document::Picker) {
        const auto image = doc->rendered();
        const auto pix = doc->pixelAt(anchor);
        if (QRectF(rect()).contains(pointer) && image.rect().contains(pix)) {
            doc->color = image.pixelColor(pix);
            QApplication::clipboard()->setText(doc->color.name().toUpper());
            setStatus("已复制颜色 " + doc->color.name().toUpper());
            emit doc->changed();
        }
        update();
        return;
    }
    if (doc->tool == Document::Select || doc->selection.isEmpty()) {
        if (doc->tool == Document::Select && !doc->selection.isEmpty()
            && beginMarkDrag(anchor, e->modifiers() & Qt::AltModifier))
            return;
        doc->deselect();
        dragging = true;
        initialSelection = doc->selection;
        edges = hitEdges(anchor);
        moving = !edges && doc->selection.contains(anchor);
        if (!moving && !edges)
            doc->setSelection(QRectF(anchor, anchor));
        update(); // Clear the hover frame and any previous selection.
        layoutToolbar();
        updateCursor();
        return;
    }
    if (!doc->selection.contains(anchor) || doc->tool == Document::ReadText)
        return;
    if (doc->tool == Document::Text) {
        textInput = new AnnotationInput(this);
        textInput->configure(doc->textFont, doc->textColor, doc->textBackgroundOpacity);
        textInput->place(
            pointer.toPoint(), doc->selection.translated(-offset).toAlignedRect().intersected(rect()));
        textInput->installEventFilter(this);
        textInput->show();
        textInput->setFocus();
        connect(textInput, &QLineEdit::returnPressed, this, &Overlay::finishText);
        return;
    }
    drawing = true;
    preview = {};
    preview.start = anchor;
    preview.end = anchor;
    preview.color = doc->color;
    preview.width = doc->tool == Document::Mosaic ? doc->mosaicWidth : doc->penWidth;
    preview.clip = doc->selection;
    const QMap<Document::Tool, Mark::Kind> kinds { { Document::Pen, Mark::Pen },
        { Document::Line, Mark::Line }, { Document::Mosaic, Mark::Mosaic },
        { Document::Redact, Mark::Redact } };
    preview.kind = kinds.value(doc->tool, Mark::Pen);
    preview.path.moveTo(anchor);
    mosaicPreview = doc->tool == Document::Mosaic ? doc->mosaicBrush() : QBrush();
    toolbarViewport->hide();
    reading->hide();
    update();
}
void Overlay::leaveEvent(QEvent* event)
{
    if (!dragging && !drawing && markDrag == DragMark::None) {
        pointer = { -1, -1 };
        update();
    }
    QWidget::leaveEvent(event);
}
void Overlay::mouseMoveEvent(QMouseEvent* e)
{
    const auto previous = pointer;
    pointer = e->position();
    const auto pt = docPoint(pointer);
    // A hover on the same window changes only the cursor, not the frozen desktop.
    if (!drawing && !dragging && markDrag == DragMark::None && doc->tool != Document::Picker) {
        updateCursor();
        const auto before = rect().contains(previous.toPoint()) ? snapAt(docPoint(previous)) : QRectF();
        const auto after = rect().contains(pointer.toPoint()) ? snapAt(pt) : QRectF();
        if (before != after)
            update();
        return;
    }
    if (markDrag != DragMark::None && doc->currentMark()) {
        const auto& original = *doc->currentMark();
        if (markDrag == DragMark::Move)
            preview = original.moved(pt - anchor, doc->selection);
        else {
            auto area = doc->selection;
            if (!original.clip.isEmpty())
                area = area.intersected(original.clip);
            auto& end = markDrag == DragMark::Start ? preview.start : preview.end;
            end = { qBound(area.left(), pt.x(), area.right()), qBound(area.top(), pt.y(), area.bottom()) };
        }
    } else if (dragging) {
        const auto before = doc->selection.translated(-offset);
        if (moving) {
            auto r = initialSelection.translated(pt - anchor);
            r.moveLeft(qBound(0.0, r.left(), doc->logicalSize.width() - r.width()));
            r.moveTop(qBound(0.0, r.top(), doc->logicalSize.height() - r.height()));
            doc->setSelection(r);
        } else if (edges) {
            auto r = initialSelection;
            if (edges & 1)
                r.setLeft(pt.x());
            if (edges & 2)
                r.setRight(pt.x());
            if (edges & 4)
                r.setTop(pt.y());
            if (edges & 8)
                r.setBottom(pt.y());
            doc->setSelection(r);
        } else
            doc->setSelection(QRectF(anchor, pt));
        const auto after = doc->selection.translated(-offset);
        if (before != after) {
            // Only the shade difference, outlines, handles and size badges change.
            const auto outer = [](QRectF r) { return QRegion(r.adjusted(-6, -6, 6, 6).toAlignedRect()); };
            const auto badge = [this](QRectF r) {
                return sizeBadge(r.translated(offset))
                    .translated(-offset)
                    .adjusted(-2, -2, 2, 2)
                    .toAlignedRect();
            };
            const auto unchanged = before.intersected(after).adjusted(6, 6, -6, -6);
            auto dirty = outer(before) + outer(after);
            if (!unchanged.isEmpty())
                dirty -= unchanged.toAlignedRect();
            update(dirty + badge(before) + badge(after));
        }
        return;
    } else if (drawing) {
        const auto previousEnd = preview.end;
        preview.end = pt;
        auto dirty = QRectF(previousEnd, pt).normalized();
        if (preview.kind == Mark::Pen || preview.kind == Mark::Mosaic)
            preview.path.lineTo(pt);
        else {
            const auto start = preview.start;
            dirty.setCoords(qMin(dirty.left(), start.x()), qMin(dirty.top(), start.y()),
                qMax(dirty.right(), start.x()), qMax(dirty.bottom(), start.y()));
        }
        const auto pad = preview.width / 2 + 3;
        update(dirty.translated(-offset).adjusted(-pad, -pad, pad, pad).toAlignedRect());
        return;
    } else if (doc->tool == Document::Picker) {
        update(QRegion(pickerPopup(previous).toAlignedRect()) + pickerPopup(pointer).toAlignedRect());
        return;
    }
    updateCursor();
    update();
}
void Overlay::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    if (markDrag != DragMark::None) {
        mouseMoveEvent(e);
        markDrag = DragMark::None;
        if (doc->currentMark() && !preview.bounds().isEmpty() && doc->selection.intersects(preview.bounds()))
            doc->updateMark(preview);
        layoutToolbar();
        update();
        return;
    }
    if (dragging || drawing)
        mouseMoveEvent(e);
    if (drawing) {
        drawing = false;
        doc->addMark(preview);
        mosaicPreview = QBrush();
    }
    if (dragging) {
        dragging = false;
        if (doc->selection.width() < 2 || doc->selection.height() < 2)
            doc->setSelection({});
        if (initialSelection.isEmpty() && doc->selection.isEmpty()
            && (docPoint(e->position()) - anchor).manhattanLength() < 4)
            doc->setSelection(snapAt(anchor));
    }
    layoutToolbar();
    updateCursor();
    update();
}
void Overlay::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape) {
        if (markDrag != DragMark::None || doc->currentMark()) {
            markDrag = DragMark::None;
            doc->deselect();
            layoutToolbar();
            update();
        } else if (recognitionBusy)
            emit cancelRecognitionRequested();
        else
            emit canceled();
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        acceptCapture();
        return;
    }
    if (e->matches(QKeySequence::SelectAll) && doc->tool == Document::Select && !doc->currentMark()
        && !dragging && markDrag == DragMark::None && !reading->isVisible()) {
        doc->setSelection(QRectF(QPointF(), doc->logicalSize));
        return;
    }
    if (e->matches(QKeySequence::Copy) && !doc->selection.isEmpty() && !drawing && !dragging
        && markDrag == DragMark::None) {
        if (doc->showingQr() && reading->isVisible())
            reading->copyText();
        else if (doc->tool == Document::ReadText && !doc->textBlocks().isEmpty())
            QApplication::clipboard()->setText(textLayer->copyText(true));
        else if (bar->finishMarkEdit())
            emit copyRequested();
        return;
    }
    if (doc->tool == Document::Select && !doc->selection.isEmpty() && markDrag == DragMark::None) {
        if (doc->currentMark()) {
            if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
                doc->removeMark();
                return;
            }
            if (e->key() == Qt::Key_F2) {
                bar->editMark();
                return;
            }
        }
        QPointF delta;
        if (e->key() == Qt::Key_Left)
            delta.setX(-1);
        else if (e->key() == Qt::Key_Right)
            delta.setX(1);
        else if (e->key() == Qt::Key_Up)
            delta.setY(-1);
        else if (e->key() == Qt::Key_Down)
            delta.setY(1);
        if (!delta.isNull()) {
            if (e->modifiers() & Qt::ShiftModifier)
                delta *= 10;
            if (auto mark = doc->currentMark()) {
                doc->updateMark(mark->moved(delta, doc->selection));
                return;
            }
            auto r = doc->selection.translated(delta);
            r.moveLeft(qBound(0.0, r.left(), doc->logicalSize.width() - r.width()));
            r.moveTop(qBound(0.0, r.top(), doc->logicalSize.height() - r.height()));
            doc->setSelection(r);
            return;
        }
    }
    QWidget::keyPressEvent(e);
}
bool Overlay::eventFilter(QObject* object, QEvent* event)
{
    if (object == textInput && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        textInput->hide();
        textInput->deleteLater();
        textInput = nullptr;
        setFocus();
        return true;
    }
    return QWidget::eventFilter(object, event);
}
void Overlay::finishText()
{
    if (!textInput)
        return;
    const QString text = textInput->text();
    const QPointF baseline = textInput->baseline() + offset;
    const auto font = textInput->font();
    textInput->hide();
    textInput->deleteLater();
    textInput = nullptr;
    if (!text.isEmpty()) {
        Mark m;
        m.kind = Mark::Text;
        m.start = baseline;
        m.color = doc->textColor;
        m.font = font;
        m.clip = doc->selection;
        m.text = text;
        doc->addMark(m);
    }
    setFocus();
}
void Overlay::syncResults()
{
    if (!textLayer)
        return;
    textLayer->setMergeParagraphs(doc->mergeParagraphs);
    readingOpacity = doc->readingOpacity;
    textLayer->setResults(doc->textBlocks(), doc->recognitionRegion().translated(-offset),
        doc->translationVisible(), rect(), readingOpacity);
    textLayer->setReadingVisible(doc->tool == Document::ReadText && !doc->textBlocks().isEmpty());
    layoutReadingPanel();
    toolbarViewport->raise();
    bar->positionOptions();
}
void Overlay::layoutReadingPanel()
{
    if (!reading)
        return;
    if (doc->description().isEmpty() || !toolbarViewport->isVisible()) {
        reading->hide();
        return;
    }
    reading->present(doc->description(), doc->showingQr());
    reading->fitNear(toolbarViewport->geometry(), rect().adjusted(8, 8, -8, -8));
    reading->raise();
    toolbarViewport->raise();
}

void Overlay::updateCursor()
{
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (doc->tool == Document::Select && !drawing && !(dragging && moving)) {
        const int edge = dragging ? edges : hitEdges(docPoint(pointer));
        if (edge == 5 || edge == 10)
            shape = Qt::SizeFDiagCursor;
        else if (edge == 6 || edge == 9)
            shape = Qt::SizeBDiagCursor;
        else if (edge == 1 || edge == 2)
            shape = Qt::SizeHorCursor;
        else if (edge == 4 || edge == 8)
            shape = Qt::SizeVerCursor;
    }
    if (cursor().shape() != shape)
        setCursor(shape);
}
void Overlay::chooseTool(Document::Tool tool)
{
    bar->closeOptions();
    finishText();
    drawing = false;
    dragging = false;
    mosaicPreview = QBrush();
    markDrag = DragMark::None;
    doc->deselect();
    doc->setTool(tool);
    if (tool == Document::Select)
        setStatus("单击标注移动 · 双击修改 · Alt 单击选择重叠标注");
    else if (tool == Document::Redact)
        setStatus("拖动填充纯黑遮挡 · 仅影响截图和识别，录屏不含遮挡");
    else if (tool == Document::Mosaic)
        setStatus("涂抹马赛克 · 私密内容建议使用纯黑遮挡");
    else if (tool == Document::Text)
        setStatus("点击输入 · Enter 确认文字 · Esc 放弃输入");
    else if (tool == Document::Picker)
        setStatus("点击复制颜色值 · 右键返回选区");
    else
        setStatus("拖动绘制 · S 返回选区修改标注 · Ctrl+Z 撤销");
    layoutToolbar();
}
void Overlay::acceptCapture()
{
    if (!bar->finishMarkEdit())
        return;
    if (drawing || dragging || markDrag != DragMark::None) {
        setStatus("请先释放鼠标，再确认保存。");
        return;
    }
    finishText();
    if (!doc->selection.isEmpty())
        emit accepted();
}

QRectF Overlay::snapAt(QPointF point) const
{
    if (doc->tool == Document::Select && doc->selection.isEmpty())
        for (const auto& frame : std::as_const(doc->windowFrames))
            if (QRectF(frame).contains(point))
                return frame;
    return {};
}
void Overlay::drawMarkSelection(QPainter& p)
{
    if (!doc->currentMark())
        return;
    const auto& mark = markDrag == DragMark::None ? *doc->currentMark() : preview;
    p.save();
    p.setClipRect(doc->selection);
    if (markDrag != DragMark::None && mark != *doc->currentMark()) {
        // Keep the original redaction visible until the move is committed.
        p.save();
        p.setOpacity(.78);
        paintMark(p, mark, QBrush(QColor("#637c79")));
        p.restore();
    }
    const auto box = mark.bounds().adjusted(-3, -3, 3, 3);
    p.setPen(QPen(QColor("#142d34"), 2));
    p.drawRect(box);
    p.setPen(QPen(QColor("#f9d177"), 1, Qt::DashLine));
    p.drawRect(box);
    if (mark.kind == Mark::Line || mark.kind == Mark::Redact) {
        p.setBrush(QColor("#f9d177"));
        p.setPen(QColor("#142d34"));
        p.drawEllipse(mark.start, 5, 5);
        p.drawEllipse(mark.end, 5, 5);
    }
    p.restore();
}
bool Overlay::beginMarkDrag(QPointF point, bool cycle)
{
    const auto mark = doc->currentMark();
    if (!cycle && mark && (mark->kind == Mark::Line || mark->kind == Mark::Redact)) {
        if (QLineF(mark->start, point).length() <= 8)
            markDrag = DragMark::Start;
        else if (QLineF(mark->end, point).length() <= 8)
            markDrag = DragMark::End;
    }
    if (markDrag == DragMark::None) {
        if (hitEdges(point) || !doc->selectAt(point, cycle))
            return false;
        markDrag = DragMark::Move;
    }
    preview = *doc->currentMark();
    layoutToolbar();
    update();
    return true;
}
void Overlay::mouseDoubleClickEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton && doc->tool == Document::Select
        && doc->selectAt(docPoint(e->position()))) {
        markDrag = DragMark::None;
        layoutToolbar();
        bar->editMark();
    } else
        QWidget::mouseDoubleClickEvent(e);
}
