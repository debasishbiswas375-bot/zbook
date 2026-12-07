#include "ui/DisplayMoreReportsScreen.h"
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include "ui/MenuHotkeys.h"

namespace {
const ui::MenuEntry kReportMenu[] = {
    {nullptr, "ACCOUNT BOOKS", 0},
    {"rep.ledger",    "Ledger Vouchers                           [L]", 'L'},
    {"txn.daybook",   "Day Book                                  [D]", 'D'},
    {"rep.tb",        "Trial Balance                             [T]", 'T'},
    {nullptr, "INVENTORY BOOKS", 0},
    {"rep.stock",     "Stock Summary                             [K]", 'K'},
    {"rep.stockitem", "Stock Item Vouchers                       [I]", 'I'},
    {nullptr, "STATEMENTS & FLOW", 0},
    {"rep.recv",      "Bills Receivable (Outstandings)           [R]", 'R'},
    {"rep.payb",      "Bills Payable (Outstandings)              [P]", 'P'},
    {"rep.cashflow",  "Cash Flow                                 [C]", 'C'},
    {"rep.fundsflow", "Funds Flow                                [F]", 'F'},
    {nullptr, "BANKING", 0},
    {"rep.brs",       "Bank Reconciliation (BRS)                 [B]", 'B'},
    {nullptr, "STATUTORY REPORTS (GST / TDS)", 0},
    {"rep.gst",       "GST Summary                               [G]", 'G'},
    {"rep.gstr1",     "GSTR-1 (Outward Supplies)                 [1]", '1'},
    {"rep.gstr3b",    "GSTR-3B Summary                           [3]", '3'},
    {"rep.hsn",       "HSN / SAC Summary                         [H]", 'H'},
    {"rep.tds",       "TDS Summary                               [S]", 'S'},
    {nullptr, "", 0},
    {"close",         "Quit                                      [Q]", 'Q'},
};
} // namespace

DisplayMoreReportsScreen::DisplayMoreReportsScreen(QWidget* parent) : Screen(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 20, 0, 0);

    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(460);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 8);
    v->setSpacing(0);

    auto* header = new QLabel(tr("Display More Reports"));
    header->setObjectName("gatewayHeader");
    header->setAlignment(Qt::AlignCenter);
    v->addWidget(header);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->installEventFilter(this);
    ui::populateMenuList(m_list, kReportMenu);
    v->addWidget(m_list);

    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        const QString id = it->data(Qt::UserRole).toString();
        if (id == "close") emit closeRequested();
        else if (!id.isEmpty()) emit activated(id);
    });
}

bool DisplayMoreReportsScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_list && ui::handleMenuHotkey(m_list, ev, [this](const QString& id) {
            if (id == "close") emit closeRequested();
            else emit activated(id);
        })) {
        return true;
    }
    return Screen::eventFilter(obj, ev);
}

QList<ButtonSpec> DisplayMoreReportsScreen::buttons() {
    return {ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }}};
}

void DisplayMoreReportsScreen::onShown() { m_list->setFocus(); }
