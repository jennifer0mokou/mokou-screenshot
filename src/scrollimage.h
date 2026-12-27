#pragma once
#include <QImage>
#include <QList>
class ScrollImage
{
public:
    enum Result { Added, Same, Uncertain, Full };
    Result append(const QImage& frame);
    int count() const
    {
        return last.isNull() ? 0 : parts.size() + 1;
    }
    QImage image() const;

private:
    QImage last;
    QList<QImage> parts;
    int displacement = 0;
    int firstMissingRow = 0;
};
