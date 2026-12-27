#include "imageoutput.h"
#include "settings.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QImageWriter>
#include <QMimeData>
#include <QSaveFile>

namespace ImageOutput
{
QByteArray encode(const QImage& image, int compression)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, "PNG");
    if (compression >= 0)
        writer.setCompression(compression);
    return writer.write(image) ? png : QByteArray();
}
Result write(const QImage& image, const QString& directory, int compression)
{
    Result result;
    if (image.isNull())
        result.error = "图片为空或超出拼接上限。";
    else if (directory.isEmpty() || !QDir().mkpath(directory))
        result.error = "无法创建截图目录：" + directory;
    else {
        result.image = image;
        result.png = encode(image, compression);
        result.path = uniqueOutputPath(directory, "png");
        QSaveFile file(result.path);
        if (result.png.isEmpty())
            result.error = "PNG 编码失败，请重试。";
        else if (!file.open(QIODevice::WriteOnly) || file.write(result.png) != result.png.size()
            || !file.commit())
            result.error = "保存失败：" + file.errorString();
    }
    return result;
}
void copy(const QImage& image, const QByteArray& png)
{
    auto mime = new QMimeData;
    mime->setImageData(image);
    if (!png.isEmpty())
        mime->setData("image/png", png);
    QApplication::clipboard()->setMimeData(mime);
}
}
