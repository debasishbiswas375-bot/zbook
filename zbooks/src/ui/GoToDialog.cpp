#include "ui/GoToDialog.h"
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>
#include "core/Models.h"
#include "storage/CompanySession.h"

GoToDialog::GoToDialog(storage::CompanySession* session, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Go To"));
    setMinimumSize(540, 460);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 8);
    v->setSpacing(0);

    auto* header = new QLabel(tr("Go To  (Alt+G)   —   Type to jump to any Report, Voucher, or Ledger"));
    header->setObjectName("gatewayHeader");
    v->addWidget(header);

    auto* searchWrap = new QWidget;
    auto* sv = new QVBoxLayout(searchWrap);
    sv->setContentsMargins(12, 10, 12, 8);
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search reports, ledgers, vouchers, masters..."));
    m_search->installEventFilter(this);
    sv->addWidget(m_search);
    v->addWidget(searchWrap);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    v->addWidget(m_list, 1);

    populate(session);
    applyFilter(QString());
    m_search->setFocus();

    connect(m_search, &QLineEdit::textChanged, this, &GoToDialog::applyFilter);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { acceptCurrent(); });
}

void GoToDialog::populate(storage::CompanySession* session) {
    m_entries = {
        {tr("Common Reports"), tr("Balance Sheet"),                    "rep.bs"},
        {tr("Common Reports"), tr("Profit & Loss A/c"),                "rep.pl"},
        {tr("Common Reports"), tr("Stock Summary"),                    "rep.stock"},
        {tr("Common Reports"), tr("Trial Balance"),                    "rep.tb"},
        {tr("Common Reports"), tr("Day Book"),                         "txn.daybook"},
        {tr("Common Reports"), tr("Ratio Analysis"),                   "rep.ratio"},
        {tr("Common Reports"), tr("Display More Reports"),             "rep.more"},
        {tr("Account Books"),  tr("Sales Register (D A S)"),           "reg.sales"},
        {tr("Account Books"),  tr("Purchase Register (D A P)"),        "reg.purchase"},
        {tr("Account Books"),  tr("Journal Register (D A J)"),         "reg.journal"},
        {tr("Account Books"),  tr("Credit Note Register"),             "reg.creditnote"},
        {tr("Account Books"),  tr("Debit Note Register"),              "reg.debitnote"},
        {tr("Account Books"),  tr("Ledger Vouchers (Pick Ledger)"),    "rep.ledger"},
        {tr("Outstandings & Flow"), tr("Bills Receivable"),            "rep.recv"},
        {tr("Outstandings & Flow"), tr("Bills Payable"),               "rep.payb"},
        {tr("Outstandings & Flow"), tr("Cash Flow"),                   "rep.cashflow"},
        {tr("Outstandings & Flow"), tr("Funds Flow"),                  "rep.fundsflow"},
        {tr("Outstandings & Flow"), tr("Cost Centre Summary"),         "rep.cost"},
        {tr("Outstandings & Flow"), tr("Interest Calculation"),        "rep.interest"},
        {tr("Banking"),        tr("Banking Menu (N)"),                 "menu.banking"},
        {tr("Banking"),        tr("Bank Reconciliation (BRS)"),        "rep.brs"},
        {tr("Banking"),        tr("Cheque Printing (Payment Register)"),"reg.payment"},
        {tr("Statutory"),      tr("GST Reports (D O G)"),              "menu.gst"},
        {tr("Statutory"),      tr("GST Summary"),                      "rep.gst"},
        {tr("Statutory"),      tr("GSTR-1 (D O G 1)"),                 "rep.gstr1"},
        {tr("Statutory"),      tr("GSTR-2A / 2B Reconciliation (D O G 2)"), "rep.gstr2"},
        {tr("Statutory"),      tr("GSTR-3B (D O G 3)"),                "rep.gstr3b"},
        {tr("Statutory"),      tr("GSTR-9 Annual Summary (D O G 9)"),  "rep.gstr9"},
        {tr("Statutory"),      tr("HSN / SAC Summary"),                "rep.hsn"},
        {tr("Statutory"),      tr("e-Invoice & e-Way Bill Register"),  "rep.einv"},
        {tr("Statutory"),      tr("Online GST / IRN / EWB Upload"),    "exchange.online"},
        {tr("Statutory"),      tr("TDS Summary (D O T)"),              "rep.tds"},
        {tr("Vouchers"),       tr("Contra Voucher (F4)"),              "voucher.contra"},
        {tr("Vouchers"),       tr("Payment Voucher (F5)"),             "voucher.payment"},
        {tr("Vouchers"),       tr("Receipt Voucher (F6)"),             "voucher.receipt"},
        {tr("Vouchers"),       tr("Journal Voucher (F7)"),             "voucher.journal"},
        {tr("Vouchers"),       tr("Sales Voucher (F8)"),               "voucher.sales"},
        {tr("Vouchers"),       tr("Purchase Voucher (F9)"),            "voucher.purchase"},
        {tr("Vouchers"),       tr("Credit Note (Alt+F6)"),             "voucher.creditnote"},
        {tr("Vouchers"),       tr("Debit Note (Alt+F5)"),              "voucher.debitnote"},
        {tr("Vouchers"),       tr("Sales Order (Ctrl+F8)"),            "voucher.salesorder"},
        {tr("Vouchers"),       tr("Purchase Order (Ctrl+F9)"),         "voucher.purchaseorder"},
        {tr("Vouchers"),       tr("Delivery Note (Alt+F8)"),           "voucher.deliverynote"},
        {tr("Vouchers"),       tr("Receipt Note (Alt+F9)"),            "voucher.receiptnote"},
        {tr("Vouchers"),       tr("Stock Journal (Alt+F7)"),           "voucher.stockjournal"},
        {tr("Vouchers"),       tr("Physical Stock (Ctrl+F7)"),         "voucher.physicalstock"},
        {tr("Masters"),        tr("Create Ledger"),                    "master.create.ledger"},
        {tr("Masters"),        tr("Alter Ledger"),                     "master.alter.ledger"},
        {tr("Masters"),        tr("Create Cost Centre"),               "master.create.cost"},
        {tr("Masters"),        tr("Alter Cost Centre"),                "master.alter.cost"},
        {tr("Masters"),        tr("Create Stock Item"),                "master.create.stkitem"},
        {tr("Masters"),        tr("Alter Stock Item"),                 "master.alter.stkitem"},
        {tr("Masters"),        tr("Create Stock Group"),               "master.create.stkgrp"},
        {tr("Masters"),        tr("Create Unit"),                      "master.create.unit"},
        {tr("Masters"),        tr("Create Godown / Location"),         "master.create.godown"},
        {tr("Masters"),        tr("Alter Godown / Location"),          "master.alter.godown"},
        {tr("Masters"),        tr("Create Employee (Payroll)"),        "master.create.employee"},
        {tr("Masters"),        tr("Alter Employee (Payroll)"),         "master.alter.employee"},
        {tr("Masters"),        tr("Chart of Accounts"),                "master.chart"},
        {tr("Inventory Books"),tr("Stock Item Vouchers (Pick Item)"),  "rep.stockitem"},
        {tr("Inventory Books"),tr("Godown / Location Summary"),        "rep.godowns"},
        {tr("Inventory Books"),tr("Batch & Expiry Report"),            "rep.batches"},
        {tr("Inventory Books"),tr("Sales Order Book"),                 "rep.orders"},
        {tr("Inventory Books"),tr("Purchase Order Book"),              "rep.porders"},
        {tr("Payroll"),        tr("Pay Sheet & Payslip PDF"),          "rep.paysheet"},
        {tr("Company"),        tr("Select Company (F3)"),              "company.select"},
        {tr("Company"),        tr("Create Company"),                   "company.create"},
        {tr("Company"),        tr("Backup Company (Alt+Y)"),           "company.backup"},
        {tr("Company"),        tr("Tally Connect / Import XML (Alt+O)"),"company.tally"},
        {tr("Company"),        tr("Company Features (F11)"),           "company.features"},
        {tr("Add-ons & Help"), tr("TDLs & Add-ons (Ctrl+Alt+T)"),      "company.tdl"},
    };

    if (session) {
        for (const core::Ledger& l : session->ledgers().list()) {
            core::Group g;
            session->groups().find(l.groupId, &g);
            m_entries.push_back({tr("Ledger Vouchers"),
                                 QString("%1  (%2)").arg(l.name, g.name),
                                 "ledger:" + l.id});
        }
        for (const core::StockItem& it : session->stockItems().list()) {
            m_entries.push_back({tr("Stock Item Vouchers"),
                                 QString("%1  [HSN: %2]").arg(it.name, it.hsn.isEmpty() ? "-" : it.hsn),
                                 "stockitem:" + it.id});
        }
    }
}

