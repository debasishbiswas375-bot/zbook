#include "ui/FeaturesDialog.h"
#include <QDate>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "core/Models.h"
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

    form->addRow(tr("Company Name:"),      new QLabel(session->manifest().companyName));
    form->addRow(tr("Data Folder:"),       new QLabel(session->dir()));
    form->addRow(tr("Reporting Period:"),  new QLabel(QString("%1  to  %2")
        .arg(pFrom.toString("d-MMM-yyyy"), pTo.toString("d-MMM-yyyy"))));
    form->addRow(tr("Current Date:"),      new QLabel(curDate.toString("dddd, d-MMM-yyyy")));
    form->addRow(tr("Financial Years:"),   new QLabel(fys.isEmpty() ? tr("None yet") : fys.join(", ")));
    const int stockCount = session->stockItems().list().size();
    const int unitCount = session->units().list().size();
    form->addRow(tr("Encryption:"),        new QLabel(tr("AES-256 (SQLCipher) + SHA-256 Manifest")));
    form->addRow(tr("Inventory:"),         new QLabel(tr("Enabled (%1 stock items, %2 units)").arg(stockCount).arg(unitCount)));
    form->addRow(tr("GST Accounting:"),    new QLabel(tr("Enabled (%1 duty ledgers, GSTR-1 / 3B / HSN)").arg(gstLedgers)));
    form->addRow(tr("Bill-wise & BRS:"),   new QLabel(tr("Enabled (Outstandings + Bank Reconciliation)")));
    form->addRow(tr("TDS Accounting:"),    new QLabel(tdsLedgers > 0
        ? tr("Enabled (%1 TDS ledger(s))").arg(tdsLedgers)
        : tr("Ready (create a TDS ledger under Duties & Taxes)")));
    v->addLayout(form);

    auto* btns = new QDialogButtonBox;
    auto* dateBtn = btns->addButton(tr("Change Date (F2)"), QDialogButtonBox::ActionRole);
    auto* perBtn  = btns->addButton(tr("Change Period (Alt+F2)"), QDialogButtonBox::ActionRole);
    auto* bakBtn  = btns->addButton(tr("Backup Company"), QDialogButtonBox::ActionRole);
    btns->addButton(QDialogButtonBox::Close);
    btns->setContentsMargins(18, 0, 18, 0);
    v->addWidget(btns);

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
        {"F2",            "Change Date (Gateway / Voucher) or Period (Reports)"},
        {"Alt + F2",      "Change Reporting Period globally"},
        {"F3 / Alt + K",  "Company menu (Create, Select, Shut, Backup)"},
        {"Alt + Y",       "Backup encrypted company folder"},
        {"F11",           "Company Features & GST/TDS status"},
        {"F4 - F9",       "Contra (F4), Payment (F5), Receipt (F6), Journal (F7), Sales (F8), Purchase (F9)"},
        {"Alt + F5 / F6", "Debit Note (Alt+F5), Credit Note (Alt+F6)"},
        {"Ctrl + H",      "Toggle Item Invoice / Accounting Invoice mode"},
        {"Alt + B",       "Bill-wise References (New Ref / Agst Ref)"},
        {"Alt + P",       "Print GST Tax Invoice / Note to PDF"},
        {"Alt + C / I",   "Create Ledger (Alt+C) or Stock Item (Alt+I) on the fly"},
        {"Ctrl + A",      "Accept / Save current form or voucher"},
        {"Alt + D",       "Delete voucher or unused ledger (when altering)"},
        {"Alt + E",       "Export current report to PDF or CSV"},
        {"Enter",         "Next field / Drill down into group, ledger, or voucher"},
        {"Esc",           "Go back one screen (or Quit on Gateway)"},
        {"Ctrl + Q",      "Quit ZBooks"},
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
