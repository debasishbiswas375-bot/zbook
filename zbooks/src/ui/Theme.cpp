#include "ui/Theme.h"
#include <QApplication>
#include <QFont>

namespace theme {

static const char* kStyle = R"(
QMainWindow, #root { background: #ffffff; }
QLabel { color: #1b1535; }

/* ---- Top bar ---- */
#topBar { background: #2a1f4d; border-bottom: 1px solid #1c1438; }
#topBar QLabel { color: #ffffff; font-weight: 600; }
#brandTitle { font-size: 14px; font-weight: 700; color: #ffffff; }
#brandBadge {
    background: #14b8a6; color: #ffffff;
    font-weight: 800; font-size: 10px;
    padding: 1px 6px; border-radius: 6px;
}

#topMenuBtn {
    background: transparent; color: #ece8f8;
    border: 1px solid transparent; border-radius: 6px;
    padding: 4px 8px; font-weight: 600; font-size: 12px;
}
#topMenuBtn:hover { background: #4a3a7a; border-color: #7a68b0; color: #ffffff; }
#topMenuBtn:pressed { background: #150f2e; }
#topMenuBtn:disabled { color: #a99bd0; background: transparent; border-color: transparent; }

#goToBtn {
    background: #f6f5fb; color: #152b42;
    border: 1px solid #d3cde8; border-radius: 6px;
    padding: 4px 20px; font-weight: 700; font-size: 12px;
    min-width: 170px;
}
#goToBtn:hover { background: #ffffff; border-color: #14b8a6; }
#goToBtn:pressed { background: #cdeee8; }

#companyBadge {
    background: #3b2a63; color: #c9f2ec;
    padding: 3px 10px; border: 1px solid #5b4a96; border-radius: 6px;
    font-weight: 600; font-size: 12px;
}

/* ---- Title bar ---- */
#subHeaderBar {
    background: #ece9f7; color: #1b1535;
    border-bottom: 1px solid #cfc8e8;
}
#subHeaderTitle {
    color: #1b1535; font-weight: 700; font-size: 12px; padding-left: 8px;
}
#subHeaderClose {
    background: transparent; color: #1b1535;
    border: none; font-weight: 700; font-size: 14px; padding: 1px 10px;
}
#subHeaderClose:hover { background: #ddd6f2; }

/* ---- Function-key panel (left) ---- */
#buttonBar { background: #f1eff9; border-right: 1px solid #d3cde8; }
#buttonBar QPushButton {
    background: #ffffff;
    border: 1px solid #d3cde8; border-radius: 5px;
    padding: 0px;
}
#buttonBar QPushButton:hover { background: #e3f6f3; border-color: #14b8a6; }
#buttonBar QPushButton:pressed { background: #cdeee8; }
#buttonBar QPushButton:disabled { background: #f6f5fb; border-color: #e2def0; }
#sideBtnKey { color: #0f766e; background: #e3f6f3; border-radius: 4px; padding: 1px 5px; font-weight: 700; font-size: 10px; }
#sideBtnText { color: #1b1535; font-weight: 500; font-size: 11px; }
#sideBtnChevron { color: #8b80b5; font-weight: 700; font-size: 12px; }
#sideBtnKeyDisabled, #sideBtnTextDisabled, #sideBtnChevronDisabled { color: #aaa3c7; font-size: 10px; }

/* ---- Home screen & menus ---- */
#gatewayInfoPane {
    background: #ffffff;
    border-right: 1px solid #e2def0;
}
#infoSectionLabel {
    color: #6a5aa5; font-size: 11px; font-weight: 700; letter-spacing: 0.4px;
}
#infoValueLabel { color: #1b1535; font-size: 13px; font-weight: 700; }
#infoSubLabel { color: #5b5280; font-size: 12px; }
#infoDivider { background: #e2def0; max-height: 1px; min-height: 1px; }

#gatewayBox { background: #faf9fe; border: 1px solid #b9b0dc; }
#gatewayBox QListWidget { background: #faf9fe; }
#gatewayHeader {
    background: #0f766e; color: #ffffff;
    padding: 7px 12px; font-weight: 700; font-size: 13px;
}

QListWidget {
    background: #ffffff; border: none; outline: 0;
    font-size: 13px; color: #1b1535;
}
QListWidget::item { padding: 4px 16px; }
QListWidget::item:selected {
    background: #cdeee8; color: #1b1535; font-weight: 700; border-left: 3px solid #14b8a6;
}
QListWidget::item:disabled {
    color: #6a5aa5; font-weight: 700; font-size: 11px;
    padding-top: 8px; padding-bottom: 2px;
}

