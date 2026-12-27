#pragma once
#include "document.h"
namespace TextResult
{
QString paragraphs(const QString& input, const QList<QRectF>& boxes = {});
QList<TextBlock> parseBlocks(const QString& json, QString* error, const QSize& imageSize = {});
QList<TextBlock> parseTranslations(const QString& json, const QList<TextBlock>& source, QString* error);
}
