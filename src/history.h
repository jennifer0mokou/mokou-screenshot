#pragma once
#include <QDialog>
class QListWidget;
class QLabel;
class History
{
public:
    static QStringList entries(const QString& directory, int limit);
    static void record(const QString& path, int limit);
    static void retain(int limit);
    static void remove(const QString& path);
};
class HistoryDialog final : public QDialog
{
    Q_OBJECT
public:
    HistoryDialog(const QString& directory, int limit);
signals:
    void pinRequested(const QImage& image);

private:
    QListWidget* list;
    QLabel* info;
    void load(bool pin);
    bool loadingThumbnail = false;
    void loadVisibleThumbnail();
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void refresh();
};
