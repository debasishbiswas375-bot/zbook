#include "ui/DisplayMoreReportsScreen.h"
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include "core/TdlEngine.h"
#include "ui/MenuHotkeys.h"
#include "ui/TdlDialog.h"

namespace {

const ui::MenuEntry kDisplayMoreMenu[] = {
    {nullptr, "ACCOUNTING", 0},
    {"rep.tb",         "Trial Balance                             [T]", 'T'},
    {"txn.daybook",    "Day Book                                  [D]", 'D'},
    {"rep.cashflow",   "Cash Flow                                 [C]", 'C'},
    {"rep.fundsflow",  "Funds Flow                                [F]", 'F'},
    {"menu.acctbooks", "Account Books                             [A]", 'A'},
    {"menu.stmt",      "Statements of Accounts                    [S]", 'S'},
    {nullptr, "INVENTORY", 0},
    {"menu.invbooks",  "Inventory Books                           [I]", 'I'},
    {nullptr, "STATUTORY & PAYROLL", 0},
    {"menu.statutory", "Statutory Reports                         [O]", 'O'},
    {"menu.payroll",   "Payroll Reports                           [P]", 'P'},
    {"menu.banking",   "Banking                                   [B]", 'B'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kAccountBooksMenu[] = {
    {nullptr, "SUMMARY & BOOKS", 0},
    {"rep.brs",        "Cash / Bank Book(s)                       [C]", 'C'},
    {"rep.ledger",     "Ledger                                    [L]", 'L'},
    {"rep.tb",         "Group Summary                             [G]", 'G'},
    {nullptr, "REGISTERS", 0},
    {"reg.sales",      "Sales Register                            [S]", 'S'},
    {"reg.purchase",   "Purchase Register                         [P]", 'P'},
    {"reg.journal",    "Journal Register                          [J]", 'J'},
    {"reg.creditnote", "Credit Note Register                      [R]", 'R'},
    {"reg.debitnote",  "Debit Note Register                       [D]", 'D'},
    {"txn.daybook",    "Day Book                                  [K]", 'K'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kStatementsMenu[] = {
    {nullptr, "OUTSTANDINGS", 0},
    {"rep.recv",       "Bills Receivable (Outstandings)           [O]", 'O'},
    {"rep.payb",       "Bills Payable (Outstandings)              [P]", 'P'},
    {nullptr, "ANALYSIS", 0},
    {"rep.cost",       "Cost Centres                              [C]", 'C'},
    {"rep.interest",   "Interest Calculations                     [I]", 'I'},
    {"rep.ratio",      "Ratio Analysis                            [R]", 'R'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kInventoryBooksMenu[] = {
    {nullptr, "STOCK BOOKS", 0},
    {"rep.stockitem",  "Stock Item Vouchers                       [I]", 'I'},
    {"rep.stock",      "Stock Summary                             [S]", 'S'},
    {"rep.godowns",    "Locations / Godowns                       [L]", 'L'},
    {"rep.batches",    "Batches & Expiry Report                   [B]", 'B'},
    {nullptr, "ORDER BOOKS", 0},
    {"rep.orders",     "Sales Order Book                          [O]", 'O'},
    {"rep.porders",    "Purchase Order Book                       [P]", 'P'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kStatutoryMenu[] = {
    {nullptr, "STATUTORY REPORTS", 0},
    {"menu.gst",       "GST Reports                               [G]", 'G'},
    {"menu.tds",       "TDS Reports                               [T]", 'T'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kGstReportsMenu[] = {
    {nullptr, "GST RETURNS & RECONCILIATION", 0},
    {"rep.gstr1",      "GSTR-1                                    [1]", '1'},
    {"rep.gstr2",      "GSTR-2A / 2B Reconciliation               [2]", '2'},
    {"rep.gstr3b",     "GSTR-3B                                   [3]", '3'},
    {"rep.gstr9",      "GSTR-9 Annual Computation                 [9]", '9'},
    {"rep.hsn",        "HSN / SAC Summary                         [H]", 'H'},
    {nullptr, "e-INVOICING & PORTAL UPLOAD", 0},
    {"rep.einv",       "e-Invoice & e-Way Bill Register           [E]", 'E'},
    {"exchange.online","Online Upload (GSTR-1 / 3B / IRN / EWB)   [W]", 'W'},
    {"rep.gst",        "GST Summary (Output vs Input)             [S]", 'S'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kTdsReportsMenu[] = {
    {nullptr, "TDS REPORTS", 0},
    {"rep.tds",        "TDS Outstandings / Summary                [S]", 'S'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kBankingMenu[] = {
    {nullptr, "BANKING UTILITIES", 0},
    {"rep.brs",        "Bank Reconciliation (BRS)                 [B]", 'B'},
    {"reg.payment",    "Cheque Printing (Payment Register)        [C]", 'C'},
    {"rep.cashflow",   "Cash / Bank Flow                          [R]", 'R'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kPayrollMenu[] = {
    {nullptr, "PAYROLL REPORTS", 0},
    {"rep.paysheet",   "Pay Sheet & Payslip PDF                   [P]", 'P'},
    {"master.alter.employee", "Employee Masters                   [E]", 'E'},
    {nullptr, "", 0},
    {"close",          "Quit                                      [Q]", 'Q'},
};

} // namespace

DisplayMoreReportsScreen::DisplayMoreReportsScreen(storage::CompanySession* session, MenuKind kind, QWidget* parent)
    : Screen(parent), m_kind(kind) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 20, 0, 0);

    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(460);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 8);
    v->setSpacing(0);

    auto* header = new QLabel(title());
    header->setObjectName("gatewayHeader");
    header->setAlignment(Qt::AlignCenter);
    v->addWidget(header);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->installEventFilter(this);

    switch (m_kind) {
        case MenuKind::DisplayMore:          ui::populateMenuList(m_list, kDisplayMoreMenu);    break;
        case MenuKind::AccountBooks:         ui::populateMenuList(m_list, kAccountBooksMenu);   break;
        case MenuKind::StatementsOfAccounts: ui::populateMenuList(m_list, kStatementsMenu);     break;
        case MenuKind::InventoryBooks:       ui::populateMenuList(m_list, kInventoryBooksMenu); break;
        case MenuKind::StatutoryReports:     ui::populateMenuList(m_list, kStatutoryMenu);      break;
        case MenuKind::GstReports:           ui::populateMenuList(m_list, kGstReportsMenu);     break;
        case MenuKind::TdsReports:           ui::populateMenuList(m_list, kTdsReportsMenu);     break;
        case MenuKind::Banking:              ui::populateMenuList(m_list, kBankingMenu);        break;
        case MenuKind::PayrollReports:       ui::populateMenuList(m_list, kPayrollMenu);        break;
    }

    if (session && m_kind == MenuKind::DisplayMore) {
        const auto addons = core::loadTdlRegistry(TdlDialog::registryPath(session));
        QVector<core::TdlMenuItem> extras;
        for (const core::TdlAddon& a : addons) {
            if (!a.enabled) continue;
            for (const core::TdlMenuItem& mi : a.menus)
                if (mi.targetMenu == "DisplayMoreReports") extras.push_back(mi);
        }
        if (!extras.isEmpty()) {
            const int ins = qMax(0, m_list->count() - 2);
            auto* hdr = new QListWidgetItem(tr("TDL REPORTS"));
            hdr->setFlags(Qt::NoItemFlags);
            m_list->insertItem(ins, hdr);
            int p = ins + 1;
            for (const core::TdlMenuItem& mi : extras) {
                QString lbl = mi.title;
                if (mi.hotkey != 0) lbl += QString("  [%1]").arg(QChar(mi.hotkey));
                auto* it = new QListWidgetItem(lbl);
                it->setData(Qt::UserRole, mi.actionId);
                if (mi.hotkey != 0) it->setData(Qt::UserRole + 1, int(mi.hotkey));
                m_list->insertItem(p++, it);
            }
            m_list->setFixedHeight(m_list->sizeHintForRow(0) * m_list->count() + 18);
        }
    }
    v->addWidget(m_list);

    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        const QString id = it->data(Qt::UserRole).toString();
        if (id == "close") emit closeRequested();
        else if (!id.isEmpty()) emit activated(id);
    });
}

QString DisplayMoreReportsScreen::title() const {
    switch (m_kind) {
        case MenuKind::DisplayMore:          return tr("Display More Reports");
        case MenuKind::AccountBooks:         return tr("Account Books");
        case MenuKind::StatementsOfAccounts: return tr("Statements of Accounts");
        case MenuKind::InventoryBooks:       return tr("Inventory Books");
        case MenuKind::StatutoryReports:     return tr("Statutory Reports");
        case MenuKind::GstReports:           return tr("GST Reports");
        case MenuKind::TdsReports:           return tr("TDS Reports");
        case MenuKind::Banking:              return tr("Banking");
        case MenuKind::PayrollReports:       return tr("Payroll Reports");
    }
    return tr("Display More Reports");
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
