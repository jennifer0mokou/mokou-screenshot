#include "scrollimage.h"
#include "document.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
// Match the moving body only. Skip scroll bars, sticky headers and footers.
// Require textured rows and a unique shift, even for a nearly white document.
struct Row {
    std::array<int, 48> gray;
    int contrast = 0;
};
QList<Row> sampleRows(const QImage& image)
{
    QList<Row> rows(image.height());
    for (int y = 0; y < image.height(); ++y) {
        const auto* pixels = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int i = 0; i < 48; ++i) {
            const int x = image.width() * (i + 2) / 52;
            rows[y].gray[i] = (qGray(pixels[x]) + qGray(pixels[x + 1])) / 2;
            if (y)
                rows[y - 1].contrast += std::abs(rows[y - 1].gray[i] - rows[y].gray[i]);
        }
    }
    return rows;
}
int offset(const QImage& last, const QImage& next)
{
    const auto a = sampleRows(last), b = sampleRows(next);
    const int h = a.size(), margin = h / 9, maxShift = h * 2 / 3;
    QList<double> scores;
    scores.reserve(maxShift + 1);
    int best = -1;
    for (int dy = 0; dy <= maxShift; ++dy) {
        int detail = 0;
        double good = 0;
        const int step = qMax(1, (h - 2 * margin - dy) / 140);
        for (int y = margin; y < h - margin - dy - 1; y += step) {
            const auto& l = a.at(y + dy);
            const auto& r = b.at(y);
            const int contrast = l.contrast + r.contrast;
            if (contrast < 32)
                continue;
            int delta = 0;
            for (int x = 0; x < 48; ++x)
                delta += qMin(48, std::abs(l.gray[x] - r.gray[x]));
            ++detail;
            // Penalize even small disagreements. Recurrent lines often differ in a few digits only.
            good += 1.0 - qMin(1., double(delta) / qMax(48, contrast / 8));
        }
        scores.append(detail < 5 ? 0. : double(good) / detail);
        if (!dy && scores[0] > .995)
            return 0;
        if (best < 0 || scores[dy] > scores[best])
            best = dy;
    }
    if (best <= 0 || scores[best] < .82)
        return -1;
    for (int i = 0; i < scores.size(); ++i)
        if (i != best && scores[i] > scores[best] - .025)
            return -1;
    return best;
}
}
ScrollImage::Result ScrollImage::append(const QImage& input)
{
    if (input.width() > 32768 || input.height() > 32768 || qint64(input.width()) * input.height() > 100000000)
        return Full;
    if (input.width() < 48 || input.height() < 64 || (!last.isNull() && input.size() != last.size()))
        return Uncertain;
    const auto frame = input.convertToFormat(QImage::Format_RGB32);
    if (frame.isNull())
        return Full;
    if (last.isNull()) {
        last = frame;
        return Added;
    }
    if (frame == last)
        return Same;
    const int dy = offset(last, frame);
    if (dy < 0)
        return Uncertain;
    if (!dy)
        return Same;
    const int height = displacement + dy + frame.height();
    if (height > 32768 || qint64(height) * frame.width() > 100000000 || parts.size() >= 500)
        return Full;
    // Split halfway through the overlap, away from sticky bars. Varying
    // scroll distances mean each retained frame can have a different start.
    const int cut = (frame.height() - dy) / 2;
    auto strip = last.copy(0, firstMissingRow, frame.width(), cut + dy - firstMissingRow);
    if (strip.isNull())
        return Full;
    parts.append(strip);
    firstMissingRow = cut;
    displacement += dy;
    last = frame;
    return Added;
}
QImage ScrollImage::image() const
{
    if (parts.isEmpty())
        return last;
    auto all = parts;
    all.append(last.copy(0, firstMissingRow, last.width(), last.height() - firstMissingRow));
    return Document::stitch(all, false);
}
