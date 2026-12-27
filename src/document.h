#pragma once
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QImage>
#include <QObject>
#include <QPainterPath>
#include <QRectF>
#include <optional>
struct Mark {
    enum Kind { Pen, Line, Mosaic, Redact, Text } kind = Pen;
    QPointF start, end;
    QPainterPath path;
    QRectF clip;
    QColor color = QColor("#ff647c");
    qreal width = 3;
    QString text;
    QFont font;
    bool operator==(const Mark&) const = default;
    QRectF bounds() const;
    bool hits(QPointF point) const;
    Mark moved(QPointF delta, const QRectF& area) const;
};
struct TextBlock {
    QRectF box; // 0..1 relative to the OCR input image
    QString source;
    QString translation;
    bool operator==(const TextBlock&) const = default;
};
class Document : public QObject
{
    Q_OBJECT
public:
    explicit Document(QObject* parent = nullptr);
    quint64 revision = 0;
    QSizeF logicalSize;
    QPoint desktopOrigin;
    QRectF selection;
    QList<QRect> windowFrames;
    bool localOcr = true, mergeParagraphs = false, showHints = true;
    int shadeOpacity = 145;
    QString apiHost;
    enum Tool { Select, Pen, Line, Mosaic, Redact, Text, Picker, ReadText };
    Tool tool = Select;
    QColor color = QColor("#ff647c");
    qreal penWidth = 3;
    qreal mosaicWidth = 32;
    QFont textFont;
    QColor textColor = QColor("#ff647c");
    int pickerZoom = 12;
    int textBackgroundOpacity = 220;
    int readingOpacity = 255;
    void reset(const QImage& source, const QSizeF& size, const QPoint& origin = {});
    QPoint pixelAt(QPointF logical) const;
    QRect pixelRect(const QRectF& logical) const;
    QImage rendered() const;
    QBrush mosaicBrush() const;
    qsizetype markCount() const
    {
        return marks.size();
    }
    bool canRedo() const
    {
        return !undone.isEmpty();
    }
    QImage crop() const;
    void addMark(const Mark& mark);
    bool canUndo() const
    {
        return !history.isEmpty();
    }
    int selectedMark() const
    {
        return selected;
    }
    const Mark* currentMark() const
    {
        return selected < 0 ? nullptr : &marks.at(selected);
    }
    bool selectAt(QPointF point, bool cycle = false);
    void deselect();
    void updateMark(const Mark& value);
    void removeMark();
    bool hasMasks() const;
    void undo();
    void redo();
    const QList<TextBlock>& textBlocks() const
    {
        return blocks;
    }
    QRectF recognitionRegion() const
    {
        return textRegion;
    }
    const QString& description() const
    {
        return descriptionText;
    }
    bool translationVisible() const
    {
        return showTranslation;
    }
    bool hasTranslation() const;
    QString readableText() const;
    void setTextBlocks(const QList<TextBlock>& value, bool translated = false);
    bool showingQr() const
    {
        return qrResult;
    }
    void setDescription(const QString& value, bool qr = false);
    void setTranslationVisible(bool translated);
    void clearTranslations();
    void clearDescription();
    void setSelection(const QRectF& rect);
    void setTool(Tool value);
    static QImage stitch(
        const QList<QImage>& images, bool horizontal, int gap = 0, const QSize& maximumSize = {});

private:
    QList<TextBlock> blocks;
    QRectF textRegion;
    bool qrResult = false;
    QString descriptionText;
    bool showTranslation = false;
    void clearResultData();
    void invalidateContent();
    QImage image;
    struct Change {
        int index;
        std::optional<Mark> before, after;
    };
    void commit(const Change& change);
    void apply(const Change& change, bool forward);
    QList<Change> history, undone;
    QList<Mark> marks;
    int selected = -1;
    mutable int renderedCount = 0;
    mutable QImage composite;
signals:
    void changed();
    void resultsChanged();
    void selectionChanged();
};
void paintMark(QPainter& painter, const Mark& mark, const QBrush& mosaic = {});
