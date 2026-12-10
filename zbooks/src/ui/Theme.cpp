#include "ui/Theme.h"
#include <QApplication>
#include <QFont>

namespace theme {

static const char* kStyle = R"(
QMainWindow, #root { background: #ffffff; }
QLabel { color: #162b40; }

/* ---- TallyPrime GOLD Top Application Bar ---- */
#topBar { background: #233c59; border-bottom: 1px solid #182b40; }
#topBar QLabel { color: #ffffff; font-weight: 600; }
#brandTitle { font-size: 14px; font-weight: 700; color: #ffffff; }
#brandBadge {
    background: #f5d142; color: #162638;
    font-weight: 800; font-size: 10px;
    padding: 1px 6px; border-radius: 2px;
}

#topMenuBtn {
    background: transparent; color: #e8f1fa;
    border: 1px solid transparent; border-radius: 2px;
    padding: 4px 8px; font-weight: 600; font-size: 12px;
}
#topMenuBtn:hover { background: #33567d; border-color: #5b86b5; color: #ffffff; }
#topMenuBtn:pressed { background: #192d44; }
#topMenuBtn:disabled { color: #7e97b2; background: transparent; border-color: transparent; }

#goToBtn {
    background: #f2f7fc; color: #152b42;
    border: 1px solid #c8daec; border-radius: 2px;
    padding: 4px 20px; font-weight: 700; font-size: 12px;
    min-width: 170px;
}
#goToBtn:hover { background: #ffffff; border-color: #f5d142; }
#goToBtn:pressed { background: #ffc425; }

#companyBadge {
    background: #1a3048; color: #ffe484;
    padding: 3px 10px; border: 1px solid #446b94; border-radius: 2px;
    font-weight: 600; font-size: 12px;
}

/* ---- TallyPrime Sky-Blue Sub-Header Bar ---- */
#subHeaderBar {
    background: #b5d3ee; color: #102a43;
    border-bottom: 1px solid #8eb4d6;
}
#subHeaderTitle {
    color: #102a43; font-weight: 700; font-size: 12px; padding-left: 8px;
}
#subHeaderClose {
    background: transparent; color: #102a43;
    border: none; font-weight: 700; font-size: 14px; padding: 1px 10px;
}
#subHeaderClose:hover { background: #98bfe2; }

/* ---- Right Function-Key Button Bar ---- */
#buttonBar { background: #dceaf7; border-left: 1px solid #a9c3dd; }
#buttonBar QPushButton {
    background: #ffffff;
    border: 1px solid #a6bed6; border-radius: 1px;
    padding: 0px;
}
#buttonBar QPushButton:hover { background: #fff3c4; border-color: #d6a622; }
#buttonBar QPushButton:pressed { background: #ffc425; }
#buttonBar QPushButton:disabled { background: #eef4fa; border-color: #c5d6e6; }
#sideBtnKey { color: #2b67a4; font-weight: 700; font-size: 11px; }
#sideBtnText { color: #15293d; font-weight: 500; font-size: 11px; }
#sideBtnChevron { color: #6e8dad; font-weight: 700; font-size: 12px; }
#sideBtnKeyDisabled, #sideBtnTextDisabled, #sideBtnChevronDisabled { color: #9db0c4; font-size: 11px; }

/* ---- TallyPrime Two-Pane Gateway & Menus ---- */
#gatewayInfoPane {
    background: #ffffff;
    border-right: 1px solid #c3d6e8;
}
#infoSectionLabel {
    color: #2c629c; font-size: 11px; font-weight: 700; letter-spacing: 0.4px;
}
#infoValueLabel { color: #102a43; font-size: 13px; font-weight: 700; }
#infoSubLabel { color: #3c5c7a; font-size: 12px; }
#infoDivider { background: #c5d9ec; max-height: 1px; min-height: 1px; }

#gatewayBox { background: #e9f3fb; border: 1px solid #6b9dce; }
#gatewayBox QListWidget { background: #e9f3fb; }
#gatewayHeader {
    background: #2b67a4; color: #ffffff;
    padding: 7px 12px; font-weight: 700; font-size: 13px;
}

