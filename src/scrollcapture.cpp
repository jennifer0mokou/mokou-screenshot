#include "scrollcapture.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>
ScrollCapture::ScrollCapture()
{
    timer.setSingleShot(true);
    timeout.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &ScrollCapture::sample);
    connect(&timeout, &QTimer::timeout, this, [this] { complete("长时间没有新内容，已停止采集。"); });
    connect(&source, &Capture::ready, this, &ScrollCapture::receive);
    connect(&source, &Capture::failed, this, &ScrollCapture::complete);
}
void ScrollCapture::start(QRect region, int interval)
{
    cancel();
    area = region;
    timer.setInterval(interval);
    timeout.start(45000);
    QTimer::singleShot(220, this, [this, id = generation] {
        if (id == generation)
            sample();
    });
}
void ScrollCapture::cancel()
{
    ++generation;
    area = {};
    frames = {};
    stage = Stage::Waiting;
    finishing = finalSample = false;
    timer.stop();
    timeout.stop();
    source.cancel();
}
void ScrollCapture::sample()
{
    if (!active() || stage != Stage::Waiting)
        return;
    finalSample = finishing;
    stage = Stage::Reading;
    source.start(area);
}
void ScrollCapture::finish()
{
    if (!active() || finishing || stage == Stage::Assembling)
        return;
    finishing = true;
    timer.stop();
    // A frame already in flight predates the user's last scroll movement.
    // Finish with one sample requested after the shortcut.
    sample();
}
void ScrollCapture::receive(const QImage& image)
{
    if (!active())
        return;
    stage = Stage::Matching;
    using Match = QPair<ScrollImage, ScrollImage::Result>;
    auto work = new QFutureWatcher<Match>(this);
    connect(work, &QFutureWatcherBase::finished, this, [this, work, id = generation] {
        work->deleteLater();
        if (generation != id)
            return;
        stage = Stage::Waiting;
        const auto [next, result] = work->result();
        frames = next;
        if (result == ScrollImage::Full) {
            complete("已达到长图上限，保留已拼接内容。");
            return;
        }
        const QString hint = result == ScrollImage::Uncertain
            ? "无法确认重叠，已跳过本帧。请回滚一点再慢慢下滚。"
            : QString();
        if (finishing) {
            if (finalSample)
                complete(hint);
            else
                sample();
            return;
        }
        if (result == ScrollImage::Added)
            timeout.start();
        timer.start();
        emit progress(frames.count(), hint);
    });
    work->setFuture(QtConcurrent::run([previous = frames, image]() mutable {
        const auto result = previous.append(image);
        return Match(previous, result);
    }));
}
void ScrollCapture::complete(const QString& reason)
{
    if (!active() || stage == Stage::Assembling)
        return;
    stage = Stage::Assembling;
    const auto id = ++generation;
    timer.stop();
    timeout.stop();
    source.cancel();
    auto work = new QFutureWatcher<QImage>(this);
    connect(work, &QFutureWatcherBase::finished, this, [this, id, work, count = frames.count(), reason] {
        work->deleteLater();
        if (id != generation)
            return;
        const auto image = work->result();
        cancel();
        emit completed(image, count, reason);
    });
    work->setFuture(QtConcurrent::run([frames = std::move(frames)] { return frames.image(); }));
}
