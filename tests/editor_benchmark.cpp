#include "document.h"
#include "overlay.h"
#include "scrollimage.h"
#include <QApplication>
#include <QScreen>
#include <QtTest>
#include <algorithm>
#include <cstdio>
#include <random>
template <class F> void bench(const char* label, int n, F action)
{
    QList<double> times;
    for (int i = 0; i < n; ++i) {
        QElapsedTimer timer;
        timer.start();
        action(i);
        QApplication::processEvents();
        times.append(timer.nsecsElapsed() / 1e6);
    }
    std::sort(times.begin(), times.end());
    std::printf("%s %.4f ms\n", label, times[n / 2]);
    fflush(stdout);
}
int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QImage img(3840, 2160, QImage::Format_ARGB32_Premultiplied);
    std::mt19937 gen(42);
    auto pixels = reinterpret_cast<QRgb*>(img.bits());
    for (int i = 0; i < 3840 * 2160; ++i)
        pixels[i] = gen() | 0xff000000;
    Document doc;
    doc.reset(img, img.size());
    doc.setSelection(img.rect());
    bench("crop", 31, [&](int i) {
        auto image = doc.crop();
        if (image.isNull())
            qFatal("Empty crop");
    });
    Overlay editor(&doc, app.primaryScreen(), true);
    editor.setAttribute(Qt::WA_DeleteOnClose, false);
    editor.resize(img.size());
    editor.show();
    QTest::qWait(40);
    auto movePointer = [&](int x, int y) {
        QMouseEvent event(QEvent::MouseMove, QPointF(x, y), QPointF(x, y), Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent(&editor, &event);
    };
    doc.setSelection({ 100, 100, 2700, 1400 });
    QTest::mousePress(&editor, Qt::LeftButton, {}, QPoint(500, 500));
    bench("selection", 61, [&](int i) { movePointer(500 + i * 4, 500 + i * 2); });
    QTest::mouseRelease(&editor, Qt::LeftButton, {}, QPoint(740, 620));
    doc.setTool(Document::Pen);
    QTest::mousePress(&editor, Qt::LeftButton, {}, QPoint(500, 500));
    bench("pen", 61, [&](int i) { movePointer(500 + i * 4, 500 + i * 2); });
    QTest::mouseRelease(&editor, Qt::LeftButton, {}, QPoint(740, 620));
    doc.setTool(Document::Picker);
    bench("picker", 61, [&](int i) { movePointer(500 + i * 4, 500 + i * 2); });
    editor.hide();
    QImage page = img.convertToFormat(QImage::Format_RGB32);
    auto a = page.copy(0, 0, 1920, 1440), b = page.copy(0, 600, 1920, 1440);
    bench("match", 21, [&](int i) {
        ScrollImage s;
        s.append(a);
        if (s.append(b) != ScrollImage::Added)
            qFatal("Scroll overlap not found");
    });
}
