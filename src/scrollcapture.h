#pragma once
#include "capture.h"
#include "scrollimage.h"
#include <QTimer>
class ScrollCapture final : public QObject
{
    Q_OBJECT
public:
    ScrollCapture();
    void start(QRect area, int interval);
    void cancel();
    void finish();
    bool active() const
    {
        return !area.isEmpty();
    }
signals:
    void progress(int count, const QString& message);
    void completed(const QImage& image, int count, const QString& reason);

private:
    Capture source;
    QTimer timer, timeout;
    QRect area;
    ScrollImage frames;
    quint64 generation = 0;
    enum class Stage { Waiting, Reading, Matching, Assembling };
    Stage stage = Stage::Waiting;
    bool finishing = false, finalSample = false;
    void sample();
    void receive(const QImage& image);
    void complete(const QString& reason);
};