QTreeWidget { background: #ffffff; border: none; outline: 0; font-size: 13px; color: #1b1535; }
QTreeWidget::item { padding: 4px 6px; }
QTreeWidget::item:selected { background: #cdeee8; color: #1b1535; font-weight: 600; }
QHeaderView::section {
    background: #ffffff; color: #1b1535;
    padding: 5px 8px; border: none; border-bottom: 1px solid #b9b0dc;
    font-weight: 700; font-size: 12px;
}

QTableWidget {
    background: #ffffff; border: none; outline: 0;
    font-size: 13px; color: #1b1535; gridline-color: #ece9f7;
}
QTableWidget::item { padding: 3px 8px; }
QTableWidget::item:selected { background: #cdeee8; color: #1b1535; font-weight: 600; }

#reportSubtitle {
    background: #ffffff; color: #1b1535;
    padding: 6px 14px; border-bottom: 1px solid #d3cde8;
    font-weight: 600; font-size: 12px;
}
#formBox { background: #ffffff; border: 1px solid #cfc8e8; }
#formBox QLabel { font-size: 13px; }
#voucherFormBox { background: #ffffff; border: none; }
#voucherFormBox QLabel { font-size: 12px; color: #1b1535; }
#voucherFormBox QLineEdit, #voucherFormBox QComboBox {
    background: #ffffff; border: none; border-bottom: 1px solid #e2def0; padding: 2px 4px;
}
#voucherFormBox QLineEdit:focus, #voucherFormBox QComboBox:focus {
    background: #e3f6f3; border: 1px solid #14b8a6;
}
#voucherRibbon { background: #ffffff; border-bottom: 1px solid #e2def0; }
#voucherRule { background: #cfc8e8; max-height: 1px; min-height: 1px; }
#voucherSidePanel { background: #f6f5fb; border-left: 1px solid #d3cde8; }
#voucherSidePanel QListWidget { background: #f6f5fb; font-size: 12px; }
#voucherSidePanel QListWidget::item { padding: 3px 12px; }
#voucherSidePanel QListWidget::item:selected { background: #cdeee8; color: #1b1535; font-weight: 700; }
#voucherBottomBar { background: #f1eff9; border-top: 1px solid #d3cde8; }
#voucherBotBtn {
    background: #ffffff; color: #1b1535;
    border: 1px solid #d3cde8; padding: 3px 12px; font-size: 11px; font-weight: 600;
}
#voucherBotBtn:hover { background: #e3f6f3; border-color: #14b8a6; }
#voucherBotBtn:disabled { background: #f6f5fb; color: #aaa3c7; border-color: #e2def0; }
#voucherBadge {
    background: #0f766e; color: #ffffff;
    padding: 3px 16px; font-weight: 700; font-size: 13px;
}
#voucherBadgeInvoice {
    background: #0f766e; color: #ffffff;
    padding: 3px 16px; font-weight: 700; font-size: 13px;
}
#voucherTaxBox {
    background: #f6f5fb; border-top: 1px solid #e2def0; border-bottom: 1px solid #e2def0;
    padding: 6px 18px;
}
#voucherFormBox QLabel#voucherBadge, #voucherFormBox QLabel#voucherBadgeInvoice { color: #ffffff; }
#voucherBalanceHint { color: #5b5280; font-size: 11px; font-style: italic; }

QLineEdit, QComboBox {
    background: #ffffff; color: #1b1535;
    border: 1px solid #c9c2e3; padding: 3px 7px; font-size: 13px;
}
QLineEdit:focus, QComboBox:focus { border: 2px solid #14b8a6; background: #f0fbf9; }

#voucherTotals { color: #3b2a63; font-weight: 700; font-size: 13px; }
#statusBar { background: #ece9f7; border-top: 1px solid #d3cde8; }
#statusBreadcrumb { color: #1b1535; font-weight: 700; padding: 3px 12px; font-size: 11px; }
#statusHint { color: #5b5280; padding: 3px 12px; font-size: 11px; }
#placeholderText { font-size: 15px; color: #5b5280; }
)";

void apply(QApplication& app) {
    QFont f = app.font();
    f.setPointSize(10);
    app.setFont(f);
    app.setStyleSheet(QString::fromUtf8(kStyle));
}

} // namespace theme
