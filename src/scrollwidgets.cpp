#include "scrollwidgets.h"
#include "appearance.h"
#include <LayerShellQt/Window>
#include <QApplication>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QVBoxLayout>
#include <QWindow>
ScrollControls::ScrollControls(const QRect& area)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool)
{
    setWindowTitle("Mokou · 正在滚动截图");
    setObjectName("scrollControls");
    setStyleSheet(toolbarStyle() + "QWidget#scrollControls{background:#182329;border-radius:10px;}");
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_StyledBackground);
    auto row = new QHBoxLayout(this);
    row->setContentsMargins(12, 6, 8, 6);
    text = new QLabel("等待首帧…");
    text->setMinimumWidth(148);
    row->addWidget(text, 1);
    auto stop = new QPushButton("完成");
    stop->setObjectName("save");
    auto cancel = new QPushButton("取消");
    row->addWidget(cancel);
    row->addWidget(stop);
    connect(stop, &QPushButton::clicked, this, &ScrollControls::finishRequested);
    connect(cancel, &QPushButton::clicked, this, &ScrollControls::cancelRequested);
    auto output = QApplication::screenAt(area.center());
    if (!output || !QApplication::platformName().startsWith("wayland"))
        return;
    const auto screen = output->geometry();
    const QSize wanted = sizeHint();
    const auto local = area.translated(-screen.topLeft());
    const auto x
        = qBound(8, local.center().x() - wanted.width() / 2, qMax(8, screen.width() - wanted.width() - 8));
    const auto y
        = qBound(8, local.center().y() - wanted.height() / 2, qMax(8, screen.height() - wanted.height() - 8));
    // If all four sides are occupied, leave the tray and shortcut in control.
    const QList<QPoint> positions = { { x, local.top() - wanted.height() - 10 }, { x, local.bottom() + 10 },
        { local.right() + 10, y }, { local.left() - wanted.width() - 10, y } };
    for (auto pos : positions) {
        if (!QRect(QPoint(), screen.size()).contains(QRect(pos, wanted)))
            continue;
        setFixedSize(wanted);
        winId();
        windowHandle()->setScreen(output);
        using Layer = LayerShellQt::Window;
        auto layer = Layer::get(windowHandle());
        layer->setScreen(output);
        layer->setScope("mokou-scroll");
        layer->setLayer(Layer::LayerOverlay);
        layer->setAnchors(Layer::Anchors(Layer::AnchorLeft) | Layer::AnchorTop);
        layer->setMargins(QMargins(pos.x(), pos.y(), 0, 0));
        layer->setExclusiveZone(-1);
        layer->setKeyboardInteractivity(Layer::KeyboardInteractivityNone);
        show();
        break;
    }
}
void ScrollControls::progress(int count, const QString& message)
{
    text->setText(message.isEmpty() ? QString("●  %1 帧    慢慢下滚").arg(count) : "回滚一点，减慢速度");
    text->setStyleSheet(message.isEmpty() ? "color:#a7e4c6;" : "color:#ffd479;");
    text->setToolTip(message);
}
namespace
{
// Paint only the visible part. A second full-sized pixmap can cost hundreds
// of MiB for a long page, and scaling it again on each resize stalls input.
class PageView final : public QWidget
{
public:
    explicit PageView(const QImage& source)
        : image(source)
    {
    }
    const QImage image;
    void paintEvent(QPaintEvent* event) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, width() < image.width());
        const QRectF target = event->rect();
        const qreal sx = qreal(image.width()) / width(), sy = qreal(image.height()) / height();
        p.drawImage(target, image,
            QRectF(target.x() * sx, target.y() * sy, target.width() * sx, target.height() * sy));
    }
};
class PageScroll final : public QScrollArea
{
public:
    explicit PageScroll(const QImage& image)
        : page(new PageView(image))
    {
        setAlignment(Qt::AlignHCenter);
        setWidget(page);
    }
    void setFullSize(bool full)
    {
        fullSize = full;
        resizePage();
    }

private:
    PageView* page;
    bool fullSize = false;
    void resizeEvent(QResizeEvent* event) override
    {
        QScrollArea::resizeEvent(event);
        resizePage();
    }
    void resizePage()
    {
        const auto original = page->image.size();
        const auto available = maximumViewportSize();
        int width = original.width();
        if (!fullSize) {
            width = qMin(width, available.width());
            if (qint64(original.height()) * width > qint64(original.width()) * available.height())
                width = qMin(original.width(), available.width() - verticalScrollBar()->sizeHint().width());
        }
        if (width < 1 || original.isEmpty())
            return;
        auto bar = verticalScrollBar();
        const auto oldMax = bar->maximum();
        const auto oldValue = bar->value();
        page->resize(width, qMax(1, qRound(double(original.height()) * width / original.width())));
        if (oldMax > 0)
            bar->setValue(qRound(double(oldValue) * bar->maximum() / oldMax));
    }
};
}
ScrollPreview::ScrollPreview(const QImage& image, int count, const QString& reason)
{
    setWindowTitle("Mokou · 滚动截图");
    resize(760, 680);
    styleDialog(this);
    auto layout = new QVBoxLayout(this);
    auto message = new QLabel(QString("已合并 %1 帧    %2 × %3 px    请检查衔接处")
            .arg(count)
            .arg(image.width())
            .arg(image.height()));
    layout->addWidget(message);
    auto feedback
        = new QLabel(count == 1 ? "只捕获了一帧。请避开固定边栏，每次向下滚动少于半屏。" + reason : reason);
    feedback->setTextFormat(Qt::PlainText);
    feedback->setWordWrap(true);
    feedback->setVisible(!feedback->text().isEmpty());
    layout->addWidget(feedback);
    auto scroll = new PageScroll(image);
    layout->addWidget(scroll, 1);
    auto buttons = new QDialogButtonBox;
    auto zoom = buttons->addButton("原始大小", QDialogButtonBox::ActionRole);
    zoom->setCheckable(true);
    zoom->setObjectName("previewZoom");
    connect(zoom, &QPushButton::toggled, this, [scroll, zoom](bool full) {
        scroll->setFullSize(full);
        zoom->setText(full ? "适应宽度" : "原始大小");
    });
    connect(buttons->addButton("返回框选", QDialogButtonBox::RejectRole), &QPushButton::clicked, this,
        &QDialog::reject);
    auto pin = buttons->addButton("贴图", QDialogButtonBox::ActionRole);
    pin->setToolTip("P · 将整张长图钉在桌面");
    connect(pin, &QPushButton::clicked, this, &ScrollPreview::pinRequested);
    connect(new QShortcut(QKeySequence(Qt::Key_P), this), &QShortcut::activated, this,
        &ScrollPreview::pinRequested);
    auto copy = buttons->addButton("仅复制", QDialogButtonBox::ActionRole);
    copy->setToolTip("Ctrl+C · 复制整张长图，不保存文件");
    connect(copy, &QPushButton::clicked, this, &ScrollPreview::copyRequested);
    connect(
        new QShortcut(QKeySequence::Copy, this), &QShortcut::activated, this, &ScrollPreview::copyRequested);
    auto save = buttons->addButton("保存并复制", QDialogButtonBox::AcceptRole);
    save->setDefault(true);
    save->setObjectName("apply");
    connect(save, &QPushButton::clicked, this, &ScrollPreview::saveRequested);
    layout->addWidget(buttons);
}
