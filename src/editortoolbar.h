#pragma once
#include "document.h"
#include <QFrame>
#include <QPointer>
#include <functional>
class QLabel;
class QToolButton;
class QVBoxLayout;
class EditorToolbar : public QFrame
{
    Q_OBJECT
public:
    explicit EditorToolbar(Document* document, QWidget* overlay);
    ~EditorToolbar() override;
    void setStatus(const QString& text);
    void setBusy(bool busy);
    void positionOptions();
    void editMark();
    void closeOptions();
    bool finishMarkEdit();
signals:
    void toolRequested(Document::Tool tool);
    void ocrRequested();
    void translateRequested();
    void describeRequested();
    void settingsRequested();
    void collageRequested();
    void recordRequested(bool systemAudio, bool microphone);
    void accepted();
    void copyRequested();
    void pinRequested();
    void scrollRequested();
    void qrRequested();
    void canceled();
    void cancelRecognitionRequested();
    void preferencesChanged();
    void copyTextRequested();
    void layoutChanged();

protected:
    bool eventFilter(QObject*, QEvent*) override;

private:
    Document* doc;
    QWidget* surface;
    QPointer<QFrame> options;
    QVBoxLayout* optionsLayout;
    QWidget* optionAnchor = nullptr;
    QLabel* status;
    QToolButton* cancelTask;
    QWidget* editButton;
    void addTools(QVBoxLayout* main);
    void addActions(QVBoxLayout* main);
    void addFeedback(QVBoxLayout* main);
    void scrollOptions(QWidget* anchor);
    bool busy = false;
    std::function<bool()> applyEdit;
    void openOptions(QWidget* anchor, const QString& title);
    void textOptions(QWidget* anchor);
    void pickerOptions(QWidget* anchor);
    void brushOptions(QWidget* anchor);
    void recordingOptions(QWidget* anchor);
    void moreOptions(QWidget* anchor);
    void palette(QVBoxLayout* layout, bool text);
    void styleChanged();
};
