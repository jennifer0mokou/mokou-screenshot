#pragma once
#include <QFrame>
class QLabel;
class QPlainTextEdit;
class ReadingPanel : public QFrame
{
    Q_OBJECT
public:
    explicit ReadingPanel(QWidget* parent);
    void fitNear(const QRect& toolbar, const QRect& available);
    void present(const QString& text, bool qr = false);
    void copyText();
signals:
    void dismissed();
    void copied();

protected:
    bool eventFilter(QObject*, QEvent*) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QLabel* title;
    QPlainTextEdit* content;
};
