#include "ocr.h"
#include "processenvironment.h"
#include "textresult.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrentRun>
OcrClient::OcrClient(QObject* parent, const QString& runtime)
    : QObject(parent)
{
    root = runtime.isEmpty() ? qEnvironmentVariable("MOKOU_OCR_DIR",
                                   QCoreApplication::applicationDirPath() + "/../share/mokou-screenshot/ocr")
                             : runtime;
    deadline.setSingleShot(true);
    idle.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] { fail("本地 OCR 超时，已停止；可缩小选区后重试。"); });
    connect(&idle, &QTimer::timeout, this, &OcrClient::shutdown);
    worker.setStandardErrorFile(QProcess::nullDevice());
    auto environment = localProcessEnvironment();
    environment.insert("OMP_NUM_THREADS", "4");
    worker.setProcessEnvironment(environment);
    connect(&worker, &QProcess::started, this, [this] {
        if (active) {
            worker.write(pending);
            pending.clear();
        }
    });
    connect(&worker, &QProcess::errorOccurred, this, [this] {
        if (active)
            fail("无法运行本地 OCR，请重新安装 OCR 运行环境。");
    });
    connect(&worker, &QProcess::finished, this, [this] {
        if (active)
            fail("本地 OCR 进程已退出，请重试或重新安装 OCR 运行环境。");
    });
    connect(&worker, &QProcess::readyReadStandardOutput, this, [this] {
        incoming += worker.readAllStandardOutput();
        if (!active) {
            incoming.clear();
            return;
        }
        if (incoming.size() > 16 * 1024 * 1024) {
            fail("OCR 结果过大，已取消。");
            return;
        }
        const int end = incoming.indexOf('\n');
        if (end < 0)
            return;
        const auto response = incoming.left(end);
        incoming.clear();
        QJsonParseError parse;
        const auto object = QJsonDocument::fromJson(response, &parse).object();
        if (parse.error != QJsonParseError::NoError || object.contains("error")) {
            fail(qr ? "二维码识别失败，请缩小选区或更新本地 OCR 环境。"
                    : "本地 OCR 未能完成，请缩小选区重试；若持续失败，请重新安装 OCR 运行环境。");
            return;
        }
        if (qr) {
            if (!object.value("codes").isArray()) {
                fail("请更新本地 OCR 环境后再识别二维码。");
                return;
            }
            const auto codes = object.value("codes").toVariant().toStringList();
            deadline.stop();
            active = false;
            emit busyChanged(false);
            idle.start(5 * 60 * 1000);
            emit qrReady(codes);
            return;
        }
        QString error;
        const auto blocks = TextResult::parseBlocks(QString::fromUtf8(response), &error);
        if (!error.isEmpty()) {
            fail("本地 OCR 返回了无效的文字位置。");
            return;
        }
        deadline.stop();
        active = false;
        emit busyChanged(false);
        idle.start(5 * 60 * 1000);
        emit textReady(blocks, clock.elapsed());
    });
}
OcrClient::~OcrClient()
{
    shutdown();
}
void OcrClient::request(const QImage& image, const QString& language)
{
    start(image, language, false);
}
void OcrClient::requestQr(const QImage& image)
{
    start(image, {}, true);
}
void OcrClient::start(const QImage& image, const QString& language, bool readQr)
{
    if (active)
        return;
    qr = readQr;
    if (!QFileInfo::exists(root + "/venv/bin/python") || !QFileInfo::exists(root + "/worker.py")) {
        emit failed(qr
                ? "二维码识别需要本地环境，请运行 scripts/install-ocr.sh。"
                : "本地 OCR 尚未安装，请运行 scripts/install-ocr.sh；也可在设置中主动选择视觉模型 OCR。");
        return;
    }
    if (image.isNull()) {
        emit failed("请先框选一个区域。");
        return;
    }
    if (qint64(image.width()) * image.height() > 48000000) {
        emit failed("选区超过 4800 万像素，请缩小选区。");
        return;
    }
    incoming.clear();
    idle.stop();
    active = true;
    clock.start();
    deadline.start(60000);
    const auto token = ++generation;
    emit busyChanged(true);
    auto work = new QFutureWatcher<QByteArray>(this);
    connect(work, &QFutureWatcherBase::finished, this, [this, work, token] {
        work->deleteLater();
        if (token != generation || !active)
            return;
        pending = work->result();
        if (pending.isEmpty()) {
            fail("无法准备选区图像。");
            return;
        }
        if (worker.state() == QProcess::Running) {
            worker.write(pending);
            pending.clear();
        } else
            worker.start(root + "/venv/bin/python", { "-u", root + "/worker.py" });
    });
    work->setFuture(QtConcurrent::run([image, language, readQr] {
        const auto rgb = image.convertToFormat(QImage::Format_RGB888);
        if (rgb.isNull())
            return QByteArray();
        const QJsonObject header { { "width", rgb.width() }, { "height", rgb.height() },
            { "task", readQr ? "qr" : "ocr" }, { "language", language } };
        auto frame = QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n';
        const qsizetype length = rgb.width() * 3;
        frame.reserve(frame.size() + length * rgb.height());
        for (int y = 0; y < rgb.height(); ++y)
            frame.append(reinterpret_cast<const char*>(rgb.constScanLine(y)), length);
        return frame;
    }));
}
void OcrClient::shutdown()
{
    deadline.stop();
    idle.stop();
    ++generation;
    const bool wasActive = active;
    active = false;
    pending.clear();
    incoming.clear();
    if (worker.state() != QProcess::NotRunning) {
        worker.kill();
        worker.waitForFinished(1000);
    }
    if (wasActive)
        emit busyChanged(false);
}
void OcrClient::cancel()
{
    if (active)
        shutdown();
}
void OcrClient::fail(const QString& message)
{
    shutdown();
    emit failed(message);
}
