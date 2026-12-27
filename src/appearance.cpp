#include "appearance.h"
#include <QDialog>
#include <QPainter>
QIcon toolIcon(Document::Tool tool)
{
    QPixmap pix(48, 48);
    pix.setDevicePixelRatio(3);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#aee5d2"), 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (tool) {
    case Document::Select:
        for (int a = 0; a < 4; ++a) {
            p.drawPolyline(QPolygonF { { 2, 6 }, { 2, 2 }, { 6, 2 } });
            p.translate(16, 0);
            p.rotate(90);
        }
        break;
    case Document::Pen:
        p.drawPolygon(QPolygonF { { 2, 14 }, { 3, 10 }, { 11, 2 }, { 14, 5 }, { 6, 13 } });
        p.drawLine(9, 4, 12, 7);
        break;
    case Document::Line:
        p.drawLine(4, 12, 12, 4);
        p.drawEllipse(QPointF(3, 13), 1.45, 1.45);
        p.drawEllipse(QPointF(13, 3), 1.45, 1.45);
        break;
    case Document::Mosaic:
        for (int i = 0; i < 9; ++i)
            p.fillRect(2 + i % 3 * 4, 2 + i / 3 * 4, 4, 4, QColor(174, 229, 210, i % 2 ? 90 : 230));
        break;
    case Document::Redact:
        p.setBrush(p.pen().color());
        p.drawRoundedRect(QRectF(2, 4, 12, 8), 1, 1);
        break;
    case Document::Text:
        p.drawPolyline(QPolygonF { { 3, 5 }, { 3, 3 }, { 13, 3 }, { 13, 5 } });
        p.drawLine(8, 3, 8, 14);
        p.drawLine(6, 14, 10, 14);
        break;
    case Document::Picker:
        p.drawPolygon(QPolygonF { { 2, 14 }, { 3, 10 }, { 9, 4 }, { 12, 7 }, { 6, 13 } });
        p.drawLine(8, 3, 13, 8);
        p.drawLine(11, 5, 14, 2);
        break;
    default:
        break;
    }
    p.end();
    return QIcon(pix);
}
QString toolbarStyle()
{
    return "QFrame#editorBar,QFrame#toolOptions{background:#182329;border:1px solid "
           "#46595b;border-radius:14px;}"
           "QPushButton,QToolButton{color:#e6eeea;background:transparent;border:0;border-radius:7px;padding:"
           "7px "
           "8px;}"
           "QPushButton:hover,QToolButton:hover{background:#34443f;}"
           "QPushButton:checked,QToolButton:checked{background:#294f46;color:#b9f8da;}"
           "QPushButton:disabled,QToolButton:disabled{color:#687b73;}"
           "QPushButton#save{background:#a7e4c6;color:#142e23;font-weight:600;padding:8px 14px;}"
           "QPushButton#save:hover{background:#c1f1d9;}"
           "QLabel,QCheckBox{color:#e0eae5;background:transparent;border:0;}"
           "QLabel#toolbarStatus{color:#a9bcb1;}"
           "QLineEdit,QComboBox,QSpinBox{background:#2c3b35;color:#e6eeea;border:1px solid "
           "#4c6257;border-radius:5px;padding:5px;}"
           "QComboBox QAbstractItemView{background:#25372f;color:#e6eeea;selection-background-color:#426951;}"
           "QCheckBox::indicator{width:16px;height:16px;}";
}

void styleDialog(QDialog* dialog)
{
    dialog->setStyleSheet(R"(
        QTabWidget::pane {border:1px solid palette(midlight); border-radius:10px;}
        QTabBar::tab {padding:9px 20px; margin:2px; border-radius:7px;}
        QTabBar::tab:selected {color:#142e23; background:#a7e4c6; font-weight:600;}
        QLineEdit, QPlainTextEdit, QListWidget {
            background:palette(base); border:1px solid palette(midlight); border-radius:6px; padding:4px 8px;
        }
        QLineEdit:focus, QPlainTextEdit:focus, QComboBox:focus, QSpinBox:focus {border-color:#5daf8b;}
        QComboBox, QLineEdit, QSpinBox {min-height:26px;}
        QPushButton {padding:7px 15px; border:1px solid palette(midlight); border-radius:7px; background:palette(button);}
        QPushButton:hover {border-color:#5daf8b;}
        QPushButton#apply {background:#a7e4c6; color:#142e23; font-weight:600; border-color:#84c9ac;}
        QPushButton#apply:hover {background:#bdecda;}
        QPushButton:focus {border-color:#5daf8b;}
        QPushButton:pressed {background:palette(midlight);}
        QListWidget::item {padding:4px; border-radius:6px;}
        QListWidget::item:selected {background:#335c50; color:white;}
    )");
}
