#include "ui/FeaturesDialog.h"
#include <QDate>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "core/GstExport.h"
#include "core/Models.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"

FeaturesDialog::FeaturesDialog(storage::CompanySession* session, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Company Features (F11)"));
    setMinimumWidth(520);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 12);
    v->setSpacing(10);

    auto* header = new QLabel(tr("Company Features  —  %1").arg(session->manifest().companyName));
    header->setObjectName("gatewayHeader");
    v->addWidget(header);

    auto* form = new QFormLayout;
    form->setContentsMargins(18, 8, 18, 4);
    form->setSpacing(8);

    const auto ledgers = session->ledgers().list();
    int gstLedgers = 0, tdsLedgers = 0;
    for (const core::Ledger& l : ledgers) {
        if (l.taxKind == "CGST" || l.taxKind == "SGST" || l.taxKind == "IGST") ++gstLedgers;
        else if (l.taxKind == "TDS") ++tdsLedgers;
    }

    const QDate pFrom = session->periodFrom.isValid()
        ? session->periodFrom : QDate(core::fyStartYear(QDate::currentDate()), 4, 1);
    const QDate pTo = session->periodTo.isValid()
        ? session->periodTo : QDate(core::fyStartYear(QDate::currentDate()) + 1, 3, 31);
    const QDate curDate = session->lastVoucherDate.isValid()
        ? session->lastVoucherDate : QDate::currentDate();
    const QStringList fys = session->financialYears();

    const core::CompanyProfile prof = session->profile();
    auto* gstinEdit = new QLineEdit(prof.gstin);
    gstinEdit->setPlaceholderText(tr("15-character Company GSTIN (e.g. 19AABCU9603R1ZM)"));
    auto* stateEdit = new QLineEdit(prof.stateName);
    stateEdit->setPlaceholderText(tr("e.g. West Bengal"));
    auto* addrEdit = new QLineEdit(prof.address);
    addrEdit->setPlaceholderText(tr("Registered office address (shown on Tax Invoice & e-Invoice)"));

    QObject::connect(gstinEdit, &QLineEdit::textChanged, this, [stateEdit](const QString& txt) {
        const QString sc = core::gstStateCodeFromGstin(txt);
        const QString sn = core::gstStateName(sc);
        if (!sn.isEmpty() && stateEdit->text().trimmed().isEmpty()) stateEdit->setText(sn);
    });

    form->addRow(tr("Company Name:"),      new QLabel(session->manifest().companyName));
    form->addRow(tr("Company GSTIN:"),     gstinEdit);
    form->addRow(tr("State:"),             stateEdit);
    form->addRow(tr("Address:"),           addrEdit);
    form->addRow(tr("Data Folder:"),       new QLabel(session->dir()));
    form->addRow(tr("Reporting Period:"),  new QLabel(QString("%1  to  %2")
        .arg(pFrom.toString("d-MMM-yyyy"), pTo.toString("d-MMM-yyyy"))));
    form->addRow(tr("Current Date:"),      new QLabel(curDate.toString("dddd, d-MMM-yyyy")));
    form->addRow(tr("Financial Years:"),   new QLabel(fys.isEmpty() ? tr("None yet") : fys.join(", ")));
    const int stockCount = session->stockItems().list().size();
    const int unitCount = session->units().list().size();
    const int godownCount = session->godowns().list().size();
    const int ccCount = session->costCentres().list().size();
    const int empCount = session->employees().list().size();
    form->addRow(tr("Encryption:"),        new QLabel(tr("AES-256 (SQLCipher) + SHA-256 Manifest")));
    form->addRow(tr("Inventory:"),         new QLabel(tr("Enabled (%1 items, %2 units, %3 godowns, Batch/Expiry)").arg(stockCount).arg(unitCount).arg(godownCount)));
    form->addRow(tr("GST & e-Invoice:"),   new QLabel(tr("Enabled (%1 duty ledgers, GSTR-1/2B/3B/9, e-Invoice QR & EWB)").arg(gstLedgers)));
    form->addRow(tr("Cost & Payroll:"),    new QLabel(tr("Enabled (%1 cost centres, %2 employees, Cheque Print)").arg(ccCount).arg(empCount)));
    form->addRow(tr("Bill-wise & BRS:"),   new QLabel(tr("Enabled (Outstandings + Bank Reconciliation)")));
    form->addRow(tr("TDS Accounting:"),    new QLabel(tdsLedgers > 0
        ? tr("Enabled (%1 TDS ledger(s))").arg(tdsLedgers)
        : tr("Ready (create a TDS ledger under Duties & Taxes)")));
    v->addLayout(form);

    auto* btns = new QDialogButtonBox;
    auto* saveBtn = btns->addButton(tr("Save GST Profile"), QDialogButtonBox::AcceptRole);
    auto* dateBtn = btns->addButton(tr("Change Date (F2)"), QDialogButtonBox::ActionRole);
    auto* perBtn  = btns->addButton(tr("Change Period (Alt+F2)"), QDialogButtonBox::ActionRole);
    auto* bakBtn  = btns->addButton(tr("Backup Company"), QDialogButtonBox::ActionRole);
    btns->addButton(QDialogButtonBox::Close);
    btns->setContentsMargins(18, 0, 18, 0);
    v->addWidget(btns);

    connect(saveBtn, &QPushButton::clicked, this, [this, session, gstinEdit, stateEdit, addrEdit] {
        const QString g = gstinEdit->text().trimmed().toUpper();
        if (!g.isEmpty() && !core::isValidGstin(g)) {
            QMessageBox::warning(this, tr("Company GSTIN"), tr("Enter a valid 15-character GSTIN."));
            gstinEdit->setFocus();
            return;
        }
        core::CompanyProfile np{g, stateEdit->text().trimmed(), addrEdit->text().trimmed()};
        QString err;
        if (!session->saveProfile(np, &err)) { QMessageBox::warning(this, tr("Save Features"), err); return; }
        accept();
    });
    connect(dateBtn, &QPushButton::clicked, this, [this] { m_action = ChangeDate; accept(); });
    connect(perBtn,  &QPushButton::clicked, this, [this] { m_action = ChangePeriod; accept(); });
    connect(bakBtn,  &QPushButton::clicked, this, [this] { m_action = Backup; accept(); });
    connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

