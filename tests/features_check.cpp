#include "history.h"
#include "overlay.h"
#include "panels.h"
#include "pin.h"
#include "readingpanel.h"
#include "scrollimage.h"
#include "scrollwidgets.h"
#include "textresult.h"
#include "windowsnapshot.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QtTest>

class FeaturesCheck : public QObject
{
    Q_OBJECT
private slots:
    void scrollAndReject()
    {
        QImage page(640, 1350, QImage::Format_RGB32);
        page.fill(Qt::white);
        QPainter p(&page);
        for (int y = 0; y < page.height(); y += 23) {
            p.drawText(30, y,
                QString("Mokou %1 · The content of row %2 · 滚动截图 %3").arg(y * y).arg(y).arg(y + 7));
        }
        p.end();
        ScrollImage scroll;
        const auto first = page.copy(0, 0, 640, 600);
        QCOMPARE(scroll.append(first), ScrollImage::Added);
        QCOMPARE(scroll.append(first), ScrollImage::Same);
        for (int offset : { 111, 380, 442, 750 })
            QCOMPARE(scroll.append(page.copy(0, offset, 640, 600)), ScrollImage::Added);
        QCOMPARE(scroll.count(), 5);
        QCOMPARE(scroll.append(first), ScrollImage::Uncertain);
        QCOMPARE(scroll.image(), page.convertToFormat(QImage::Format_ARGB32_Premultiplied));
        QImage repeated(640, 600, QImage::Format_RGB32);
        repeated.fill(Qt::white);
        QVERIFY(scroll.append(repeated) != ScrollImage::Added);
        QCOMPARE(scroll.count(), 5);
    }
    void scrollFixedMargins()
    {
        QImage page(640, 1000, QImage::Format_RGB32);
        QRandomGenerator generator(578);
        for (int y = 0; y < page.height(); ++y)
            for (int x = 0; x < page.width(); ++x)
                page.setPixel(x, y, generator.generate() | 0xff000000);
        ScrollImage scroll;
        for (int off : { 0, 200, 400 }) {
            auto frame = page.copy(0, off, 640, 600);
            QPainter p(&frame);
            p.fillRect(0, 0, 640, 82, Qt::red);
            p.fillRect(0, 550, 640, 50, Qt::green);
            p.end();
            QCOMPARE(scroll.append(frame), ScrollImage::Added);
        }
        QCOMPARE(scroll.image().copy(0, 82, 640, 868),
            page.copy(0, 82, 640, 868).convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
    void paragraphs()
    {
        QCOMPARE(TextResult::paragraphs("自动清理\n段落换行。\n下一段\n\n• 项目一\n• 项目二"),
            QString("自动清理段落换行。\n下一段\n\n• 项目一\n• 项目二"));
        QCOMPARE(
            TextResult::paragraphs("The first\npara-\ngraph.\nNext"), QString("The first paragraph.\nNext"));
        QCOMPARE(TextResult::paragraphs("这是   \r\n正文。\r\n1. 第一项\r\n2. 第二项"),
            QString("这是正文。\n1. 第一项\n2. 第二项"));
        QCOMPARE(TextResult::paragraphs("one\ntwo", { { 0, 0, .4, .04 }, { 0, .3, .4, .04 } }),
            QString("one\ntwo"));
        QCOMPARE(TextResult::paragraphs("one\ntwo", { { 0, 0, .4, .04 }, { 0, .05, .4, .04 } }),
            QString("one two"));
    }
    void editAndUndo()
    {
        Document doc;
        QImage source(640, 480, QImage::Format_RGB32);
        source.fill(Qt::white);
        doc.reset(source, source.size());
        doc.setSelection(source.rect());
        Mark mask;
        mask.kind = Mark::Redact;
        mask.start = { 80, 60 };
        mask.end = { 160, 140 };
        doc.addMark(mask);
        const auto before = doc.rendered();
        QVERIFY(doc.hasMasks());
        QVERIFY(doc.selectAt({ 120, 90 }));
        doc.updateMark(mask.moved({ 180, 0 }, doc.selection));
        const auto moved = doc.rendered();
        QCOMPARE(moved.pixelColor(120, 90), QColor(Qt::white));
        QCOMPARE(moved.pixelColor(300, 90), QColor(Qt::black));
        doc.removeMark();
        QVERIFY(!doc.hasMasks());
        doc.undo();
        QCOMPARE(doc.rendered(), moved);
        doc.undo();
        QCOMPARE(doc.rendered(), before);
        doc.redo();
        QCOMPARE(doc.rendered(), moved);
        doc.addMark(mask);
        QVERIFY(!doc.canRedo());
        const auto appended = doc.rendered();
        doc.undo();
        doc.redo();
        QCOMPARE(doc.rendered(), appended);
    }
    void smartSelectAndEdit()
    {
        Document doc;
        QImage canvas(1024, 720, QImage::Format_RGB32);
        canvas.fill(Qt::white);
        doc.reset(canvas, canvas.size());
        doc.windowFrames = { { 60, 80, 720, 400 }, { 0, 0, 990, 660 } };
        auto overlay = new Overlay(&doc, QGuiApplication::primaryScreen(), true);
        const auto guard = qScopeGuard([overlay] { delete overlay; });
        overlay->setAttribute(Qt::WA_DeleteOnClose, false);
        overlay->resize(canvas.size());
        overlay->show();
        QVERIFY(QTest::qWaitForWindowActive(overlay));
        QTest::mouseClick(overlay, Qt::LeftButton, {}, QPoint(300, 240));
        QCOMPARE(doc.selection, QRectF(60, 80, 720, 400));
        Mark text;
        text.kind = Mark::Text;
        text.font.setPixelSize(30);
        text.text = "Before";
        text.start = { 170, 220 };
        text.clip = doc.selection;
        doc.addMark(text);
        QTest::mousePress(overlay, Qt::LeftButton, {}, QPoint(180, 210));
        QTest::mouseRelease(overlay, Qt::LeftButton, {}, QPoint(230, 210));
        QVERIFY(doc.currentMark());
        QCOMPARE(doc.currentMark()->start, QPointF(220, 220));
        QTest::keyClick(overlay, Qt::Key_F2);
        auto input = overlay->findChild<QLineEdit*>("editMarkText");
        QVERIFY(input);
        input->setText("After");
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(doc.currentMark()->text, QString("After"));
        QTest::keyClick(overlay, Qt::Key_Delete);
        QCOMPARE(doc.markCount(), 0);
        doc.undo();
        QCOMPARE(doc.markCount(), 1);
        doc.undo();
        QCOMPARE(doc.currentMark()->text, QString("Before"));
        QSignalSpy pins(overlay, &Overlay::pinRequested);
        QTest::keyClick(overlay, Qt::Key_P);
        QCOMPARE(pins.count(), 1);
        QSignalSpy copy(overlay, &Overlay::copyRequested);
        QTest::keyClick(overlay, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(copy.count(), 1);
        overlay->close();
    }
    void drawingThenSavingEdits()
    {
        Document doc;
        QImage canvas(900, 700, QImage::Format_RGB32);
        canvas.fill(Qt::white);
        doc.reset(canvas, canvas.size());
        doc.setSelection(QRect(50, 50, 600, 380));
        Overlay editor(&doc, QGuiApplication::primaryScreen(), true);
        editor.setAttribute(Qt::WA_DeleteOnClose, false);
        editor.resize(canvas.size());
        editor.show();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        QTest::keyClick(&editor, Qt::Key_T);
        QTest::mouseClick(&editor, Qt::LeftButton, {}, QPoint(170, 120));
        auto input = editor.findChild<QLineEdit*>("annotationInput");
        QVERIFY(input);
        QTest::keyClicks(input, "First");
        QTest::keyClick(input, Qt::Key_Return);
        QTest::keyClick(&editor, Qt::Key_S);
        QTest::mouseDClick(&editor, Qt::LeftButton, {}, QPoint(180, 135));
        auto edit = editor.findChild<QLineEdit*>("editMarkText");
        QVERIFY(edit && edit->isVisible());
        QTest::keyClicks(edit, "Second");
        QSignalSpy saved(&editor, &Overlay::accepted);
        QTest::mouseClick(editor.findChild<QPushButton*>("save"), Qt::LeftButton);
        QCOMPARE(saved.size(), 1);
        QVERIFY(doc.currentMark());
        QCOMPARE(doc.currentMark()->text, QString("Second"));
        doc.undo();
        QCOMPARE(doc.currentMark()->text, QString("First"));
    }
    void accidentalMaskClick()
    {
        Document doc;
        QImage canvas(800, 600, QImage::Format_RGB32);
        canvas.fill(Qt::white);
        doc.reset(canvas, canvas.size());
        doc.setSelection(QRect(30, 40, 650, 320));
        doc.setTool(Document::Redact);
        Overlay editor(&doc, QGuiApplication::primaryScreen(), true);
        editor.setAttribute(Qt::WA_DeleteOnClose, false);
        editor.show();
        QTest::mouseClick(&editor, Qt::LeftButton, {}, QPoint(240, 200));
        QVERIFY(!doc.hasMasks());
        QVERIFY(!doc.canUndo());
    }
    void qrClipboard()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Uses clipboard");
        Document doc;
        QImage canvas(960, 780, QImage::Format_RGB32);
        canvas.fill(Qt::white);
        doc.reset(canvas, canvas.size());
        doc.setSelection(QRect(20, 40, 620, 300));
        Overlay editor(&doc, QGuiApplication::primaryScreen(), true);
        editor.setAttribute(Qt::WA_DeleteOnClose, false);
        editor.resize(canvas.size());
        editor.show();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        doc.setDescription("https://example.invalid/test", true);
        auto panel = editor.findChild<ReadingPanel*>();
        QVERIFY(panel && panel->isVisible());
        QSignalSpy image(&editor, &Overlay::copyRequested);
        QTest::keyClick(&editor, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(image.size(), 0);
        QCOMPARE(QApplication::clipboard()->text(), doc.description());
        auto text = panel->findChild<QPlainTextEdit*>();
        auto cursor = text->textCursor();
        cursor.setPosition(8);
        cursor.setPosition(15, QTextCursor::KeepAnchor);
        text->setTextCursor(cursor);
        QTest::mouseClick(panel->findChild<QPushButton*>(), Qt::LeftButton);
        QCOMPARE(QApplication::clipboard()->text(), QString("example"));
    }
    void longPin()
    {
        auto screen = QGuiApplication::primaryScreen();
        const int height = screen->size().height();
        QImage image(180, 4 * height, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QPainter painter(&image);
        painter.fillRect(0, image.height() - 200, 180, 200, Qt::red);
        painter.end();
        Pin pin(image, screen, screen->geometry().center(), 100);
        pin.setAttribute(Qt::WA_DeleteOnClose, false);
        pin.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pin));
        pin.setZoom(1);
        QVERIFY(pin.height() <= screen->size().height());
        for (int i = 0; i < 6; ++i) {
            QTest::mousePress(&pin, Qt::LeftButton, {}, QPoint(80, height - 50));
            QTest::mouseMove(&pin, QPoint(80, 50));
            QTest::mouseRelease(&pin, Qt::LeftButton, {}, QPoint(80, 50));
        }
        const auto result = pin.grab().toImage();
        QCOMPARE(result.pixelColor(70, result.height() - 15), QColor(Qt::red));
    }
    void addressAndPreferences()
    {
        Settings s;
        s.api.baseUrl = "https://old.invalid/v1";
        s.api.key = "temporary";
        SettingsDialog dialog(s);
        dialog.findChild<QLineEdit*>("baseUrl")->setText("https://new.invalid/v1");
        QVERIFY(dialog.findChild<QLineEdit*>("apiKey")->text().isEmpty());
        dialog.findChild<QCheckBox*>("windowSnap")->setChecked(false);
        dialog.findChild<QSpinBox*>("historyLimit")->setValue(9);
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        Settings loaded;
        QVERIFY(!loaded.windowSnap);
        QVERIFY(!loaded.useEnvironmentKey);
        QCOMPARE(loaded.historyLimit, 9);
        QVERIFY(loaded.api.key.isEmpty());
    }
    void historyLazyLoading()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        History::retain(0);
        QImage sample(240, 180, QImage::Format_RGB32);
        sample.fill(Qt::red);
        for (int i = 0; i < 24; ++i) {
            const auto file = uniqueOutputPath(dir.path(), "png");
            QVERIFY(sample.save(file));
            History::record(file, 24);
        }
        HistoryDialog dialog(dir.path(), 24);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowActive(&dialog));
        auto list = dialog.findChild<QListWidget*>();
        QTRY_VERIFY(!list->item(0)->icon().isNull());
        QVERIFY(list->item(0)->text().contains("240 × 180"));
        QVERIFY(list->item(23)->icon().isNull());
        list->setCurrentRow(23);
        list->scrollToBottom();
        QTRY_VERIFY(!list->item(23)->icon().isNull());
        QTest::keyClick(list, Qt::Key_Delete);
        QCOMPARE(list->count(), 23);
        auto clear = dialog.findChild<QPushButton*>("clearHistory");
        QVERIFY(clear);
        QTest::mouseClick(clear, Qt::LeftButton);
        QCOMPARE(list->count(), 23);
        QTest::mouseClick(clear, Qt::LeftButton);
        QCOMPARE(list->count(), 0);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 24);
    }
    void previewZoomAndResize()
    {
        QImage image(1200, 4500, QImage::Format_RGB32);
        image.fill(Qt::green);
        ScrollPreview preview(image, 6, {});
        preview.show();
        QVERIFY(QTest::qWaitForWindowExposed(&preview));
        auto scroll = preview.findChild<QScrollArea*>();
        auto zoom = preview.findChild<QPushButton*>("previewZoom");
        QVERIFY(scroll && zoom);
        QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        const int before = scroll->widget()->width();
        auto bar = scroll->verticalScrollBar();
        QVERIFY(bar->maximum() > 0);
        bar->setValue(bar->maximum() / 2);
        QTest::mouseClick(zoom, Qt::LeftButton);
        QTRY_COMPARE(scroll->widget()->size(), image.size());
        QVERIFY(qAbs(bar->value() - bar->maximum() / 2) < 24);
        QTest::mouseClick(zoom, Qt::LeftButton);
        preview.resize(1000, 680);
        QTRY_VERIFY(scroll->widget()->width() > before);
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
    }
    void narrowSelection()
    {
        Document doc;
        QImage image(800, 600, QImage::Format_RGB32);
        image.fill(Qt::white);
        doc.reset(image, image.size());
        doc.setSelection({ 100, 100, 12, 12 });
        Overlay editor(&doc, QGuiApplication::primaryScreen(), true);
        editor.setAttribute(Qt::WA_DeleteOnClose, false);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QTest::mousePress(&editor, Qt::LeftButton, {}, QPoint(106, 106));
        QTest::mouseRelease(&editor, Qt::LeftButton, {}, QPoint(116, 126));
        QCOMPARE(doc.selection, QRectF(110, 120, 12, 12));
        QTest::mousePress(&editor, Qt::LeftButton, {}, QPoint(121, 126));
        QTest::mouseRelease(&editor, Qt::LeftButton, {}, QPoint(130, 126));
        QCOMPARE(doc.selection, QRectF(110, 120, 20, 12));
        QTest::keyClick(&editor, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(doc.selection, QRectF(image.rect()));
        const auto copy = doc.crop();
        QCOMPARE(copy.constBits(), doc.rendered().constBits());
        doc.reset({}, {});
        QCOMPARE(copy.pixelColor(400, 300), QColor(Qt::white));
    }
    void history()
    {
        QTemporaryDir dir;
        QImage image(160, 90, QImage::Format_RGB32);
        image.fill(Qt::red);
        const auto a = uniqueOutputPath(dir.path(), "png"), b = uniqueOutputPath(dir.path(), "png");
        QVERIFY(image.save(a));
        QVERIFY(image.save(dir.filePath("mokou_personal_photos_abc_secret.png")));
        QSettings().remove("history/paths");
        QCOMPARE(History::entries(dir.path(), 2), QStringList({ a }));
        History::record(a, 2);
        QVERIFY(image.save(b));
        History::record(b, 2);
        QCOMPARE(History::entries(dir.path(), 2), QStringList({ b, a }));
        History::remove(a);
        QVERIFY(QFile::exists(a));
        QCOMPARE(History::entries(dir.path(), 2), QStringList({ b }));
        HistoryDialog dialog(dir.path(), 2);
        dialog.show();
        auto list = dialog.findChild<QListWidget*>();
        QTRY_VERIFY(!list->item(0)->icon().isNull());
        if (const auto preview = qEnvironmentVariable("MOKOU_HISTORY_PREVIEW"); !preview.isEmpty())
            QVERIFY(dialog.grab().save(preview));
        QSignalSpy pin(&dialog, &HistoryDialog::pinRequested);
        QTest::keyClick(list, Qt::Key_P);
        QTRY_COMPARE(pin.size(), 1);
        QCOMPARE(pin.first()[0].value<QImage>().size(), image.size());
        History::retain(0);
        QVERIFY(History::entries(dir.path(), 2).isEmpty());
        QVERIFY(QFile::exists(b));
    }
    void pin()
    {
        QImage image(200, 150, QImage::Format_RGB32);
        image.fill(Qt::blue);
        auto screen = QGuiApplication::primaryScreen();
        QPointer<Pin> pin = new Pin(image, screen, screen->geometry().center(), 90);
        pin->show();
        QVERIFY(QTest::qWaitForWindowExposed(pin));
        pin->setZoom(1.5);
        QTRY_COMPARE(pin->size(), QSize(300, 225));
        QTest::mouseDClick(pin, Qt::LeftButton);
        QTRY_VERIFY(!pin);
    }
    void nativeWindowFrames()
    {
        if (QGuiApplication::platformName() != "wayland")
            QSKIP("Requires Plasma Wayland");
        QWidget target;
        target.resize(420, 320);
        target.show();
        QVERIFY(QTest::qWaitForWindowExposed(&target));
        const auto desktop = target.screen()->virtualGeometry();
        WindowSnapshot snapshot;
        for (int i = 0; i < 3; ++i) {
            snapshot.clear();
            QVERIFY(snapshot.frontToBack(desktop).isEmpty());
            snapshot.start();
            QTRY_VERIFY_WITH_TIMEOUT(!snapshot.frontToBack(desktop).isEmpty(), 1200);
            const auto found = snapshot.frontToBack(desktop);
            QVERIFY(std::any_of(found.begin(), found.end(), [](QRect r) {
                return r.width() >= 418 && r.width() <= 480 && r.height() >= 318 && r.height() <= 410;
            }));
        }
    }
};
int main(int argc, char** argv)
{
    QTemporaryDir dir;
    if (!dir.isValid())
        return 1;
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    qunsetenv("MOKOU_API_KEY");
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setOrganizationName("MokouTest");
    app.setApplicationName("Features");
    FeaturesCheck test;
    return QTest::qExec(&test, argc, argv);
}
#include "features_check.moc"
