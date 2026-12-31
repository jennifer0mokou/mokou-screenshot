#include "application.h"
#include "history.h"
#include "imageoutput.h"
#include "overlay.h"
#include "panels.h"
#include "pin.h"
#include "scrollwidgets.h"
#include "shortcuts.h"
#include <QAction>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QDesktopServices>
#include <QDir>
#include <QFutureWatcher>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QScreen>
#include <QUrl>
#include <QtConcurrentRun>
namespace
{
const QString service = "io.github.fedokou.MokouScreenshot";
QIcon recordingIcon(const QColor& color)
{
    QPixmap icon = QIcon(":/mokou-screenshot.svg").pixmap(64, 64);
    QPainter painter(&icon);
    painter.setPen(QPen(Qt::white, 2));
    painter.setBrush(color);
    painter.drawEllipse(QRect(43, 43, 18, 18));
    painter.end();
    return QIcon(icon);
}
QRect desktopGeometry()
{
    QRect r;
    for (auto screen : QGuiApplication::screens())
        r = r.united(screen->geometry());
    return r;
}
}
Application::Application(QObject* parent)
    : QObject(parent)
    , recognition(document, settings)
{
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject("/", this, QDBusConnection::ExportScriptableSlots);
    setupTray();
    setupRecording();
    captureDelay.setSingleShot(true);
    connect(&captureDelay, &QTimer::timeout, this, [this] {
        if (frozen.isNull())
            beginCapture();
        else
            presentCapture();
    });
    connect(&capture, &Capture::ready, this, [this](const QImage& image) {
        frozen = image;
        frameDeadline = QDeadlineTimer(60);
        presentCapture();
    });
    connect(&capture, &Capture::failed, this, [this](const QString& s) {
        windows.clear();
        announce(s, true);
    });
    connect(&recognition, &RecognitionController::statusChanged, this, &Application::setEditorStatus);
    connect(&recognition, &RecognitionController::busyChanged, this, [this](bool busy) {
        for (auto o : overlays)
            if (o)
                o->setRecognitionBusy(busy);
    });
    for (auto screen : QGuiApplication::screens())
        watchScreen(screen);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen* screen) {
        watchScreen(screen);
        screenLayoutChanged();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &Application::screenLayoutChanged);
}
void Application::setupTray()
{
    auto bus = QDBusConnection::sessionBus();
    tray.setIcon(QIcon(":/mokou-screenshot.svg"));
    tray.setToolTip("Mokou Screenshot · PrtScn");
    trayMenu = std::make_unique<QMenu>();
    auto menu = trayMenu.get();
    captureAction = menu->addAction("区域截图");
    captureAction->setObjectName("capture");
    captureAction->setProperty("componentName", service);
    captureAction->setProperty("componentDisplayName", "Mokou Screenshot");
    connect(captureAction, &QAction::triggered, this, &Application::Capture);
    const auto registerShortcuts = [this] {
        QString error;
        if (!registerPrintShortcut(captureAction, &error))
            tray.setToolTip("Mokou Screenshot · " + error);
        else
            tray.setToolTip("Mokou Screenshot · " + captureShortcut(captureAction));
    };
    auto shortcutWatcher = new QDBusServiceWatcher(
        "org.kde.kglobalaccel", bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(shortcutWatcher, &QDBusServiceWatcher::serviceRegistered, this, registerShortcuts);
    registerShortcuts();
    menu->addAction("截图历史", this, &Application::openHistory);
    menu->addAction("关闭全部贴图", this, [this] {
        const auto current = pins;
        for (auto pin : current)
            if (pin)
                pin->close();
    });
    menu->addAction("设置", this, &Application::ShowSettings);
    menu->addAction("打开截图目录", this, [this] {
        const auto directory = settings.imageDirectory();
        QDir().mkpath(directory);
        QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
    });
    stopAction = menu->addAction("停止录屏", this, &Application::Stop);
    stopAction->setEnabled(false);
    finishScroll = menu->addAction("完成滚动截图", this, [this] { scroll.finish(); });
    cancelScroll = menu->addAction("取消滚动截图", this, [this] {
        resetScroll();
        showEditor(true);
    });
    finishScroll->setVisible(false);
    cancelScroll->setVisible(false);
    connect(&scroll, &ScrollCapture::progress, this, [this](int count, const QString& message) {
        if (scrollControls)
            scrollControls->progress(count, message);
        tray.setToolTip(QString("滚动截图 · %1 帧 · %2")
                .arg(count)
                .arg(message.isEmpty() ? "向下滚动，再按截图快捷键完成" : message));
        tray.setIcon(recordingIcon(message.isEmpty() ? QColor("#51d59f") : QColor("#e8b35e")));
    });
    connect(&scroll, &ScrollCapture::completed, this,
        [this](const QImage& image, int count, const QString& message) {
            resetScroll();
            if (image.isNull()) {
                showEditor(true);
                setEditorStatus(message.isEmpty() ? "无法生成长图，请重新选区。" : message);
                return;
            }
            modalOpen = true;
            ScrollPreview preview(image, count, message);
            connect(&preview, &ScrollPreview::saveRequested, this,
                [this, &preview, image] { saveImage([image] { return image; }, &preview); });
            connect(&preview, &ScrollPreview::copyRequested, this, [this, &preview, image] {
                ImageOutput::copy(image);
                preview.accept();
                closeEditor();
            });
            connect(&preview, &ScrollPreview::pinRequested, this, [this, &preview, image] {
                const auto center = document.selection.center().toPoint() + document.desktopOrigin;
                preview.accept();
                closeEditor();
                pin(image, center);
            });
            preview.exec();
            modalOpen = false;
            showEditor(true);
        });
    menu->addSeparator();
    menu->addAction("退出", this, &Application::Quit);
    tray.setContextMenu(menu);
    tray.show();
    connect(&tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) {
            if (scroll.active() || recorder.busy() || recordScheduled)
                Stop();
            else
                openHistory();
        } else if (r == QSystemTrayIcon::MiddleClick)
            Capture();
    });
}
void Application::setupRecording()
{
    connect(&recordingClock, &QTimer::timeout, this, [this] {
        const auto seconds = elapsed.elapsed() / 1000;
        tray.setToolTip(QString("Mokou Screenshot · 正在录屏 %1:%2 · 再按截图快捷键停止")
                .arg(seconds / 60, 2, 10, QChar('0'))
                .arg(seconds % 60, 2, 10, QChar('0')));
    });
    connect(&recorder, &Recorder::started, this, [this] {
        elapsed.start();
        tray.setIcon(recordingIcon(QColor("#ff4560")));
        recordingClock.start(500);
        stopAction->setEnabled(true);
        tray.setToolTip("Mokou Screenshot · 正在录屏，再按截图快捷键停止");
    });
    connect(&recorder, &Recorder::canceled, this, [this] {
        recordingClock.stop();
        stopAction->setEnabled(false);
        tray.setIcon(QIcon(":/mokou-screenshot.svg"));
        tray.setToolTip("Mokou Screenshot");
        if (quitting)
            qApp->quit();
        else
            announce("已取消录屏启动。");
    });
    connect(&recorder, &Recorder::finishing, this, [this] {
        recordingClock.stop();
        stopAction->setEnabled(false);
        tray.setIcon(recordingIcon(QColor("#e8b35e")));
        tray.setToolTip("Mokou Screenshot · 已停止录制，正在保存文件");
    });
    connect(&recorder, &Recorder::saved, this, [this](const QString& path) {
        recordingClock.stop();
        tray.setIcon(QIcon(":/mokou-screenshot.svg"));
        tray.setToolTip("Mokou Screenshot");
        announce("录屏已保存：" + path);
        if (quitting)
            qApp->quit();
    });
    connect(&recorder, &Recorder::failed, this, [this](const QString& s) {
        recordingClock.stop();
        tray.setIcon(QIcon(":/mokou-screenshot.svg"));
        stopAction->setEnabled(false);
        tray.setToolTip("Mokou Screenshot");
        announce(s, true);
        if (quitting)
            qApp->quit();
    });
}
Application::~Application()
{
    delete scrollControls.data();
    delete history.data();
    for (auto p : pins)
        delete p.data();
    cancelCapture();
    closeEditor();
}
void Application::Capture()
{
    if (scroll.active()) {
        scroll.finish();
        return;
    }
    if (recorder.busy()) {
        Stop();
        return;
    }
    if (recordScheduled) {
        Stop();
        return;
    }
    if (quitting || saving || capturePending() || modalOpen)
        return;
    if (!overlays.isEmpty())
        return;
    if (history && history->isVisible()) {
        history->close();
        captureDelay.start(180);
        return;
    }
    beginCapture();
}
bool Application::capturePending() const
{
    return capture.busy() || captureDelay.isActive();
}
void Application::cancelCapture()
{
    captureDelay.stop();
    capture.cancel();
    windows.clear();
    frozen = {};
}
void Application::presentCapture()
{
    if (captureGeometry != desktopGeometry()) {
        cancelCapture();
        announce("显示布局已变化，请重新截图。");
        return;
    }
    // The workspace image can arrive before the per-window Wayland replies.
    // Only wait for missing replies, and never block manual selection indefinitely.
    if (!windows.ready() && !frameDeadline.hasExpired()) {
        captureDelay.start(4);
        return;
    }
    openEditor(frozen);
    frozen = {};
    windows.clear();
}
void Application::beginCapture()
{
    if (settings.windowSnap)
        windows.start();
    captureGeometry = desktopGeometry();
    capture.start();
}
void Application::openEditor(const QImage& image, bool demoMode)
{
    closeEditor();
    const auto sessionId = editorGeneration;
    const auto geometry = desktopGeometry();
    document.reset(image, geometry.size(), geometry.topLeft());
    if (settings.windowSnap && !demoMode)
        document.windowFrames = windows.frontToBack(geometry);
    applyEditorPreferences();
    for (auto screen : QGuiApplication::screens()) {
        auto o = new Overlay(&document, screen, demoMode);
        overlays.append(o);
        connect(o, &QObject::destroyed, this, [this, sessionId] {
            if (sessionId == editorGeneration && !overlays.isEmpty())
                closeEditor();
        });
        connect(o, &Overlay::canceled, this, &Application::closeEditor);
        connect(
            o, &Overlay::accepted, this, [this] { saveImage([image = document.crop()] { return image; }); });
        connect(o, &Overlay::copyRequested, this, [this] {
            ImageOutput::copy(document.crop());
            closeEditor();
        });
        connect(o, &Overlay::pinRequested, this, [this] {
            const auto center = document.selection.center().toPoint() + document.desktopOrigin;
            const auto image = document.crop();
            closeEditor();
            pin(image, center);
        });
        connect(o, &Overlay::scrollRequested, this, &Application::startScroll);
        connect(o, &Overlay::qrRequested, this, [this] { recognition.requestQr(); });
        connect(o, &Overlay::ocrRequested, this, [this] { runRecognition(AiClient::Ocr); });
        connect(o, &Overlay::translateRequested, this, [this] { runRecognition(AiClient::Translate); });
        connect(o, &Overlay::describeRequested, this, [this] { runRecognition(AiClient::Describe); });
        connect(o, &Overlay::preferencesChanged, this, &Application::saveEditorPreferences);
        connect(o, &Overlay::settingsRequested, this, &Application::ShowSettings);
        connect(o, &Overlay::collageRequested, this, &Application::collage);
        connect(o, &Overlay::recordRequested, this, &Application::record);
        connect(o, &Overlay::cancelRecognitionRequested, &recognition, &RecognitionController::cancel);
        o->show();
        o->activateWindow();
        o->setFocus();
    }
}
void Application::closeEditor()
{
    ++editorGeneration;
    if (scroll.active())
        resetScroll();
    cancelScheduledRecording();
    recognition.cancel();
    const auto old = overlays;
    overlays.clear();
    for (auto o : old)
        if (o)
            o->close();
    document.reset({}, {});
}
void Application::showEditor(bool show)
{
    for (auto o : overlays)
        if (o)
            o->setVisible(show);
}
void Application::setEditorStatus(const QString& s)
{
    for (auto o : overlays)
        if (o)
            o->setStatus(s);
}
void Application::announce(const QString& text, bool error)
{
    tray.showMessage(
        "Mokou Screenshot", text, error ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information, 5000);
    if (error && overlays.isEmpty() && !quitting && !modalOpen) {
        modalOpen = true;
        QMessageBox::warning(nullptr, "Mokou Screenshot", text);
        modalOpen = false;
    }
}
void Application::saveImage(std::function<QImage()> compose, QDialog* source)
{
    if (saving)
        return;
    saving = true;
    recognition.cancel();
    const auto session = editorGeneration;
    if (source)
        source->setEnabled(false);
    else {
        setEditorStatus("正在保存…");
        for (auto overlay : overlays)
            if (overlay)
                overlay->setEnabled(false);
    }
    auto work = new QFutureWatcher<ImageOutput::Result>(this);
    connect(
        work, &QFutureWatcherBase::finished, this, [this, session, work, dialog = QPointer<QDialog>(source)] {
            work->deleteLater();
            saving = false;
            const auto result = work->result();
            if (dialog)
                dialog->setEnabled(true);
            if (!result.error.isEmpty()) {
                if (dialog)
                    QMessageBox::warning(dialog, "无法保存", result.error);
                else if (session == editorGeneration) {
                    for (auto overlay : overlays)
                        if (overlay)
                            overlay->setEnabled(true);
                    setEditorStatus(result.error);
                } else
                    announce(result.error, true);
            } else {
                History::record(result.path, settings.historyLimit);
                ImageOutput::copy(result.image, result.png);
                if (dialog)
                    dialog->accept();
                if (session == editorGeneration)
                    closeEditor();
                if (settings.notifySave)
                    announce("已保存并复制到剪切板：" + result.path);
            }
            if (quitting)
                qApp->quit();
        });
    work->setFuture(QtConcurrent::run(
        [compose = std::move(compose), dir = settings.imageDirectory(), compression = settings.pngCompression] {
            return ImageOutput::write(compose(), dir, compression);
        }));
}
void Application::openHistory()
{
    const auto state = Status();
    if (state != "idle" && state != "history")
        return;
    if (state == "history") {
        history->raise();
        history->activateWindow();
        return;
    }
    history = new HistoryDialog(settings.imageDirectory(), settings.historyLimit);
    history->setAttribute(Qt::WA_DeleteOnClose);
    connect(history, &HistoryDialog::pinRequested, this,
        [this](const QImage& image) { pin(image, QCursor::pos()); });
    history->show();
    history->activateWindow();
}
void Application::pin(const QImage& image, QPoint center)
{
    if (image.isNull())
        return;
    auto screen = QGuiApplication::screenAt(center);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    auto widget = new Pin(image, screen, center, settings.pinOpacity);
    pins.removeIf([](const auto& p) { return !p; });
    pins.append(widget);
    widget->show();
}
void Application::startScroll()
{
    if (document.hasMasks()) {
        setEditorStatus("滚动截图采集实时画面，请先撤销遮挡和马赛克。");
        return;
    }
    const auto area = document.selection.toAlignedRect().translated(document.desktopOrigin);
    if (area.width() < 48 || area.height() < 64) {
        setEditorStatus("滚动选区至少需要 48 × 64。");
        return;
    }
    recognition.cancel();
    showEditor(false);
    finishScroll->setVisible(true);
    cancelScroll->setVisible(true);
    tray.setToolTip("滚动截图 · 正在准备");
    tray.setIcon(recordingIcon(QColor("#e8b35e")));
    scrollControls = new ScrollControls(area);
    connect(scrollControls, &ScrollControls::finishRequested, this, [this] { scroll.finish(); });
    connect(scrollControls, &ScrollControls::cancelRequested, this, [this] {
        resetScroll();
        showEditor(true);
    });
    scroll.start(area, settings.scrollInterval);
}
void Application::resetScroll()
{
    scroll.cancel();
    if (scrollControls) {
        scrollControls->hide();
        scrollControls->deleteLater();
        scrollControls = nullptr;
    }
    finishScroll->setVisible(false);
    cancelScroll->setVisible(false);
    tray.setIcon(QIcon(":/mokou-screenshot.svg"));
    tray.setToolTip("Mokou Screenshot · " + captureShortcut(captureAction));
}
void Application::runRecognition(AiClient::Task task)
{
    if (recognition.busy())
        return;
    if (document.selection.isEmpty()) {
        recognition.request(task);
        return;
    }
    if (!recognition.configured(task)) {
        ShowSettings();
        if (recognition.configured(task))
            setEditorStatus("配置已更新，请再次点击要执行的识别操作。");
        return;
    }
    recognition.request(task);
}
void Application::ShowSettings()
{
    if (modalOpen || saving || scroll.active() || recorder.busy())
        return;
    cancelCapture();
    if (history)
        history->close();
    cancelScheduledRecording();
    recognition.cancel();
    modalOpen = true;
    showEditor(false);
    const Settings before = settings;
    SettingsDialog dialog(settings);
    if (dialog.exec() == QDialog::Accepted) {
        applyEditorPreferences();
        recognition.settingsChanged(before);
        History::retain(settings.historyLimit);
    }
    modalOpen = false;
    showEditor(true);
}
void Application::collage()
{
    cancelScheduledRecording();
    recognition.cancel();
    modalOpen = true;
    showEditor(false);
    CollageDialog dialog(document.crop());
    connect(&dialog, &CollageDialog::saveRequested, this,
        [this, &dialog] { saveImage(dialog.composition(), &dialog); });
    dialog.exec();
    modalOpen = false;
    showEditor(true);
}
void Application::record(bool sys, bool mic)
{
    if (document.selection.isEmpty())
        return;
    const auto region = document.selection.toAlignedRect().translated(document.desktopOrigin);
    recognition.cancel();
    recordScheduled = true;
    const auto requestId = ++recordingRequest;
    const auto sessionId = editorGeneration;
    showEditor(false);
    // Let the compositor remove the frozen overlay before opening the live stream.
    QTimer::singleShot(180, this, [this, region, sys, mic, requestId, sessionId] {
        if (!recordScheduled || requestId != recordingRequest || sessionId != editorGeneration)
            return;
        recordScheduled = false;
        recorder.start(region, settings, sys, mic);
        if (recorder.busy())
            closeEditor();
        else
            showEditor(true);
    });
}
void Application::Stop()
{
    if (scroll.active()) {
        scroll.finish();
        return;
    }
    if (recordScheduled) {
        cancelScheduledRecording();
        showEditor(true);
        return;
    }
    recorder.stop();
}
QString Application::Status() const
{
    if (saving)
        return "saving";
    if (scroll.active())
        return "scrolling";
    if (recordScheduled || recorder.state() == Recorder::State::Starting)
        return "starting";
    if (recorder.state() == Recorder::State::Recording)
        return "recording";
    if (recorder.state() == Recorder::State::Finishing)
        return "finishing";
    if (modalOpen)
        return "dialog";
    if (history && history->isVisible())
        return "history";
    return capturePending() ? "capturing" : !overlays.isEmpty() ? "editing" : "idle";
}
void Application::Quit()
{
    if (quitting)
        return;
    quitting = true;
    if (saving)
        return;
    cancelCapture();
    closeEditor();
    if (recorder.busy())
        recorder.stop();
    else
        qApp->quit();
}
void Application::Demo()
{
    demo();
}
void Application::watchScreen(QScreen* screen)
{
    connect(screen, &QScreen::geometryChanged, this, &Application::screenLayoutChanged);
    connect(screen, &QScreen::logicalDotsPerInchChanged, this, &Application::screenLayoutChanged);
}
void Application::screenLayoutChanged()
{
    const bool wasActive = capturePending() || !overlays.isEmpty();
    cancelCapture();
    closeEditor();
    if (wasActive)
        announce("显示布局已变化，请重新截图。");
}
void Application::demo()
{
    if (quitting || saving || modalOpen || recorder.busy() || capturePending() || !overlays.isEmpty())
        return;
    const QSize size = desktopGeometry().size();
    QImage image(size, QImage::Format_RGB32);
    image.fill(QColor("#e8eee7"));
    QPainter p(&image);
    QLinearGradient gradient(0, 0, size.width(), size.height());
    gradient.setColorAt(0, QColor("#d9efe1"));
    gradient.setColorAt(1, QColor("#d6dee9"));
    p.fillRect(image.rect(), gradient);
    p.setPen(QColor("#203a33"));
    QFont font = p.font();
    font.setPixelSize(48);
    font.setBold(true);
    p.setFont(font);
    p.drawText(QPoint(120, 170), "Mokou Screenshot");
    font.setPixelSize(24);
    font.setBold(false);
    p.setFont(font);
    p.drawText(QPoint(120, 230), "框住这一刻，留下有用的部分。");
    p.drawText(QPoint(120, 280), "选择 · 标注 · 拼接 · OCR · 翻译 · 录屏");
    p.fillRect(QRect(120, 340, 520, 240), QColor("#fcfaf2"));
    p.drawText(QRect(148, 360, 464, 190), Qt::TextWordWrap,
        "这是演示画布。拖动框选后可继续调整边框，使用画笔、直线、遮挡和取色。确认会保存并复制。");
    p.end();
    openEditor(image, true);
}

void Application::applyEditorPreferences()
{
    if (!settings.windowSnap)
        document.windowFrames.clear();
    document.localOcr = settings.localOcr;
    document.apiHost = AiClient::endpoint(settings.api.baseUrl).host();
    document.showHints = settings.showHints;
    document.shadeOpacity = settings.shadeOpacity;
    document.mergeParagraphs = settings.mergeParagraphs;
    document.textFont = settings.textFont;
    document.textColor = settings.textColor;
    document.pickerZoom = settings.pickerZoom;
    document.readingOpacity = settings.readingOpacity;
    document.textBackgroundOpacity = settings.textBackgroundOpacity;
    emit document.changed();
}
void Application::saveEditorPreferences()
{
    settings.mergeParagraphs = document.mergeParagraphs;
    settings.textFont = document.textFont;
    settings.textColor = document.textColor;
    settings.pickerZoom = document.pickerZoom;
    settings.readingOpacity = document.readingOpacity;
    settings.textBackgroundOpacity = document.textBackgroundOpacity;
    QString error;
    if (!settings.save(&error))
        setEditorStatus(error);
}
void Application::cancelScheduledRecording()
{
    recordScheduled = false;
    ++recordingRequest;
}
