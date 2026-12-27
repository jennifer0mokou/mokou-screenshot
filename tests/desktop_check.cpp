#include "application.h"
#include "history.h"
#include "overlay.h"
#include "pin.h"
#include "qr_fixture.h"
#include "scrollwidgets.h"
#include "textoverlay.h"
#include <LayerShellQt/Window>
#include <QApplication>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>
#include <unistd.h>

// Virtual KWin runs without plasmashell. Serve only the tray registration
// handshake, then exercise the application's real StatusNotifierItem.
class TrayHost : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ available CONSTANT)
    Q_PROPERTY(int ProtocolVersion READ protocol CONSTANT)
public:
    bool available() const
    {
        return true;
    }
    int protocol() const
    {
        return 0;
    }
public slots:
    void RegisterStatusNotifierItem(const QString& service)
    {
        const auto path
            = service.startsWith('/') ? message().service() + service : service + "/StatusNotifierItem";
        puts(qPrintable(path));
        fflush(stdout);
    }
};

template <class T> T* visibleWindow()
{
    for (auto widget : QApplication::topLevelWidgets())
        if (auto result = qobject_cast<T*>(widget); result && result->isVisible())
            return result;
    return nullptr;
}

class DesktopCheck : public QObject
{
    Q_OBJECT
    QProcess host;
private slots:
    void initTestCase()
    {
        host.start(QCoreApplication::applicationFilePath(), { "--tray-host" });
        QVERIFY(host.waitForReadyRead(3000));
        QCOMPARE(host.readLine().trimmed(), QByteArray("ready"));
    }
    void cleanupTestCase()
    {
        host.terminate();
        host.waitForFinished(1500);
    }
    void nativeTray()
    {
        QTemporaryDir output;
        QVERIFY(output.isValid());
        QSettings config;
        config.setValue("storage/images", output.path());
        config.setValue("storage/notify", false);
        config.sync();
        Application controller;
        controller.demo();
        QTRY_VERIFY(visibleWindow<Overlay>());
        auto editor = visibleWindow<Overlay>();
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        QTest::mousePress(editor, Qt::LeftButton, {}, QPoint(40, 100));
        QTest::mouseRelease(editor, Qt::LeftButton, {}, QPoint(640, 400));
        auto save = editor->findChild<QPushButton*>("save");
        QVERIFY(save && save->isVisible());
        QTest::mouseClick(save, Qt::LeftButton);
        QTRY_COMPARE(controller.Status(), QString("idle"));
        QTRY_VERIFY(host.canReadLine());
        const auto item = QString::fromUtf8(host.readLine().trimmed());
        auto activateTray = [item] {
            auto event = QDBusMessage::createMethodCall(
                item.section('/', 0, 0), "/StatusNotifierItem", "org.kde.StatusNotifierItem", "Activate");
            event << 10 << 10;
            QDBusConnection::sessionBus().asyncCall(event);
        };
        activateTray();
        QTRY_VERIFY(visibleWindow<HistoryDialog>());
        QCOMPARE(controller.Status(), QString("history"));
        auto dialog = visibleWindow<HistoryDialog>();
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        auto list = dialog->findChild<QListWidget*>();
        QVERIFY(list);
        QCOMPARE(list->count(), 1);
        QTRY_VERIFY(!list->item(0)->icon().isNull());
        const auto point = list->visualItemRect(list->item(0)).center();
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, point);
        QVERIFY(click(dialog, "钉在桌面"));
        QTRY_VERIFY(visibleWindow<Pin>());
        auto pin = visibleWindow<Pin>();
        QVERIFY(QTest::qWaitForWindowExposed(pin));
        QTest::mouseClick(pin, Qt::MiddleButton);
        QTRY_VERIFY(!visibleWindow<Pin>());
        activateTray();
        QTRY_VERIFY(visibleWindow<HistoryDialog>());
        list = visibleWindow<HistoryDialog>()->findChild<QListWidget*>();
        QVERIFY(QTest::qWaitForWindowExposed(list));
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, point);
        QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, point);
        QTRY_VERIFY(!visibleWindow<HistoryDialog>());
        QCOMPARE(QApplication::clipboard()->image().size(), QSize(600, 300));
        config.clear();
    }
    void nativeWindowSelection()
    {
        QProcess viewer;
        viewer.start(QCoreApplication::applicationFilePath(), { "--synthetic-document" });
        const auto cleanup = qScopeGuard([&] {
            viewer.terminate();
            viewer.waitForFinished(1500);
        });
        QVERIFY(viewer.waitForReadyRead(3000));
        WindowSnapshot windows;
        windows.start();
        const auto screen = QGuiApplication::primaryScreen()->geometry();
        QTRY_VERIFY_WITH_TIMEOUT(!windows.frontToBack(screen).isEmpty(), 1500);
        const auto frame = windows.frontToBack(screen).first();
        QCOMPARE(frame.size(), QSize(690, 360));
        // Wait for KWin’s window-open animation, not for our capture callbacks.
        QTest::qWait(450);
        Application controller;
        controller.Capture();
        QTRY_VERIFY(visibleWindow<Overlay>());
        auto editor = visibleWindow<Overlay>();
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        QTest::mouseMove(editor, frame.center());
        QTest::mouseClick(editor, Qt::LeftButton, {}, frame.center());
        QVERIFY(editor->findChild<QPushButton*>("save")->isVisible());
        if (qEnvironmentVariableIsSet("MOKOU_REAL_OCR")) {
            QVERIFY(click(editor, "二维码"));
            auto result = editor->findChild<QPlainTextEdit*>("readingContent");
            QVERIFY(result);
            QTRY_COMPARE_WITH_TIMEOUT(result->toPlainText(), QString("mokou-qr-local"), 7000);
            QTest::keyClick(editor, Qt::Key_C, Qt::ControlModifier);
            QCOMPARE(QApplication::clipboard()->text(), QString("mokou-qr-local"));
            QVERIFY(click(editor, "关闭"));
            QVERIFY(click(editor, "OCR"));
            auto layer = editor->findChild<TextOverlay*>();
            QTRY_VERIFY_WITH_TIMEOUT(layer->plainText().contains("Hello world"), 7000);
            QTest::keyClick(editor, Qt::Key_C, Qt::ControlModifier);
            QVERIFY(QApplication::clipboard()->text().contains("Hello world"));
            QVERIFY(QApplication::clipboard()->text().contains("这是一个测试页面的正文"));
            QTest::keyClick(editor, Qt::Key_S);
        }
        QVERIFY(QTest::qWaitForWindowActive(editor));
        QTest::keyClick(editor, Qt::Key_P);
        QTRY_VERIFY(visibleWindow<Pin>());
        auto pin = visibleWindow<Pin>();
        QVERIFY(QTest::qWaitForWindowExposed(pin));
        QTest::keyClick(pin, Qt::Key_C, Qt::ControlModifier);
        const auto scale = qEnvironmentVariable("MOKOU_TEST_SCALE").toDouble();
        const auto image = QApplication::clipboard()->image();
        QCOMPARE(image.size(), frame.size() * scale);
        QCOMPARE(image.pixelColor(3, 50), QColor(Qt::white));
        QCOMPARE(image.pixelColor(image.width() - 4, 50), QColor(Qt::white));
        if (const auto out = qEnvironmentVariable("MOKOU_WINDOW_PREVIEW"); !out.isEmpty())
            image.save(out + QString::number(scale) + ".png");
        QTest::mouseDClick(pin, Qt::LeftButton);
        QTRY_VERIFY(!visibleWindow<Pin>());
    }
    void nativeScroll_data()
    {
        QTest::addColumn<QString>("action");
        for (const auto name : { "capture", "editor", "copy", "pin", "back" })
            QTest::newRow(name) << QString::fromLatin1(name);
    }
    void nativeScroll()
    {
        if (!qEnvironmentVariableIsSet("MOKOU_VIRTUAL_SCROLL_TEST")
            || QGuiApplication::platformName() != "wayland")
            QSKIP("Opt-in in a dedicated virtual KWin session only");
        QProcess viewer;
        viewer.setProcessChannelMode(QProcess::SeparateChannels);
        viewer.start(QCoreApplication::applicationFilePath(), { "--synthetic-scroll-page" });
        const auto cleanup = qScopeGuard([&] {
            viewer.terminate();
            viewer.waitForFinished(1500);
        });
        QVERIFY(viewer.waitForReadyRead(3000));
        const auto scale = qEnvironmentVariable("MOKOU_TEST_SCALE").toDouble();
        QVERIFY(scale > 0);
        qInfo("Virtual capture at requested scale %.2f", scale);
        QFETCH(QString, action);
        if (action != "capture") {
            verifyScrollEditor(viewer, scale, action);
            return;
        }
        ScrollCapture scroll;
        QSignalSpy done(&scroll, &ScrollCapture::completed);
        int requested = 0;
        connect(&scroll, &ScrollCapture::progress, this, [&](int count, const QString&) {
            if (count == 3)
                scroll.finish();
            else if (count > requested) {
                requested = count;
                viewer.write("n");
            }
        });
        scroll.start(QRect(0, 0, 640, 600), 350);
        QVERIFY(!done.isEmpty() || done.wait(8000));
        QVERIFY2(done.first()[2].toString().isEmpty(), qPrintable(done.first()[2].toString()));
        QCOMPARE(done.first()[1].toInt(), 3);
        QCOMPARE(done.first()[0].value<QImage>().size(), QSize(640, 1000) * scale);
    }

