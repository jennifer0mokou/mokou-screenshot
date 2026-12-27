#pragma once
#include <QString>
class QAction;
QString captureShortcut(QAction* action);
bool registerPrintShortcut(QAction* action, QString* error);