QListWidget {
    background: #ffffff; border: none; outline: 0;
    font-size: 13px; color: #102a43;
}
QListWidget::item { padding: 4px 16px; }
QListWidget::item:selected {
    background: #ffc425; color: #102a43; font-weight: 700;
}
QListWidget::item:disabled {
    color: #356ca3; font-weight: 700; font-size: 11px;
    padding-top: 8px; padding-bottom: 2px;
}

QTreeWidget { background: #ffffff; border: none; outline: 0; font-size: 13px; color: #162b40; }
QTreeWidget::item { padding: 4px 6px; }
QTreeWidget::item:selected { background: #ffc425; color: #102a43; font-weight: 600; }
QHeaderView::section {
    background: #2b67a4; color: #ffffff;
    padding: 5px 8px; border: none; font-weight: 600; font-size: 12px;
}

QTableWidget {
    background: #ffffff; border: none; outline: 0;
    font-size: 13px; color: #162b40; gridline-color: #e6eef5;
}
QTableWidget::item { padding: 3px 8px; }
QTableWidget::item:selected { background: #ffc425; color: #102a43; font-weight: 600; }

#reportSubtitle {
    background: #e9f3fb; color: #102a43;
    padding: 6px 14px; border-bottom: 1px solid #b5c9dc;
    font-weight: 600; font-size: 12px;
}
#formBox { background: #ffffff; border: 1px solid #8eb4d6; }
#formBox QLabel { font-size: 13px; }
#voucherFormBox { background: #f3f7e8; border: none; }
#voucherFormBox QLabel { font-size: 12px; color: #162b40; }
#voucherFormBox QLineEdit, #voucherFormBox QComboBox {
    background: #f3f7e8; border: none; border-bottom: 1px solid #dbe4c7; padding: 2px 4px;
}
#voucherFormBox QLineEdit:focus, #voucherFormBox QComboBox:focus {
    background: #ffe082; border: 1px solid #c78d00;
}
#voucherRibbon { background: #f3f7e8; border-bottom: 1px solid #d5e0c3; }
#voucherRule { background: #b9c8a3; max-height: 1px; min-height: 1px; }
#voucherSidePanel { background: #e8f2fc; border-left: 1px solid #9db8d4; }
#voucherSidePanel QListWidget { background: #e8f2fc; font-size: 12px; }
#voucherSidePanel QListWidget::item { padding: 3px 12px; }
#voucherSidePanel QListWidget::item:selected { background: #ffc425; color: #102a43; font-weight: 700; }
#voucherBottomBar { background: #dbe8f6; border-top: 1px solid #b4c8dc; }
#voucherBotBtn {
    background: #ffffff; color: #15293d;
    border: 1px solid #a6bed6; padding: 3px 12px; font-size: 11px; font-weight: 600;
}
#voucherBotBtn:hover { background: #fff3c4; border-color: #d6a622; }
#voucherBotBtn:disabled { background: #eef4fa; color: #9db0c4; border-color: #c5d6e6; }
#voucherBadge {
    background: #2b67a4; color: #ffffff;
    padding: 3px 16px; font-weight: 700; font-size: 13px;
}
#voucherBadgeInvoice {
    background: #25689e; color: #ffffff;
    padding: 3px 16px; font-weight: 700; font-size: 13px;
}
#voucherTaxBox {
    background: #ebf2dc; border-top: 1px solid #c9d7b0; border-bottom: 1px solid #c9d7b0;
    padding: 6px 18px;
}
#voucherBalanceHint { color: #476444; font-size: 11px; font-style: italic; }

QLineEdit, QComboBox {
    background: #ffffff; color: #162b40;
    border: 1px solid #b0c4d8; padding: 3px 7px; font-size: 13px;
}
QLineEdit:focus, QComboBox:focus { border: 2px solid #d49800; background: #fff2cc; }

#voucherTotals { color: #1f507a; font-weight: 700; font-size: 13px; }
#statusBar { background: #d4e2ef; border-top: 1px solid #b4c8dc; }
#statusBreadcrumb { color: #173752; font-weight: 700; padding: 3px 12px; font-size: 11px; }
#statusHint { color: #314e68; padding: 3px 12px; font-size: 11px; }
#placeholderText { font-size: 15px; color: #314e68; }
)";

void apply(QApplication& app) {
    QFont f = app.font();
    f.setPointSize(10);
    app.setFont(f);
    app.setStyleSheet(QString::fromUtf8(kStyle));
}

} // namespace theme
