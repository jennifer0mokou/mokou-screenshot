#pragma once
#include "document.h"
#include <QIcon>
class QDialog;
QIcon toolIcon(Document::Tool tool);
QString toolbarStyle();
void styleDialog(QDialog* dialog);
