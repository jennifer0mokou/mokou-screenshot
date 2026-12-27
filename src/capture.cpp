#include "capture.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QSocketNotifier>
#include <cerrno>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace
{
constexpr qsizetype maxFrameBytes = 512 * 1024 * 1024;
}
Capture::Capture(QObject* p)
    : QObject(p)
{
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { fail("桌面捕获超时，请检查 KWin 会话是否正常。"); });
}
Capture::~Capture()
{
    cleanup();
}
void Capture::cleanup()
{
    ++generation;
    timeout.stop();
    if (notifier) {
        notifier->setEnabled(false);
        notifier->deleteLater();
        notifier = nullptr;
    }
    if (fd >= 0)
        ::close(fd);
    fd = -1;
    eof = false;
    bytes.clear();
    dimensions = {};
    received = 0;
}
void Capture::cancel()
{
    cleanup();
}
void Capture::fail(const QString& s)
{
    cleanup();
    emit failed(s);
}
void Capture::start(const QRect& area)
{
    if (busy())
        return;
    const auto requestId = ++generation;
    int pipes[2];
    if (::pipe2(pipes, O_CLOEXEC | O_NONBLOCK)) {
        emit failed("无法创建截图数据管道。");
        return;
    }
    fd = pipes[0];
    // A larger pipe reduces writer stalls on high-resolution frames.
    // The kernel can refuse this hint; the default capacity works too.
    (void)::fcntl(fd, F_SETPIPE_SZ, 1024 * 1024);
    QDBusUnixFileDescriptor output(pipes[1]);
    ::close(pipes[1]);
    notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this] { readAvailable(); });
    auto call = QDBusMessage::createMethodCall("org.kde.KWin.ScreenShot2", "/org/kde/KWin/ScreenShot2",
        "org.kde.KWin.ScreenShot2", area.isEmpty() ? "CaptureWorkspace" : "CaptureArea");
    QVariantMap options { { "include-cursor", false }, { "native-resolution", true } };
    QVariantList arguments;
    if (!area.isEmpty())
        arguments << area.x() << area.y() << uint(area.width()) << uint(area.height());
    arguments << options << QVariant::fromValue(output);
    call.setArguments(arguments);
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 15000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, requestId] {
        QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        if (requestId != generation || !busy())
            return;
        if (reply.isError()) {
            fail("KDE 无法捕获屏幕：" + reply.error().message()
                + "\n请先运行 scripts/install.sh 注册应用权限，再从应用菜单启动。");
            return;
        }
        if (prepare(reply.value()))
            readAvailable();
    });
    timeout.start(15000);
}
bool Capture::prepare(const QVariantMap& meta)
{
    const int w = meta.value("width").toInt(), h = meta.value("height").toInt();
    stride = meta.value("stride").toInt();
    const qint64 expected = qint64(h) * stride;
    if (w <= 0 || h <= 0 || stride <= 0 || w > 32768 || h > 32768 || expected > maxFrameBytes) {
        fail("KWin 返回了无效的图像尺寸。");
        return false;
    }
    const int value = meta.value("format").toInt();
    if (value <= QImage::Format_Invalid || value >= QImage::NImageFormats) {
        fail("KWin 返回了无效的像素格式。");
        return false;
    }
    format = QImage::Format(value);
    const QImage row(w, 1, format);
    if (row.isNull() || stride < (qint64(w) * row.depth() + 7) / 8) {
        fail("KWin 返回了无效的图像行跨度。");
        return false;
    }
    if (received > expected) {
        fail("截图数据尺寸与元数据不一致。");
        return false;
    }
    dimensions = { w, h };
    bytes.resizeForOverwrite(expected);
    return true;
}
void Capture::readAvailable()
{
    if (fd < 0)
        return;
    // The pipe may become readable before the D-Bus reply. Preserve its prefix,
    // then read directly into the final allocation once the stride is known.
    constexpr qsizetype chunk = 65536;
    qsizetype budget = 4 * 1024 * 1024;
    while (!eof && budget > 0) {
        if (received == bytes.size()) {
            if (dimensions.isValid())
                break;
            if (received == maxFrameBytes) {
                // Wait for the metadata before accepting a frame at the limit.
                notifier->setEnabled(false);
                return;
            }
            bytes.resizeForOverwrite(received + chunk);
        }
        const auto count = ::read(fd, bytes.data() + received, qMin(budget, bytes.size() - received));
        if (count > 0) {
            received += count;
            budget -= count;
        } else if (count == 0) {
            eof = true;
            notifier->setEnabled(false);
        } else {
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN) {
                fail("读取截图数据失败。");
                return;
            }
            break;
        }
    }
    if (!dimensions.isValid())
        return;
    if (received == bytes.size())
        finish();
    else if (eof)
        fail("截图数据不完整，请重新截图。");
}
void Capture::finish()
{
    // The last shallow QImage copy owns the frame, including in background tasks.
    auto storage = std::make_unique<QByteArray>(std::move(bytes));
    QImage result(
        reinterpret_cast<const uchar*>(storage->constData()), dimensions.width(), dimensions.height(), stride,
        format, [](void* data) { delete static_cast<QByteArray*>(data); }, storage.get());
    if (result.isNull()) {
        fail("无法解析 KWin 图像。");
        return;
    }
    storage.release();
    cleanup();
    emit ready(result);
}
