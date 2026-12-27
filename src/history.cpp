#include "history.h"
#include "appearance.h"
#include "imageoutput.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFutureWatcher>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace
{
const QString key = "history/paths";
QStringList existing(QStringList paths, int limit)
{
    paths.removeDuplicates();
    paths.removeIf([](const QString& path) {
        const QFileInfo f(path);
        return !f.isFile() || f.isSymLink() || !f.fileName().startsWith("mokou_") || f.suffix() != "png";
    });
    return paths.mid(0, limit);
}
struct DecodedImage {
    QImage image;
    QSize originalSize;
};
DecodedImage readImage(const QString& path, bool thumbnail)
{
    QImageReader reader(path, "png");
    const auto size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > 100000000)
        return {};
    if (thumbnail && (size.width() > 172 || size.height() > 108))
        reader.setScaledSize(size.scaled(172, 108, Qt::KeepAspectRatio).expandedTo({ 1, 1 }));
    return { reader.read(), size };
}
}
QStringList History::entries(const QString& directory, int limit)
{
    QSettings settings;
    auto paths = settings.value(key).toStringList();
    // Import only files with the app's generated names, once. Never reimport after clear.
    if (limit && !settings.contains(key) && !directory.isEmpty()) {
        static const QRegularExpression generated(R"(^mokou_[0-9]{8}_[0-9]{6}_[0-9]{3}_[a-f0-9]{6}\.png$)");
        const QDir dir(directory);
        for (const auto& name : dir.entryList(
                 { "mokou_????????_??????_???_??????.png" }, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
            if (!generated.match(name).hasMatch())
                continue;
            paths.append(dir.filePath(name));
            if (paths.size() >= limit)
                break;
        }
    }
    paths = existing(paths, limit);
    settings.setValue(key, paths);
    return paths;
}
void History::record(const QString& path, int limit)
{
    QSettings settings;
    if (!limit) {
        retain(0);
        return;
    }
    auto paths = settings.contains(key) ? settings.value(key).toStringList()
                                        : entries(QFileInfo(path).absolutePath(), limit);
    paths.removeAll(path);
    paths.prepend(path);
    settings.setValue(key, paths.mid(0, limit));
}
void History::retain(int limit)
{
    QSettings settings;
    if (!limit || settings.contains(key))
        settings.setValue(key, settings.value(key).toStringList().mid(0, limit));
}
void History::remove(const QString& path)
{
    QSettings settings;
    auto paths = settings.value(key).toStringList();
    paths.removeAll(path);
    settings.setValue(key, paths);
}
HistoryDialog::HistoryDialog(const QString& directory, int limit)
{
    setWindowTitle("Mokou · 截图历史");
    resize(620, 480);
    styleDialog(this);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(12);
    auto heading = new QLabel("最近截图");
    heading->setStyleSheet("font-size:20px;font-weight:600;");
    layout->addWidget(heading);
    info = new QLabel;
    info->setWordWrap(true);
    layout->addWidget(info);
    list = new QListWidget;
    list->setIconSize({ 86, 54 });
    list->setSpacing(4);
    list->setUniformItemSizes(true);
    list->setAlternatingRowColors(true);
    layout->addWidget(list);
    const auto paths = History::entries(directory, limit);
    for (const auto& path : paths) {
        const QFileInfo f(path);
        auto row = new QListWidgetItem(f.lastModified().toString("yyyy-MM-dd    HH:mm:ss") + "      "
                + QLocale().formattedDataSize(f.size()),
            list);
        row->setData(Qt::UserRole, path);
        row->setSizeHint({ 0, 64 });
        row->setToolTip(path);
    }
    auto actions = new QHBoxLayout;
    layout->addLayout(actions);
    auto button = [actions](const QString& text) {
        auto b = new QPushButton(text);
        actions->addWidget(b);
        return b;
    };
    auto clear = button("清空记录");
    clear->setObjectName("clearHistory");
    auto confirm = new QTimer(clear);
    confirm->setSingleShot(true);
    connect(confirm, &QTimer::timeout, clear, [clear] { clear->setText("清空记录"); });
    connect(clear, &QPushButton::clicked, this, [this, clear, confirm] {
        if (!confirm->isActive()) {
            clear->setText("确认清空？");
            confirm->start(3500);
            return;
        }
        confirm->stop();
        clear->setText("清空记录");
        History::retain(0);
        list->clear();
        refresh();
    });
    auto remove = button("移除");
    remove->setToolTip("Delete · 仅从历史移除，保留文件");
    connect(new QShortcut(QKeySequence(Qt::Key_Delete), list), &QShortcut::activated, remove,
        &QPushButton::click);
    connect(remove, &QPushButton::clicked, this, [this] {
        if (!list->currentItem())
            return;
        History::remove(list->currentItem()->data(Qt::UserRole).toString());
        delete list->takeItem(list->currentRow());
        refresh();
        loadVisibleThumbnail();
    });
    actions->addStretch();
    connect(button("打开目录"), &QPushButton::clicked, this, [directory, this] {
        auto item = list->currentItem();
        QDesktopServices::openUrl(QUrl::fromLocalFile(
            item ? QFileInfo(item->data(Qt::UserRole).toString()).absolutePath() : directory));
    });
    auto pin = button("钉在桌面");
    connect(pin, &QPushButton::clicked, this, [this] { load(true); });
    auto copy = button("复制图片");
    copy->setObjectName("apply");
    connect(copy, &QPushButton::clicked, this, [this] { load(false); });
    copy->setDefault(true);
    connect(list, &QListWidget::itemDoubleClicked, this, [this] { load(false); });
    connect(new QShortcut(QKeySequence::Copy, this), &QShortcut::activated, this, [this] { load(false); });
    connect(
        new QShortcut(QKeySequence(Qt::Key_P), this), &QShortcut::activated, this, [this] { load(true); });
    const auto updateButtons = [this, clear, remove, pin, copy] {
        clear->setEnabled(list->count() > 0);
        for (auto action : { remove, pin, copy })
            action->setEnabled(list->currentItem() != nullptr);
    };
    connect(list, &QListWidget::currentRowChanged, this, updateButtons);
    connect(list->model(), &QAbstractItemModel::modelReset, this, updateButtons);
    connect(list->model(), &QAbstractItemModel::rowsRemoved, this, updateButtons);
    updateButtons();
    list->setCurrentRow(0);
    list->setFocus();
    refresh();
    if (!limit)
        info->setText("历史记录已关闭 · 可在常规设置中调整保留数量");
    connect(list->verticalScrollBar(), &QScrollBar::valueChanged, this, &HistoryDialog::loadVisibleThumbnail);
}
void HistoryDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    QTimer::singleShot(0, this, &HistoryDialog::loadVisibleThumbnail);
}
void HistoryDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    QTimer::singleShot(0, this, &HistoryDialog::loadVisibleThumbnail);
}
void HistoryDialog::loadVisibleThumbnail()
{
    if (loadingThumbnail || !isVisible() || !isEnabled())
        return;
    // PNG readers can decode a whole 4K frame for a tiny thumbnail. Only
    // schedule visible items and re-evaluate after every asynchronous read.
    constexpr int decoded = Qt::UserRole + 1;
    int row = 0;
    for (; row < list->count(); ++row) {
        auto item = list->item(row);
        if (!item->data(decoded).toBool() && list->visualItemRect(item).intersects(list->viewport()->rect()))
            break;
    }
    if (row == list->count())
        return;
    loadingThumbnail = true;
    const QPersistentModelIndex target(list->model()->index(row, 0));
    const auto path = target.data(Qt::UserRole).toString();
    auto work = new QFutureWatcher<DecodedImage>(this);
    connect(work, &QFutureWatcherBase::finished, this, [this, work, target] {
        work->deleteLater();
        if (target.isValid()) {
            auto item = list->item(target.row());
            const auto result = work->result();
            item->setData(decoded, true);
            if (result.image.isNull())
                item->setText(item->text() + "      无法预览");
            else {
                item->setIcon(QPixmap::fromImage(result.image));
                item->setText(item->text()
                    + QString("      %1 × %2 px")
                        .arg(result.originalSize.width())
                        .arg(result.originalSize.height()));
            }
        }
        loadingThumbnail = false;
        loadVisibleThumbnail();
    });
    work->setFuture(QtConcurrent::run([path] { return readImage(path, true); }));
}
void HistoryDialog::refresh()
{
    info->setText(list->count()
            ? QString("%1 张    ·    双击复制    ·    P 贴图    ·    移除或清空记录不会删除文件")
                  .arg(list->count())
            : "暂无截图记录 · 保存截图后会显示在这里");
}
void HistoryDialog::load(bool pin)
{
    auto item = list->currentItem();
    if (!isEnabled() || !item)
        return;
    const auto path = item->data(Qt::UserRole).toString();
    auto work = new QFutureWatcher<DecodedImage>(this);
    info->setText(pin ? "正在加载贴图…" : "正在复制原图…");
    setEnabled(false);
    connect(work, &QFutureWatcherBase::finished, this, [this, work, pin] {
        setEnabled(true);
        work->deleteLater();
        if (!isVisible())
            return;
        const auto image = work->result().image;
        if (image.isNull()) {
            loadVisibleThumbnail();
            info->setText("图片已移动或无法打开。");
            return;
        }
        if (pin)
            emit pinRequested(image);
        else
            ImageOutput::copy(image);
        accept();
    });
    work->setFuture(QtConcurrent::run([path] { return readImage(path, false); }));
}