void GoToDialog::applyFilter(const QString& text) {
    const QString q = text.trimmed();
    m_list->clear();
    QString lastCat;
    int firstSelectable = -1;

    for (const Entry& e : m_entries) {
        if (!q.isEmpty() &&
            !e.label.contains(q, Qt::CaseInsensitive) &&
            !e.category.contains(q, Qt::CaseInsensitive)) {
            continue;
        }
        if (e.category != lastCat) {
            auto* hdr = new QListWidgetItem(e.category.toUpper());
            hdr->setFlags(Qt::NoItemFlags);
            m_list->addItem(hdr);
            lastCat = e.category;
        }
        auto* li = new QListWidgetItem("  " + e.label);
        li->setData(Qt::UserRole, e.actionId);
        m_list->addItem(li);
        if (firstSelectable < 0) firstSelectable = m_list->count() - 1;
    }

    if (firstSelectable >= 0) m_list->setCurrentRow(firstSelectable);
}

void GoToDialog::acceptCurrent() {
    QListWidgetItem* cur = m_list->currentItem();
    if (!cur) return;
    const QString act = cur->data(Qt::UserRole).toString();
    if (act.isEmpty()) return;
    m_selected = act;
    accept();
}

bool GoToDialog::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_search && ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(ev);
        if (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) {
            const int step = (ke->key() == Qt::Key_Down) ? 1 : -1;
            int row = m_list->currentRow() + step;
            while (row >= 0 && row < m_list->count()) {
                if (m_list->item(row)->flags() & Qt::ItemIsEnabled) {
                    m_list->setCurrentRow(row);
                    break;
                }
                row += step;
            }
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            acceptCurrent();
            return true;
        }
    }
    return QDialog::eventFilter(obj, ev);
}
