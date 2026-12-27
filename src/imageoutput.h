#pragma once
#include <QImage>
#include <QString>
namespace ImageOutput
{
struct Result {
    QImage image;
    QByteArray png;
    QString path, error;
};
QByteArray encode(const QImage& image, int compression = 20);
Result write(const QImage& image, const QString& directory, int compression = 20);
void copy(const QImage& image, const QByteArray& png = {});
}
