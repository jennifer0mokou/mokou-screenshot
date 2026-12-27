#pragma once
#include <QWidget>
namespace LayerShellQt
{
class Window;
}
class Pin final : public QWidget
{
    Q_OBJECT
public:
    Pin(const QImage& source, QScreen* screen, QPoint center, int opacity);
    void setZoom(qreal factor);
    qreal zoom() const
    {
        return scale;
    }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    QImage image;
    LayerShellQt::Window* layer = nullptr;
    QPoint position, grabOffset, pan;
    void zoomAt(qreal factor, QPointF anchor);
    void fit();
    qreal scale = 1;
    int opacity;
    void place(QPoint point);
};