private:
    static bool click(QWidget* root, const QString& label)
    {
        for (auto button : root->findChildren<QPushButton*>()) {
            if (button->text() == label && button->isVisible() && button->isEnabled()) {
                QTest::mouseClick(button, Qt::LeftButton);
                return true;
            }
        }
        return false;
    }
    void verifyScrollEditor(QProcess& viewer, qreal scale, const QString& action)
    {
        QTemporaryDir output;
        QVERIFY(output.isValid());
        QSettings config;
        config.setValue("storage/images", output.path());
        config.setValue("storage/notify", false);
        config.setValue("editor/scrollInterval", 350);
        config.sync();
        Application controller;
        controller.Capture();
        QTRY_COMPARE(controller.Status(), QString("editing"));
        auto overlay = visibleWindow<Overlay>();
        QVERIFY(overlay);
        QVERIFY(QTest::qWaitForWindowExposed(overlay));
        QTest::mousePress(overlay, Qt::LeftButton, {}, QPoint(20, 20));
        QTest::mouseRelease(overlay, Qt::LeftButton, {}, QPoint(620, 580));
        QVERIFY(click(overlay, "滚动"));
        QVERIFY(click(overlay, "开始滚动截图"));
        QCOMPARE(controller.Status(), QString("scrolling"));
        ScrollControls* controls = nullptr;
        for (auto widget : QApplication::topLevelWidgets())
            if (auto bar = qobject_cast<ScrollControls*>(widget); bar && bar->isVisible())
                controls = bar;
        QVERIFY(controls);
        QPointer<QLabel> progress = controls->findChild<QLabel*>();
        QVERIFY(progress);
        for (int frame = 1; frame <= 3; ++frame) {
            QTRY_VERIFY_WITH_TIMEOUT(
                progress && progress->text().contains(QString("%1 帧").arg(frame)), 3000);
            if (frame < 3)
                viewer.write("n");
        }
        QApplication::clipboard()->clear();
        QTimer confirm;
        bool clicked = false;
        connect(&confirm, &QTimer::timeout, this, [&] {
            auto preview = qobject_cast<ScrollPreview*>(QApplication::activeModalWidget());
            if (!preview)
                return;
            confirm.stop();
            const QMap<QString, QString> labels { { "copy", "仅复制" }, { "pin", "贴图" },
                { "back", "返回框选" }, { "editor", "保存并复制" } };
            clicked = click(preview, labels.value(action));
            if (!clicked)
                preview->reject();
        });
        confirm.start(50);
        controller.Capture(); // The screenshot shortcut finishes capture and opens the preview.
        QTRY_VERIFY_WITH_TIMEOUT(clicked, 6000);
        if (action == "back") {
            QTRY_COMPARE(controller.Status(), QString("editing"));
            QCOMPARE(visibleWindow<Overlay>(), overlay);
            QVERIFY(overlay->findChild<QPushButton*>("save")->isVisible());
            QVERIFY(QDir(output.path()).entryList(QDir::Files).isEmpty());
            QVERIFY(QApplication::clipboard()->image().isNull());
            QTest::keyClick(overlay, Qt::Key_C, Qt::ControlModifier);
            QTRY_COMPARE(controller.Status(), QString("idle"));
            QCOMPARE(QApplication::clipboard()->image().size(), QSize(600, 560) * scale);
            return;
        }
        QTRY_COMPARE_WITH_TIMEOUT(controller.Status(), QString("idle"), 6000);
        const auto entries = History::entries(output.path(), 20);
        if (action != "editor") {
            QVERIFY(entries.isEmpty());
            QVERIFY(QDir(output.path()).entryList(QDir::Files).isEmpty());
            if (action == "pin") {
                QTRY_VERIFY(visibleWindow<Pin>());
                auto pin = visibleWindow<Pin>();
                QVERIFY(QTest::qWaitForWindowExposed(pin));
                QTest::keyClick(pin, Qt::Key_C, Qt::ControlModifier);
                QTest::mouseDClick(pin, Qt::LeftButton);
                QTRY_VERIFY(!visibleWindow<Pin>());
            }
            QCOMPARE(QApplication::clipboard()->image().size(), QSize(600, 960) * scale);
            return;
        }
        QCOMPARE(entries.size(), 1);
        const QImage saved(entries.first());
        QCOMPARE(saved.size(), QSize(600, 960) * scale);
        QCOMPARE(QApplication::clipboard()->image().convertToFormat(QImage::Format_RGB32),
            saved.convertToFormat(QImage::Format_RGB32));
    }
};
int main(int argc, char** argv)
{
    if (!qEnvironmentVariableIsSet("MOKOU_VIRTUAL_SCROLL_TEST"))
        return 1;
    QTemporaryDir dir;
    if (!dir.isValid())
        return 1;
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setOrganizationName("MokouTest");
    app.setApplicationName("Desktop");
    if (app.platformName() != "wayland")
        return 1;
    if (app.arguments().contains("--tray-host")) {
        auto bus = QDBusConnection::sessionBus();
        TrayHost watcher;
        if (!bus.registerObject("/StatusNotifierWatcher", &watcher,
                QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties)
            || !bus.registerService("org.kde.StatusNotifierWatcher"))
            return 1;
        puts("ready");
        fflush(stdout);
        return app.exec();
    }
    if (app.arguments().contains("--synthetic-document")) {
        QPixmap page(690, 360);
        page.fill(Qt::white);
        QPainter painter(&page);
        painter.drawImage(370, 30, qrSample());
        QFont font("Noto Sans CJK JP");
        font.setPixelSize(30);
        painter.setFont(font);
        painter.drawText(20, 100, "Hello world");
        painter.drawText(20, 158, "这是一个测试");
        painter.drawText(20, 199, "页面的正文。");
        painter.end();
        QLabel window;
        window.setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        window.setPixmap(page);
        window.setFixedSize(page.size());
        window.show();
        if (!QTest::qWaitForWindowExposed(&window))
            return 2;
        puts("ready");
        fflush(stdout);
        return app.exec();
    }
    if (app.arguments().contains("--synthetic-scroll-page")) {
        QImage page(640, 1000, QImage::Format_RGB32);
        QRandomGenerator generator(581);
        for (int y = 0; y < page.height(); ++y)
            for (int x = 0; x < page.width(); ++x)
                page.setPixel(x, y, generator.generate() | 0xff000000);
        QLabel viewport;
        viewport.setAlignment(Qt::AlignTop | Qt::AlignLeft);
        viewport.setPixmap(QPixmap::fromImage(page.copy(0, 0, 640, 600)));
        viewport.setWindowFlags(Qt::FramelessWindowHint);
        viewport.resize(viewport.screen()->size());
        viewport.winId();
        auto layer = LayerShellQt::Window::get(viewport.windowHandle());
        using Layer = LayerShellQt::Window;
        layer->setLayer(Layer::LayerTop);
        layer->setAnchors(
            Layer::Anchors(Layer::AnchorLeft) | Layer::AnchorTop | Layer::AnchorRight | Layer::AnchorBottom);
        layer->setExclusiveZone(-1);
        layer->setScope("mokou-virtual-test");
        viewport.show();
        if (!QTest::qWaitForWindowExposed(&viewport))
            return 2;

        QSocketNotifier notifier(STDIN_FILENO, QSocketNotifier::Read);
        int offset = 0;
        QObject::connect(&notifier, &QSocketNotifier::activated, &viewport, [&] {
            char c;
            if (read(STDIN_FILENO, &c, 1) != 1) {
                app.quit();
                return;
            }
            offset += 200;
            viewport.setPixmap(QPixmap::fromImage(page.copy(0, offset, 640, 600)));
        });
        puts("ready");
        fflush(stdout);
        return app.exec();
    }
    DesktopCheck test;
    return QTest::qExec(&test, argc, argv);
}
#include "desktop_check.moc"
