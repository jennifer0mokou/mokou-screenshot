#pragma once
#include <QDialog>
class QLabel;
class ScrollControls final : public QWidget
{
    Q_OBJECT
public:
    ScrollControls(const QRect& area);
    void progress(int count, const QString& message);
signals:
    void finishRequested();
    void cancelRequested();

private:
    QLabel* text;
};
class ScrollPreview final : public QDialog
{
    Q_OBJECT
public:
    ScrollPreview(const QImage& image, int count, const QString& reason);
signals:
    void saveRequested();
    void copyRequested();
    void pinRequested();
};
