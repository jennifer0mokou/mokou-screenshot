#pragma once
#include <QPainter>
inline QImage qrSample()
{
    // Synthetic 25x25 QR fixture. Each bit is one dark module, low bit first.
    constexpr uint rows[] = { 0x0, 0x0, 0x7f7dfc, 0x416d04, 0x5d3974, 0x5d6974, 0x5d6574, 0x411504, 0x7f55fc,
        0x1c00, 0x679d9c, 0x5e5638, 0x44c3cc, 0x2a26f8, 0xef730, 0x57c400, 0x4551fc, 0x4ae504, 0x8e974,
        0x1dc974, 0x67dd74, 0xae504, 0x4485fc, 0x0, 0x0 };
    QImage sample(301, 301, QImage::Format_RGB32);
    sample.fill(Qt::white);
    {
        QPainter painter(&sample);
        for (int y = 0; y < 25; ++y)
            for (int x = 0; x < 25; ++x)
                if (rows[y] & (1u << x))
                    painter.fillRect(25 + x * 10, 25 + y * 10, 10, 10, Qt::black);
    }
    return sample;
}
