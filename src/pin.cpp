#include "pin.h"
#include "imageoutput.h"
#include <LayerShellQt/Window>
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QWindow>
#include <cmath>

Pin::Pin(const QImage& source, QScreen* output, QPoint center, int alpha)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , image(source)
    , opacity(alpha)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle("Mokou · 贴图");
    setCursor(Qt::OpenHandCursor);
    winId();
    windowHandle()->setScreen(output);
    if (QApplication::platformName().startsWith("wayland")) {
        using Layer = LayerShellQt::Window;
        layer = Layer::get(windowHandle());
        layer->setScreen(output);
        layer->setScope("mokou-pin");
        layer->setLayer(Layer::LayerTop);
        layer->setAnchors(Layer::Anchors(Layer::AnchorLeft) | Layer::AnchorTop);
        layer->setExclusiveZone(-1);
        layer->setKeyboardInteractivity(Layer::KeyboardInteractivityOnDemand);
        layer->setActivateOnShow(false);
    }
    fit();
    place(center - rect().center());
}
void Pin::fit()
{
    const auto available = screen()->size();
    setZoom(qMin(1. / devicePixelRatioF(),
        qMin(available.width() * .75 / image.width(), available.height() * .75 / image.height())));
}
void Pin::place(QPoint point)
{
    const auto area = screen()->geometry();
    // A layer surface larger than its screen cannot be dragged far enough to
    // reach the bottom of a long capture. Keep the surface bounded and pan inside.
    const auto scaled = (image.size() * scale).expandedTo({ 1, 1 });
    const int grip = qMin(36, width());
    const auto local = point - area.topLeft();
    const int x = scaled.width() > area.width() ? qBound(area.width() - scaled.width(), local.x(), 0)
                                                : qBound(grip - width(), local.x(), area.width() - grip);
    const int y = scaled.height() > area.height() ? qBound(area.height() - scaled.height(), local.y(), 0)
                                                  : qBound(0, local.y(), area.height() - qMin(32, height()));
    pan = { scaled.width() > area.width() ? -x : 0, scaled.height() > area.height() ? -y : 0 };
    position = area.topLeft() + QPoint(x, y) + pan;
    if (layer)
        layer->setMargins(QMargins(position.x() - area.x(), position.y() - area.y(), 0, 0));
    else
        move(position);
    update();
}
void Pin::setZoom(qreal factor)
{
    zoomAt(factor, rect().center());
}
void Pin::zoomAt(qreal factor, QPointF anchor)
{
    const auto before = scale;
    const auto edge = qMax(image.width(), image.height());
    scale = qBound(qMin(1., 32. / edge), factor, 12.);
    const auto origin = position + anchor - (pan + anchor) * (scale / before);
    resize((image.size() * scale).expandedTo({ 1, 1 }).boundedTo(screen()->size()));
    if (layer)
        layer->setDesiredSize(size());
    place(origin.toPoint());
}
void Pin::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, scale < 1);
    p.setOpacity(opacity / 100.);
    p.drawImage(QRectF(rect()), image, QRectF(QPointF(pan) / scale, QSizeF(size()) / scale));
    p.setOpacity(1);
    p.setPen(QColor(75, 157, 128, 210));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}
void Pin::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton)
        grabOffset = e->pos() + pan;
    if (e->button() == Qt::MiddleButton)
        close();
}
void Pin::mouseMoveEvent(QMouseEvent* e)
{
    if (e->buttons() & Qt::LeftButton)
        place(position + e->pos() - grabOffset);
}
void Pin::mouseDoubleClickEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton)
        close();
}
void Pin::wheelEvent(QWheelEvent* e)
{
    const auto steps = e->pixelDelta().y() ? e->pixelDelta().y() / 80. : e->angleDelta().y() / 120.;
    if (e->modifiers() & Qt::ControlModifier) {
        opacity = qBound(20, opacity + qRound(steps * 5), 100);
        update();
    } else
        zoomAt(scale * std::pow(1.12, steps), e->position());
}
void Pin::contextMenuEvent(QContextMenuEvent* e)
{
    auto menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction("复制原图", this, [this] { ImageOutput::copy(image); });
    menu->addAction("适应屏幕", this, &Pin::fit);
    menu->addAction("原始大小", this, [this] { setZoom(1. / devicePixelRatioF()); });
    auto alpha = menu->addMenu(QString("不透明度  %1%").arg(opacity));
    for (int value : { 100, 85, 65, 45, 25 })
        alpha->addAction(QString("%1%").arg(value), this, [this, value] {
            opacity = value;
            update();
        });
    menu->addSeparator();
    menu->addAction("关闭贴图   双击", this, &Pin::close);
    menu->popup(e->globalPos());
}
void Pin::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape)
        close();
    else if (e->matches(QKeySequence::Copy))
        ImageOutput::copy(image);
    else
        QWidget::keyPressEvent(e);
}
