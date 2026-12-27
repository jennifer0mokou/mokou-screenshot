#include "document.h"
#include <QFontMetricsF>
#include <QPainterPathStroker>

QRectF Mark::bounds() const
{
    QRectF rect = QRectF(start, end).normalized();
    if (kind == Text)
        rect = QFontMetricsF(font).boundingRect(text).translated(start);
    else if (kind != Redact) {
        if (kind != Line)
            rect = path.elementCount() > 1 ? path.boundingRect() : QRectF(start, QSizeF(0, 0));
        const auto radius = width / 2;
        rect.adjust(-radius, -radius, radius, radius);
    }
    return clip.isEmpty() ? rect : rect.intersected(clip);
}
bool Mark::hits(QPointF point) const
{
    if (!bounds().adjusted(-4, -4, 4, 4).contains(point))
        return false;
    if (kind == Text || kind == Redact)
        return true;
    QPainterPath line = path;
    if (kind == Line) {
        line = QPainterPath(start);
        line.lineTo(end);
    }
    if (line.elementCount() <= 1)
        return QLineF(start, point).length() <= width / 2 + 4;
    QPainterPathStroker pen;
    pen.setWidth(width + 8);
    pen.setCapStyle(Qt::RoundCap);
    return pen.createStroke(line).contains(point);
}
Mark Mark::moved(QPointF delta, const QRectF& area) const
{
    const auto visible = bounds().intersected(area);
    if (visible.isEmpty())
        return *this;
    delta.setX(qBound(area.left() - visible.left(), delta.x(), area.right() - visible.right()));
    delta.setY(qBound(area.top() - visible.top(), delta.y(), area.bottom() - visible.bottom()));
    auto result = *this;
    result.start += delta;
    result.end += delta;
    result.path.translate(delta);
    // Translate the original crop as well, so clipped strokes never reappear.
    if (!clip.isEmpty())
        result.clip.translate(delta);
    return result;
}
