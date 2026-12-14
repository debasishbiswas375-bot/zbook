#include "ui/FeaturesDialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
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
    setWindowTitle(tr("Company Features Alteration (F11)"));
    setMinimumSize(760, 560);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 12);
    v->setSpacing(8);

    auto* header = new QLabel(tr("Company Features Alteration  —  %1").arg(session->manifest().companyName));
    header->setObjectName("gatewayHeader");
    v->addWidget(header);

    const core::CompanyProfile prof = session->profile();
    const QDate pFrom = session->periodFrom.isValid()
        ? session->periodFrom : QDate(core::fyStartYear(QDate::currentDate()), 4, 1);
    const QDate pTo = session->periodTo.isValid()
        ? session->periodTo : QDate(core::fyStartYear(QDate::currentDate()) + 1, 3, 31);

    auto* topToggleBar = new QHBoxLayout;
    topToggleBar->setContentsMargins(16, 2, 16, 2);
    auto* showMoreChk = new QCheckBox(tr("Show more features"));
    auto* showAllChk  = new QCheckBox(tr("Show all features"));
    showMoreChk->setChecked(true);
    showAllChk->setChecked(true);
    topToggleBar->addWidget(new QLabel(tr("Period: %1 to %2").arg(pFrom.toString("d-MMM-yy"), pTo.toString("d-MMM-yy"))));
    topToggleBar->addStretch(1);
    topToggleBar->addWidget(showMoreChk);
    topToggleBar->addSpacing(14);
    topToggleBar->addWidget(showAllChk);
    v->addLayout(topToggleBar);

    auto mkYesNo = [](bool val) {
        auto* cb = new QComboBox;
        cb->addItems({QObject::tr("Yes"), QObject::tr("No")});
        cb->setCurrentIndex(val ? 0 : 1);
        cb->setFixedWidth(78);
        return cb;
    };
    auto isYes = [](QComboBox* cb) { return cb->currentIndex() == 0; };

    auto* cols = new QHBoxLayout;
    cols->setContentsMargins(14, 2, 14, 2);
    cols->setSpacing(12);

    // ---- Left Column: Accounting & Inventory ----
    auto* leftCol = new QVBoxLayout;
    auto* accBox = new QGroupBox(tr("Accounting"));
    auto* accF = new QFormLayout(accBox);
    auto* cAcc   = mkYesNo(prof.featAccounts);
    auto* cBill  = mkYesNo(prof.featBillWise);
    auto* cCost  = mkYesNo(prof.featCostCentres);
    auto* cInt   = mkYesNo(prof.featInterest);
    accF->addRow(tr("Maintain Accounts"),               cAcc);
    accF->addRow(tr("Enable Bill-wise entry"),          cBill);
    accF->addRow(tr("Enable Cost Centres"),             cCost);
    accF->addRow(tr("Enable Interest Calculations"),    cInt);
    leftCol->addWidget(accBox);

    auto* invBox = new QGroupBox(tr("Inventory"));
    auto* invF = new QFormLayout(invBox);
    auto* cInv   = mkYesNo(prof.featInventory);
    auto* cAccIn = mkYesNo(prof.featIntegrateAccInv);
    auto* cGod   = mkYesNo(prof.featGodowns);
    auto* cBat   = mkYesNo(prof.featBatches);
    auto* cOrd   = mkYesNo(prof.featOrders);
    auto* cDisc  = mkYesNo(prof.featDiscountCol);
    invF->addRow(tr("Maintain Inventory"),                        cInv);
    invF->addRow(tr("Integrate Accounts with Inventory"),         cAccIn);
    invF->addRow(tr("Enable Multi-Godowns"),                      cGod);
    invF->addRow(tr("Enable Batches & Expiry Dates"),             cBat);
    invF->addRow(tr("Enable Order Processing (Sales/Purchase)"),  cOrd);
    invF->addRow(tr("Use Discount column in invoices"),           cDisc);
    leftCol->addWidget(invBox);
    leftCol->addStretch(1);
    cols->addLayout(leftCol, 1);

    // ---- Right Column: Taxation & Payroll ----
    auto* rightCol = new QVBoxLayout;
    auto* taxBox = new QGroupBox(tr("Taxation"));
    auto* taxF = new QFormLayout(taxBox);
    auto* cGst     = mkYesNo(prof.featGst);
    auto* regCombo = new QComboBox;
    regCombo->addItems({tr("Regular"), tr("Composition")});
    if (prof.gstRegType.compare("Composition", Qt::CaseInsensitive) == 0) regCombo->setCurrentIndex(1);
    auto* gstinEdit = new QLineEdit(prof.gstin);
    gstinEdit->setPlaceholderText(tr("15-char Company GSTIN"));
    auto* stateEdit = new QLineEdit(prof.stateName);
    stateEdit->setPlaceholderText(tr("State name"));
    auto* addrEdit = new QLineEdit(prof.address);
    addrEdit->setPlaceholderText(tr("Registered office address"));
    auto* pinEdit  = new QLineEdit(prof.pincode);
    pinEdit->setPlaceholderText(tr("6-digit Pincode"));
    pinEdit->setMaxLength(6);
    auto* cEinv = mkYesNo(prof.featEinvoice);
    auto* cEwb  = mkYesNo(prof.featEwb);
    auto* cTds  = mkYesNo(prof.featTds);

    QObject::connect(gstinEdit, &QLineEdit::textChanged, this, [stateEdit](const QString& txt) {
        const QString sc = core::gstStateCodeFromGstin(txt);
        const QString sn = core::gstStateName(sc);
        if (!sn.isEmpty() && stateEdit->text().trimmed().isEmpty()) stateEdit->setText(sn);
    });

    taxF->addRow(tr("Enable Goods and Services Tax (GST)"), cGst);
    taxF->addRow(tr("Registration Type"),                  regCombo);
    taxF->addRow(tr("GSTIN / UIN"),                        gstinEdit);
    taxF->addRow(tr("State"),                              stateEdit);
    taxF->addRow(tr("Address"),                            addrEdit);
    taxF->addRow(tr("Pincode"),                            pinEdit);
    taxF->addRow(tr("e-Invoice applicable"),               cEinv);
    taxF->addRow(tr("e-Way Bill applicable"),              cEwb);
    taxF->addRow(tr("Enable Tax Deducted at Source (TDS)"),cTds);
    rightCol->addWidget(taxBox);

    auto* payBox = new QGroupBox(tr("Payroll & Status"));
    auto* payF = new QFormLayout(payBox);
    auto* cPay = mkYesNo(prof.featPayroll);
    payF->addRow(tr("Maintain Payroll"), cPay);
    payF->addRow(tr("Data Path"),        new QLabel(session->dir()));
    payF->addRow(tr("Encryption"),       new QLabel(tr("AES-256 (SQLCipher)")));
    rightCol->addWidget(payBox);
    rightCol->addStretch(1);
    cols->addLayout(rightCol, 1);
    v->addLayout(cols, 1);

    auto syncMoreVisibility = [=]() {
        const bool more = showMoreChk->isChecked() || showAllChk->isChecked();
        const bool all  = showAllChk->isChecked();
        accF->setRowVisible(cCost, more);
        accF->setRowVisible(cInt, all);
        invF->setRowVisible(cGod, more);
        invF->setRowVisible(cBat, all);
        invF->setRowVisible(cOrd, more);
        invF->setRowVisible(cDisc, all);
        taxF->setRowVisible(cEinv, more);
        taxF->setRowVisible(cEwb, more);
        taxF->setRowVisible(cTds, more);
        payBox->setVisible(all);
    };
    connect(showMoreChk, &QCheckBox::toggled, this, syncMoreVisibility);
    connect(showAllChk,  &QCheckBox::toggled, this, syncMoreVisibility);

    auto* btns = new QDialogButtonBox;
    auto* saveBtn = btns->addButton(tr("Accept (Save F11)"), QDialogButtonBox::AcceptRole);
    auto* dateBtn = btns->addButton(tr("Change Date (F2)"), QDialogButtonBox::ActionRole);
    auto* perBtn  = btns->addButton(tr("Change Period (Alt+F2)"), QDialogButtonBox::ActionRole);
    auto* bakBtn  = btns->addButton(tr("Backup Company"), QDialogButtonBox::ActionRole);
    btns->addButton(QDialogButtonBox::Close);
    btns->setContentsMargins(16, 0, 16, 0);
    v->addWidget(btns);

    connect(saveBtn, &QPushButton::clicked, this, [=] {
        const QString g = gstinEdit->text().trimmed().toUpper();
        if (!g.isEmpty() && !core::isValidGstin(g)) {
            QMessageBox::warning(this, tr("Company GSTIN"), tr("Enter a valid 15-character GSTIN."));
            gstinEdit->setFocus();
            return;
        }
        core::CompanyProfile np = session->profile(); // preserve GSP & F12 settings!
        np.gstin = g;
        np.stateName = stateEdit->text().trimmed();
        np.address = addrEdit->text().trimmed();
        np.pincode = pinEdit->text().trimmed();
        np.featAccounts = isYes(cAcc);
        np.featBillWise = isYes(cBill);
        np.featCostCentres = isYes(cCost);
        np.featInterest = isYes(cInt);
        np.featInventory = isYes(cInv);
        np.featIntegrateAccInv = isYes(cAccIn);
        np.featGodowns = isYes(cGod);
        np.featBatches = isYes(cBat);
        np.featOrders = isYes(cOrd);
        np.featDiscountCol = isYes(cDisc);
        np.featGst = isYes(cGst);
        np.gstRegType = (regCombo->currentIndex() == 1) ? QStringLiteral("Composition") : QStringLiteral("Regular");
        np.featEinvoice = isYes(cEinv);
        np.featEwb = isYes(cEwb);
        np.featTds = isYes(cTds);
        np.featPayroll = isYes(cPay);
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
