#pragma once
#include "capture.h"
#include "document.h"
#include "recognition.h"
#include "recorder.h"
#include "scrollcapture.h"
#include "settings.h"
#include "windowsnapshot.h"
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QPointer>
#include <QSystemTrayIcon>
#include <functional>
#include <memory>
class ScrollControls;
class QDialog;
class QAction;
class QMenu;
class Pin;
class HistoryDialog;
class Overlay;
class QScreen;
class Application : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.fedokou.MokouScreenshot")
public:
    explicit Application(QObject* parent = nullptr);
    ~Application() override;
    void demo();
public slots:
    Q_SCRIPTABLE void Capture();
    Q_SCRIPTABLE void ShowSettings();
    Q_SCRIPTABLE void Stop();
    Q_SCRIPTABLE void Quit();
    Q_SCRIPTABLE void Demo();
    Q_SCRIPTABLE QString Status() const;

private:
    Settings settings;
    Document document;
    class Capture capture;
    ScrollCapture scroll;
    QPointer<ScrollControls> scrollControls;
    WindowSnapshot windows;
    QTimer captureDelay;
    QDeadlineTimer frameDeadline;
    QImage frozen;
    void beginCapture();
    void presentCapture();
    void cancelCapture();
    bool capturePending() const;
    QList<QPointer<Pin>> pins;
    QPointer<HistoryDialog> history;
    QAction *finishScroll, *cancelScroll;
    bool saving = false;
    RecognitionController recognition;
    Recorder recorder;
    QList<QPointer<Overlay>> overlays;
    QAction *captureAction, *stopAction;
    std::unique_ptr<QMenu> trayMenu;
    QSystemTrayIcon tray;
    QTimer recordingClock;
    QElapsedTimer elapsed;
    quint64 editorGeneration = 0, recordingRequest = 0;
    bool recordScheduled = false;
    QRect captureGeometry;
    bool quitting = false, modalOpen = false;
    void setupTray();
    void setupRecording();
    void applyEditorPreferences();
    void saveEditorPreferences();
    void openEditor(const QImage& image, bool demo = false);
    void closeEditor();
    void showEditor(bool show);
    void saveImage(std::function<QImage()> compose, QDialog* source = nullptr);
    void openHistory();
    void pin(const QImage& image, QPoint center);
    void startScroll();
    void resetScroll();
    void runRecognition(AiClient::Task task);
    void cancelScheduledRecording();
    void collage();
    void record(bool systemAudio, bool microphone);
    void announce(const QString& message, bool error = false);
    void setEditorStatus(const QString& text);
    void watchScreen(QScreen* screen);
    void screenLayoutChanged();
};