ShortcutsHelpDialog::ShortcutsHelpDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("ZBooks Keyboard Shortcuts (F1)"));
    setMinimumSize(560, 440);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 10);
    v->setSpacing(8);

    auto* header = new QLabel(tr("TallyPrime Keyboard Shortcuts"));
    header->setObjectName("gatewayHeader");
    v->addWidget(header);

    struct Row { const char* key; const char* desc; };
    const Row rows[] = {
        {"Alt + G",       "Go To: jump to any report, ledger account, or voucher"},
        {"D  A  S / P",   "Gateway -> Display (D) -> Account Books (A) -> Sales (S) / Purchase (P) Register"},
        {"D  O  G",       "Gateway -> Display (D) -> Statutory (O) -> GST Reports (G -> 1/2/3/9/E)"},
        {"D  O  T / S / I","TDS (D O T)  |  Outstandings/Interest (D S O/I)  |  Inventory/Godowns (D I S/L/B)"},
        {"N / K / H",     "Gateway: Banking (N), Day Book (K), Chart of Accounts (H)"},
        {"F2 / Alt + F2", "Change Date (F2) or Period (Alt+F2)"},
        {"F3 / Alt + K",  "Company menu (Create, Select, Shut, Backup)"},
        {"Alt + Y / Z",   "Data Backup (Alt+Y)  |  Exchange / Online GST & Tally Sync (Alt+Z)"},
        {"F11",           "Company Features & GST/TDS/Payroll status"},
        {"F4 - F9",       "Contra (F4), Payment (F5), Receipt (F6), Journal (F7), Sales (F8), Purchase (F9)"},
        {"F10",           "Other Vouchers (Credit/Debit Note, Orders, Delivery/Receipt Note, Stock Jrnl)"},
        {"Alt + F5 / F6", "Debit Note (Alt+F5), Credit Note (Alt+F6)"},
        {"Ctrl + H / K",  "Change Mode (Ctrl+H)  |  Godown / Batch / Cost Centre Allocation (Ctrl+K)"},
        {"Ctrl + E",      "e-Invoice / e-Way Bill Details on Invoice"},
        {"F12",           "Configure Voucher options (Balances, Discount %, Ref No.)"},
        {"Alt + B",       "Bill-wise References (New Ref / Agst Ref)"},
        {"Alt + P",       "Print GST Tax Invoice PDF (with IRN QR) or Cheque PDF (Payment/Contra)"},
        {"Alt + O",       "Tally Connect (Live Port 9000 Sync & Tally XML Import)"},
        {"Ctrl + Alt + T","TDLs & Add-ons Manager (install/enable local .tdl extensions)"},
        {"Alt + C / I",   "Create Ledger (Alt+C) or Stock Item (Alt+I) on the fly"},
        {"Ctrl + A",      "Accept / Save current form or voucher"},
        {"Alt + D",       "Delete voucher or unused ledger (when altering)"},
        {"Alt + E",       "Export current report to PDF or CSV"},
        {"Enter",         "Next field / Drill down into group, ledger, or voucher"},
        {"Esc / Ctrl + Q","Go back one screen (Esc) or Quit ZBooks (Ctrl+Q)"},
    };

    auto* tbl = new QTableWidget(int(sizeof(rows) / sizeof(rows[0])), 2);
    tbl->setHorizontalHeaderLabels({tr("Shortcut"), tr("Action")});
    tbl->verticalHeader()->hide();
    tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tbl->setSelectionMode(QAbstractItemView::NoSelection);
    tbl->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tbl->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);

    int r = 0;
    for (const Row& row : rows) {
        auto* k = new QTableWidgetItem(QString::fromLatin1(row.key));
        QFont f = k->font();
        f.setBold(true);
        k->setFont(f);
        tbl->setItem(r, 0, k);
        tbl->setItem(r, 1, new QTableWidgetItem(tr(row.desc)));
        ++r;
    }
    v->addWidget(tbl, 1);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Close);
    box->setContentsMargins(12, 0, 12, 0);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(box);
}
