#include "settings.h"
#include <QDateTime>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
QString Settings::defaultImageDirectory()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).filePath("屏幕截图");
}
QString Settings::defaultVideoDirectory()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).filePath("屏幕录制");
}
QString Settings::imageDirectory() const
{
    return customImageDirectory.isEmpty() ? defaultImageDirectory() : customImageDirectory;
}
QString Settings::videoDirectory() const
{
    return customVideoDirectory.isEmpty() ? defaultVideoDirectory() : customVideoDirectory;
}
Settings::Settings()
{
    QSettings s;
    customImageDirectory = s.value("storage/images").toString();
    customVideoDirectory = s.value("storage/videos").toString();
    // Older versions also persisted resolved defaults on unrelated preference changes.
    if (!s.value("storage/explicitDirectories", false).toBool()) {
        const auto home = QDir::home();
        if (customImageDirectory == defaultImageDirectory()
            || customImageDirectory == home.filePath("图片/屏幕截图")
            || customImageDirectory == home.filePath("Pictures/屏幕截图"))
            customImageDirectory.clear();
        if (customVideoDirectory == defaultVideoDirectory()
            || customVideoDirectory == home.filePath("视频/屏幕录制")
            || customVideoDirectory == home.filePath("Videos/屏幕录制"))
            customVideoDirectory.clear();
    }
    api.baseUrl = s.value("api/baseUrl").toString();
    api.model = s.value("api/model").toString();
    api.systemPrompt = s.value("api/systemPrompt", api.systemPrompt).toString();
    api.ocrPrompt = s.value("api/ocrPrompt", api.ocrPrompt).toString();
    api.translationPrompt = s.value("api/translationPrompt", api.translationPrompt).toString();
    api.describePrompt = s.value("api/describePrompt", api.describePrompt).toString();
    const auto savedFont = s.value("editor/textFont").toString();
    if (!savedFont.isEmpty())
        textFont.fromString(savedFont);
    textFont.setPixelSize(qBound(8, s.value("editor/textSize", 24).toInt(), 160));
    const QColor savedColor(s.value("editor/textColor", textColor.name()).toString());
    if (savedColor.isValid())
        textColor = savedColor;
    pickerZoom = qBound(4, s.value("editor/pickerZoom", 12).toInt(), 24);
    textBackgroundOpacity = qBound(80, s.value("editor/textBackgroundOpacity", 220).toInt(), 255);
    readingOpacity = qBound(80, s.value("editor/readingOpacity", 255).toInt(), 255);
    windowSnap = s.value("editor/windowSnap", true).toBool();
    showHints = s.value("editor/showHints", true).toBool();
    notifySave = s.value("storage/notify", true).toBool();
    mergeParagraphs = s.value("ocr/merge", true).toBool();
    shadeOpacity = qBound(0, s.value("editor/shade", 145).toInt(), 220);
    pinOpacity = qBound(20, s.value("editor/pinOpacity", 100).toInt(), 100);
    historyLimit = qBound(0, s.value("storage/historyLimit", 20).toInt(), 100);
    scrollInterval = qBound(250, s.value("editor/scrollInterval", 550).toInt(), 2000);
    pngCompression = s.value("storage/compression", 20).toInt() == -1 ? -1 : 20;
    rapidLanguage = s.value("ocr/language", rapidLanguage).toString();
    if (!QStringList { "multi", "french", "korean", "russian" }.contains(rapidLanguage))
        rapidLanguage = "multi";
    api.translationModel = s.value("api/translationModel").toString();
    localOcr = s.value("ocr/local", true).toBool();
    useEnvironmentKey = s.value("api/useEnvironmentKey", true).toBool();
    if (useEnvironmentKey)
        api.key = qEnvironmentVariable("MOKOU_API_KEY");
    targetLanguage = s.value("api/targetLanguage", targetLanguage).toString();
    videoFormat = s.value("recording/format", videoFormat).toString();
    frameRate = qBound(5, s.value("recording/fps", frameRate).toInt(), 60);
}
bool Settings::save(QString* error) const
{
    QSettings s;
    s.setValue("editor/readingOpacity", readingOpacity);
    s.setValue("editor/windowSnap", windowSnap);
    s.setValue("editor/showHints", showHints);
    s.setValue("storage/notify", notifySave);
    s.setValue("ocr/merge", mergeParagraphs);
    s.setValue("editor/shade", shadeOpacity);
    s.setValue("editor/pinOpacity", pinOpacity);
    s.setValue("storage/historyLimit", historyLimit);
    s.setValue("editor/scrollInterval", scrollInterval);
    s.setValue("storage/compression", pngCompression);
    s.setValue("storage/explicitDirectories", true);
    const auto saveDirectory = [&s](const QString& key, const QString& path) {
        if (path.isEmpty())
            s.remove(key);
        else
            s.setValue(key, path);
    };
    saveDirectory("storage/images", customImageDirectory);
    saveDirectory("storage/videos", customVideoDirectory);
    s.setValue("api/baseUrl", api.baseUrl);
    s.setValue("api/useEnvironmentKey", useEnvironmentKey);
    s.setValue("api/model", api.model);
    s.setValue("api/systemPrompt", api.systemPrompt);
    s.setValue("api/ocrPrompt", api.ocrPrompt);
    s.setValue("api/translationPrompt", api.translationPrompt);
    s.setValue("api/describePrompt", api.describePrompt);
    s.setValue("editor/textFont", textFont.toString());
    s.setValue("editor/textSize", textFont.pixelSize());
    s.setValue("editor/textColor", textColor.name());
    s.setValue("editor/pickerZoom", pickerZoom);
    s.setValue("editor/textBackgroundOpacity", textBackgroundOpacity);
    s.setValue("ocr/language", rapidLanguage);
    s.setValue("api/translationModel", api.translationModel);
    s.setValue("ocr/local", localOcr);
    s.setValue("api/targetLanguage", targetLanguage);
    s.setValue("recording/format", videoFormat);
    s.setValue("recording/fps", frameRate);
    s.sync();
    if (s.status() != QSettings::NoError) {
        *error = "无法保存设置，请检查配置目录是否可写。";
        return false;
    }
    error->clear();
    return true;
}
QString uniqueOutputPath(const QString& directory, const QString& extension)
{
    return QDir(directory).filePath("mokou_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")
        + "_" + QUuid::createUuid().toString(QUuid::Id128).left(6) + "." + extension);
}
