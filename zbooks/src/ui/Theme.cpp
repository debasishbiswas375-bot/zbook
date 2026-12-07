#include "ui/Theme.h"
#include <QApplication>
#include <QFont>

namespace theme {

static const char* kStyle = R"(
QMainWindow, #root { background: #eef3f8; }
QLabel { color: #162b40; }

/* ---- TallyPrime Top Bar ---- */
#topBar { background: #234e70; border-bottom: 2px solid #173752; }
#topBar QLabel { color: #ffffff; font-weight: 600; }
#brandBadge {
    background: #f7c948; color: #173752;
    font-weight: 700; font-size: 11px;
    padding: 2px 6px; border-radius: 2px;
}
#screenTitle { font-size: 14px; color: #dcebf7; font-weight: 600; }
#companyBadge {
    background: #173752; color: #ffe484;
    padding: 4px 10px; border: 1px solid #356991; border-radius: 2px;
    font-weight: 600;
}
#topMenuBtn {
    background: transparent; color: #e8f1f8;
    border: 1px solid transparent; border-radius: 2px;
    padding: 4px 10px; font-weight: 600; font-size: 13px;
}
#topMenuBtn:hover { background: #2e628c; border-color: #4f85b0; color: #ffffff; }
#topMenuBtn:pressed { background: #173752; }

#goToBtn {
    background: #ffffff; color: #173752;
    border: 2px solid #f7c948; border-radius: 3px;
    padding: 4px 18px; font-weight: 700; font-size: 13px;
    min-width: 190px;
}
#goToBtn:hover { background: #fff7d6; }
#goToBtn:pressed { background: #f7c948; }

/* ---- Right Function-Key Button Bar ---- */
#buttonBar { background: #dce8f3; border-left: 1px solid #b4c8dc; }
#buttonBar QPushButton {
    text-align: left; padding: 6px 10px;
    background: #ffffff; color: #162b40;
    border: 1px solid #a9bfd4; border-radius: 2px;
    font-size: 13px; font-weight: 500;
}
#buttonBar QPushButton:hover { background: #fff0b3; border-color: #d6a622; }
#buttonBar QPushButton:pressed { background: #f7c948; }

/* ---- TallyPrime Two-Pane Gateway & Menus ---- */
#gatewayInfoPane {
    background: #e8f1f8; border: 1px solid #b8cbdc;
}
#infoSectionLabel {
    color: #3a5d7c; font-size: 11px; font-weight: 700; letter-spacing: 0.5px;
}
#infoValueLabel {
    color: #102a43; font-size: 14px; font-weight: 600;
}
#infoSubLabel {
    color: #426380; font-size: 12px;
}
#infoDivider {
    background: #b8cbdc; max-height: 1px; min-height: 1px;
}

#gatewayBox { background: #ffffff; border: 1px solid #a9bfd4; }
#gatewayHeader {
    background: #234e70; color: #ffffff;
    padding: 8px 12px; font-weight: 700; font-size: 14px;
}

QListWidget {
    background: #ffffff; border: none; outline: 0;
    font-size: 14px; color: #162b40;
}
QListWidget::item { padding: 5px 18px; }
QListWidget::item:selected {
    background: #f8d254; color: #102a43; font-weight: 600;
}
QListWidget::item:disabled {
    color: #234e70; font-weight: 700; font-size: 12px;
    padding-top: 8px; padding-bottom: 3px;
}

QTreeWidget { background: #ffffff; border: none; outline: 0; font-size: 14px; color: #162b40; }
QTreeWidget::item { padding: 4px 6px; }
QTreeWidget::item:selected { background: #f8d254; color: #102a43; font-weight: 600; }
QHeaderView::section {
    background: #234e70; color: #ffffff;
    padding: 6px 8px; border: none; font-weight: 600;
}

QTableWidget {
    background: #ffffff; border: none; outline: 0;
    font-size: 14px; color: #162b40; gridline-color: #eef3f8;
}
QTableWidget::item { padding: 4px 8px; }
QTableWidget::item:selected { background: #f8d254; color: #102a43; font-weight: 600; }

#reportSubtitle {
    background: #e1ecf5; color: #162b40;
    padding: 6px 14px; border-bottom: 1px solid #b4c8dc;
    font-weight: 600;
}
#formBox { background: #ffffff; border: 1px solid #a9bfd4; }
#formBox QLabel { font-size: 14px; }
QLineEdit, QComboBox {
    background: #ffffff; color: #162b40;
    border: 1px solid #a9bfd4; padding: 5px 8px; font-size: 14px;
}
QLineEdit:focus, QComboBox:focus { border: 2px solid #e0a81a; background: #fffdf5; }

#voucherTotals { color: #234e70; font-weight: 700; }
#statusBar { background: #d4e2ef; border-top: 1px solid #b4c8dc; }
#statusBreadcrumb { color: #173752; font-weight: 700; padding: 4px 12px; font-size: 12px; }
#statusHint { color: #314e68; padding: 4px 12px; font-size: 12px; }
#placeholderText { font-size: 16px; color: #314e68; }
)";

void apply(QApplication& app) {
    QFont f = app.font();
    f.setPointSize(10);
    app.setFont(f);
    app.setStyleSheet(QString::fromUtf8(kStyle));
}

} // namespace theme
