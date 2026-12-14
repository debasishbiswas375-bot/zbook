#include "ui/VoucherScreen.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QStringListModel>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "core/GstExport.h"
#include "core/Money.h"
#include "core/Reports.h"
#include "core/Tax.h"
#include "core/TdlEngine.h"
#include "core/VoucherRules.h"
#include "storage/CompanySession.h"
#include "ui/CreateLedgerScreen.h"
#include "ui/GstOnlineDialog.h"
#include "ui/InvoicePrint.h"
#include "ui/StockMasterScreens.h"
#include "ui/TdlDialog.h"

namespace {
const char* kRole = "zRole";
const char* kRowIdx = "zRow";
enum Role {
    RSide = 0, RLedger = 1, RAmount = 2,
    RDate = 10, RNarration = 11, RSupply = 12, RRefNo = 13,
    RItemParty = 20, RItemAccount = 21, RItemName = 22, RItemQty = 23, RItemRate = 24, RItemDisc = 25, RItemAmount = 26,
    RItemExtraLedger = 27, RItemExtraAmount = 28
};

QString detectGstKind(const core::Ledger* l) {
    if (!l) return {};
    if (!l->taxKind.isEmpty()) return l->taxKind;
    QString c = l->name;
    c.remove(' ');
    if (c.contains("CGST", Qt::CaseInsensitive)) return QStringLiteral("CGST");
    if (c.contains("SGST", Qt::CaseInsensitive)) return QStringLiteral("SGST");
    if (c.contains("IGST", Qt::CaseInsensitive)) return QStringLiteral("IGST");
    return {};
}

bool isRoundOffLedger(const core::Ledger* l) {
    if (!l) return false;
    QString c = l->name;
    c.remove(' ');
    return c.contains("round", Qt::CaseInsensitive);
}

int extractPercentBpFromName(const QString& name) {
    static const QRegularExpression re(QStringLiteral("(\\d{1,2}(?:\\.\\d{1,2})?)\\s*%"));
    const auto m = re.match(name);
    if (!m.hasMatch()) return 0;
    int bp = 0;
    return core::parseRatePercent(m.captured(1), &bp) ? bp : 0;
}

int snapGstSlabBp(int obsBp) {
    static const int kSlabs[] = {25, 100, 300, 500, 1200, 1800, 2800};
    int best = 0, bestDiff = 25;
    for (int s : kSlabs) {
        const int d = qAbs(obsBp - s);
        if (d <= bestDiff) { bestDiff = d; best = s; }
    }
    return best;
}

bool parseSignedRupeesOrPercent(const QString& text, core::Paise baseSubtotal, core::Paise* out) {
    QString t = text.trimmed();
    if (t.isEmpty()) return false;
    bool neg = false;
    if (t.startsWith('-')) { neg = true; t = t.mid(1).trimmed(); }
    else if (t.startsWith('+')) { t = t.mid(1).trimmed(); }

    if (t.endsWith('%')) {
        int rateBp = 0;
        if (!core::parseRatePercent(t.left(t.size() - 1).trimmed(), &rateBp)) return false;
        core::Paise p = core::divRoundHalfUp(baseSubtotal * rateBp, 10000);
        *out = neg ? -p : p;
        return true;
    }
    core::Paise absP = 0;
    if (!core::parseRupees(t, &absP)) return false;
    *out = neg ? -absP : absP;
    return true;
}
} // namespace

VoucherScreen::VoucherScreen(storage::CompanySession* session, const QString& type, QWidget* parent)
    : Screen(parent), m_session(session), m_type(type) {
    m_curDate = m_session->lastVoucherDate.isValid() ? m_session->lastVoucherDate : QDate::currentDate();
    buildUi();
    loadMasters();
    loadConfigFromProfile();
    if (isInvoiceType()) {
        m_mode = m_stockItems.isEmpty() ? InvoiceMode::AccountingInvoice : InvoiceMode::ItemInvoice;
    } else if (isOrderOrInvType()) {
        m_mode = InvoiceMode::ItemInvoice;
    } else {
        m_mode = InvoiceMode::AsVoucher;
    }
    clearForm();

    auto bindVchKey = [this](const char* seq, const char* type) {
        auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(seq)), this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, [this, type] { setType(QString::fromLatin1(type)); });
    };
    bindVchKey("Alt+F5",  "DebitNote");
    bindVchKey("Alt+F6",  "CreditNote");
    bindVchKey("Ctrl+F8", "SalesOrder");
    bindVchKey("Ctrl+F9", "PurchaseOrder");
    bindVchKey("Alt+F8",  "DeliveryNote");
    bindVchKey("Alt+F9",  "ReceiptNote");
    bindVchKey("Alt+F7",  "StockJournal");
    bindVchKey("Ctrl+F7", "PhysicalStock");
}

VoucherScreen::VoucherScreen(storage::CompanySession* session, const core::Voucher& v, QWidget* parent)
    : Screen(parent), m_session(session), m_type(v.type) {
    m_editing = true;
    m_editId = v.id;
    m_origDate = v.date;
    m_number = v.number;
    m_curDate = v.date;
    m_pendingBills = v.bills;
    m_costAllocs = v.costs;
    m_placeOfSupply = v.placeOfSupply;
    m_irn = v.irn;
    m_ackNo = v.ackNo;
    m_ackDate = v.ackDate;
    m_ewbNo = v.ewbNo;
    m_ewbDate = v.ewbDate;
    m_vehicleNo = v.vehicleNo;
    m_transporter = v.transporter;
    m_distanceKm = v.distanceKm;
    m_subSupplyType = v.subSupplyType;
    m_transMode = v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode;
    m_vehicleType = v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType;
    m_transporterId = v.transporterId;
    m_transDocNo = v.transDocNo;
    m_transDocDate = v.transDocDate;
    m_ewbValidUpto = v.ewbValidUpto;
    m_fromPincode = v.fromPincode;
    m_toPincode = v.toPincode;
    m_signedQrCode = v.signedQrCode;
    m_einvStatus = v.einvStatus;
    m_ewbStatus = v.ewbStatus;
    m_isReverseCharge = v.isReverseCharge;
    m_itcEligibility = v.itcEligibility.isEmpty() ? QStringLiteral("Eligible") : v.itcEligibility;
    m_itcClaimPeriod = v.itcClaimPeriod;
    m_lastSaved = v;
    m_hasLastSaved = true;
    if (isInvoiceType()) {
        m_mode = v.items.isEmpty() ? InvoiceMode::AccountingInvoice : InvoiceMode::ItemInvoice;
    } else if (isOrderOrInvType()) {
        m_mode = InvoiceMode::ItemInvoice;
    } else {
        m_mode = InvoiceMode::AsVoucher;
    }
    buildUi();
    loadMasters();
    loadConfigFromProfile();
    clearForm();
    populate(v);
}

QString VoucherScreen::title() const {
    return m_editing ? tr("Accounting Voucher Alteration (%1)").arg(m_type)
                     : tr("Accounting Voucher Creation (%1)").arg(m_type);
}

void VoucherScreen::buildUi() {
    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* box = new QFrame;
    box->setObjectName("voucherFormBox");
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // ---- TallyPrime Voucher Top Ribbon ----
    auto* ribbon = new QWidget;
    ribbon->setObjectName("voucherRibbon");
    auto* rh = new QHBoxLayout(ribbon);
    rh->setContentsMargins(12, 6, 16, 6);
    m_badge = new QLabel;
    m_badge->setObjectName("voucherBadge");
    m_vchNoLabel = new QLabel;
    m_vchNoLabel->setStyleSheet("font-weight:700; padding-left:8px;");
    rh->addWidget(m_badge);
    rh->addWidget(m_vchNoLabel);
    rh->addStretch(1);

    rh->addWidget(new QLabel(tr("Date:")));
    m_date = new QLineEdit;
    m_date->setFixedWidth(105);
    m_weekday = new QLabel;
    rh->addWidget(m_date);
    rh->addWidget(m_weekday);
    v->addWidget(ribbon);

    // ---- Invoice Reference & Supply Row ----
    auto* top = new QHBoxLayout;
    top->setContentsMargins(16, 6, 16, 4);
    m_refLabel = new QLabel(tr("Supplier Inv / Ref No.:"));
    m_refNo = new QLineEdit;
    m_refNo->setFixedWidth(160);
    m_refNo->setPlaceholderText(tr("optional"));
    top->addWidget(m_refLabel);
    top->addWidget(m_refNo);
    top->addStretch(1);

    m_supplyLabel = new QLabel(tr("Supply Type:"));
    m_supply = new QComboBox;
    m_supply->addItems({tr("Within state (CGST + SGST)"), tr("Other state (IGST)")});
    top->addWidget(m_supplyLabel);
    top->addWidget(m_supply);
    v->addLayout(top);

    // ---- Party & Sales/Purchase Account Header (for Item Invoice & Accounting Invoice) ----
    m_itemHeaderHost = new QWidget;
    auto* ih = new QGridLayout(m_itemHeaderHost);
    ih->setContentsMargins(16, 4, 16, 6);
    ih->setVerticalSpacing(2);
    ih->setColumnMinimumWidth(0, 145);
    ih->setColumnStretch(1, 0);
    ih->setColumnStretch(2, 1);

    m_itemParty = new QLineEdit;
    m_itemParty->setMinimumWidth(280);
    m_itemParty->setMaximumWidth(420);
    m_itemPartyModel = new QStringListModel(m_itemParty);
    m_partyBalLabel = new QLabel(tr("Current balance :"));
    m_partyBalLabel->setObjectName("voucherBalanceHint");

    m_itemAcctLabel = new QLabel(tr("Sales ledger"));
    m_itemAccount = new QLineEdit;
    m_itemAccount->setMinimumWidth(280);
    m_itemAccount->setMaximumWidth(420);
    m_itemAccountModel = new QStringListModel(m_itemAccount);
    m_acctBalLabel = new QLabel(tr("Current balance :"));
    m_acctBalLabel->setObjectName("voucherBalanceHint");

    ih->addWidget(new QLabel(tr("Party A/c name  :")), 0, 0);
    ih->addWidget(m_itemParty, 0, 1);
    ih->addWidget(m_partyBalLabel, 1, 1);
    ih->addWidget(m_itemAcctLabel, 2, 0);
    ih->addWidget(m_itemAccount, 2, 1);
    ih->addWidget(m_acctBalLabel, 3, 1);
    v->addWidget(m_itemHeaderHost);

    auto* rule = new QFrame;
    rule->setObjectName("voucherRule");
    rule->setFrameShape(QFrame::HLine);
    v->addWidget(rule);

    // ---- Item Invoice Grid ----
    m_itemGridHost = new QWidget;
    m_itemGrid = new QGridLayout(m_itemGridHost);
    m_itemGrid->setContentsMargins(16, 6, 16, 6);
    m_itemGrid->setSpacing(6);
    m_itemGrid->setColumnStretch(0, 1);
    m_itemGrid->setColumnMinimumWidth(1, 90);
    m_itemGrid->setColumnMinimumWidth(2, 105);
    m_itemGrid->setColumnMinimumWidth(3, 55);
    m_itemGrid->setColumnMinimumWidth(4, 65);
    m_itemGrid->setColumnMinimumWidth(5, 130);
    auto* ih0 = new QLabel(tr("Name of Item")); ih0->setStyleSheet("font-weight:700;"); m_itemGrid->addWidget(ih0, 0, 0);
    auto* qh  = new QLabel(tr("Quantity"));     qh->setAlignment(Qt::AlignRight); qh->setStyleSheet("font-weight:700;"); m_itemGrid->addWidget(qh, 0, 1);
    auto* rh2 = new QLabel(tr("Rate"));         rh2->setAlignment(Qt::AlignRight); rh2->setStyleSheet("font-weight:700;"); m_itemGrid->addWidget(rh2, 0, 2);
    auto* ph  = new QLabel(tr("per"));          ph->setAlignment(Qt::AlignCenter); ph->setStyleSheet("font-weight:700;"); m_itemGrid->addWidget(ph, 0, 3);
    m_discHead = new QLabel(tr("Disc %"));      m_discHead->setAlignment(Qt::AlignRight); m_discHead->setStyleSheet("font-weight:700;"); m_itemGrid->addWidget(m_discHead, 0, 4);
    auto* ah  = new QLabel(tr("Amount"));       ah->setAlignment(Qt::AlignRight); ah->setStyleSheet("font-weight:700;"); m_itemGrid->addWidget(ah, 0, 5);
    v->addWidget(m_itemGridHost);

    // ---- TallyPrime Item Invoice Tax / Additional Ledger / Round Off Rows ----
    m_itemExtraModel = new QStringListModel(this);
    m_itemLedgerHost = new QWidget;
    m_itemLedgerGrid = new QGridLayout(m_itemLedgerHost);
    m_itemLedgerGrid->setContentsMargins(16, 4, 16, 4);
    m_itemLedgerGrid->setVerticalSpacing(4);
    m_itemLedgerGrid->setColumnStretch(0, 1);
    m_itemLedgerGrid->setColumnMinimumWidth(1, 130);
    v->addWidget(m_itemLedgerHost);

    // ---- Accounting / As-Voucher Grid ----
    m_gridHost = new QWidget;
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(16, 6, 16, 6);
    m_grid->setSpacing(6);
    m_grid->setColumnStretch(1, 1);
    m_grid->setColumnMinimumWidth(0, 75);
    m_grid->setColumnMinimumWidth(2, 170);
    auto* gh0 = new QLabel(tr("Dr / Cr"));     gh0->setStyleSheet("font-weight:700;"); m_grid->addWidget(gh0, 0, 0);
    auto* gh1 = new QLabel(tr("Particulars")); gh1->setStyleSheet("font-weight:700;"); m_grid->addWidget(gh1, 0, 1);
    auto* amtHead = new QLabel(tr("Amount"));
    amtHead->setAlignment(Qt::AlignRight);
    amtHead->setStyleSheet("font-weight:700;");
    m_grid->addWidget(amtHead, 0, 2);
    v->addWidget(m_gridHost);

    v->addStretch(1);

    // ---- Inline GST Tax Breakup Box + Narration pinned cleanly near bottom (TallyPrime style) ----
    m_taxBox = new QWidget;
    m_taxBox->setObjectName("voucherTaxBox");
    auto* txv = new QHBoxLayout(m_taxBox);
    txv->setContentsMargins(16, 4, 16, 4);
    m_taxDetails = new QLabel;
    m_taxDetails->setAlignment(Qt::AlignRight);
    txv->addStretch(1);
    txv->addWidget(m_taxDetails);
    v->addWidget(m_taxBox);

    m_totals = new QLabel;
    m_totals->setObjectName("voucherTotals");
    m_totals->setAlignment(Qt::AlignRight);
    m_totals->setContentsMargins(16, 4, 16, 4);
    v->addWidget(m_totals);

    m_narHost = new QWidget;
    auto* nl = new QFormLayout(m_narHost);
    nl->setContentsMargins(16, 4, 16, 6);
    m_narration = new QLineEdit;
    nl->addRow(tr("Narration :"), m_narration);
    v->addWidget(m_narHost);

    m_status = new QLabel;
    m_status->setContentsMargins(16, 2, 16, 4);
    v->addWidget(m_status);

    // ---- TallyPrime Bottom Shortcut Bar (Q: Quit | A: Accept | D: Delete | C: Clear) ----
    auto* botBar = new QWidget;
    botBar->setObjectName("voucherBottomBar");
    auto* bh = new QHBoxLayout(botBar);
    bh->setContentsMargins(8, 3, 8, 3);
    bh->setSpacing(6);
    auto mkBot = [&](const QString& txt) {
        auto* btn = new QPushButton(txt);
        btn->setObjectName("voucherBotBtn");
        btn->setFocusPolicy(Qt::NoFocus);
        bh->addWidget(btn);
        return btn;
    };
    auto* botQuit = mkBot(tr("Q: Quit"));
    bh->addStretch(1);
    auto* botAccept = mkBot(tr("A: Accept"));
    m_botDelBtn = mkBot(tr("D: Delete"));
    m_botDelBtn->setEnabled(m_editing);
    auto* botClr = mkBot(tr("X: Cancel / Clear"));
    v->addWidget(botBar);

    connect(botQuit,   &QPushButton::clicked, this, [this] { emit closeRequested(); });
    connect(botAccept, &QPushButton::clicked, this, &VoucherScreen::accept);
    connect(m_botDelBtn, &QPushButton::clicked, this, &VoucherScreen::deleteVoucher);
    connect(botClr,    &QPushButton::clicked, this, [this] { if (!m_editing) clearForm(); else emit closeRequested(); });

    // ---- TallyPrime Right-Side Live List of Ledger Accounts / Stock Items Panel ----
    m_sidePanel = new QFrame;
    m_sidePanel->setObjectName("voucherSidePanel");
    m_sidePanel->setFixedWidth(235);
    auto* sv = new QVBoxLayout(m_sidePanel);
    sv->setContentsMargins(0, 0, 0, 0);
    sv->setSpacing(0);
    m_sideTitle = new QLabel(tr("List of Ledger Accounts"));
    m_sideTitle->setObjectName("gatewayHeader");
    sv->addWidget(m_sideTitle);
    m_sideList = new QListWidget;
    m_sideList->setFrameShape(QFrame::NoFrame);
    m_sideList->setFocusPolicy(Qt::NoFocus);
    sv->addWidget(m_sideList, 1);
    m_sidePanel->setVisible(false);

    outer->addWidget(box, 1);
    outer->addWidget(m_sidePanel);

    m_date->setProperty(kRole, RDate);
    m_refNo->setProperty(kRole, RRefNo);
    m_supply->setProperty(kRole, RSupply);
    m_itemParty->setProperty(kRole, RItemParty);
    m_itemAccount->setProperty(kRole, RItemAccount);
    m_narration->setProperty(kRole, RNarration);

    for (QWidget* w : {static_cast<QWidget*>(m_date), static_cast<QWidget*>(m_refNo),
                       static_cast<QWidget*>(m_supply), static_cast<QWidget*>(m_itemParty),
                       static_cast<QWidget*>(m_itemAccount), static_cast<QWidget*>(m_narration)}) {
        w->installEventFilter(this);
    }
    connect(m_supply, &QComboBox::currentIndexChanged, this, [this] { recalcAutoExtraLedgers(); });
    connect(m_itemParty, &QLineEdit::textChanged, this, [this] {
        refreshLiveBalances();
        if (m_lastFocus == m_itemParty) refreshSidePanel(m_itemParty);
    });
    connect(m_itemAccount, &QLineEdit::textChanged, this, [this] {
        refreshLiveBalances();
        recalcAutoExtraLedgers();
        if (m_lastFocus == m_itemAccount) refreshSidePanel(m_itemAccount);
    });
    connect(m_sideList, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
        if (!it) return;
        const QString data = it->data(Qt::UserRole).toString();
        if (data == "__END__") {
            finishExtraLedgers();
            return;
        }
        if (data == "__CREATE__") {
            if (m_sideIsStock) emit openScreen(new StockItemScreen(m_session));
            else               emit openScreen(new CreateLedgerScreen(m_session));
            return;
        }
        if (m_sideTargetEdit) {
            m_sideTargetEdit->setText(it->text());
            m_sideTargetEdit->setFocus();
            handleEnter(m_sideTargetEdit);
        }
    });
}

// ---------------------------------------------------------------- chrome
QList<ButtonSpec> VoucherScreen::buttons() {
    QList<ButtonSpec> b;
    auto typeBtn = [this](const char* key, const QString& label, const char* type) {
        const bool active = (!m_editing && m_type != QLatin1String(type));
        return ButtonSpec{QString::fromLatin1(key), label, QKeySequence(QString::fromLatin1(key)),
                          [this, type] { setType(QString::fromLatin1(type)); }, true, active};
    };
    b << ButtonSpec{"F2", tr("Date"), QKeySequence("F2"), [this] { m_date->setFocus(); m_date->selectAll(); }}
      << typeBtn("F4",  tr("Contra"),   "Contra")
      << typeBtn("F5",  tr("Payment"),  "Payment")
      << typeBtn("F6",  tr("Receipt"),  "Receipt")
      << typeBtn("F7",  tr("Journal"),  "Journal")
      << typeBtn("F8",  tr("Sales"),    "Sales")
      << typeBtn("F9",  tr("Purchase"), "Purchase")
      << ButtonSpec{"F10", tr("Other Vouchers"), QKeySequence("F10"), [this] { openOtherVouchers(); }, true, !m_editing};

    b[1].separatorBefore = true;
    b.push_back(ButtonSpec{"Ctrl+H", tr("Change Mode"), QKeySequence("Ctrl+H"), [this] { openChangeMode(); },
                           true, isInvoiceType(), true});
    b.push_back(ButtonSpec{"Ctrl+E", tr("e-Inv / EWB"),  QKeySequence("Ctrl+E"), [this] { editEInvoiceDetails(); },
                           true, isInvoiceType()});
    b.push_back(ButtonSpec{"Ctrl+K", tr("Godown / Cost"), QKeySequence("Ctrl+K"), [this] { editGodownBatchOrCost(); },
                           true, true});
    const bool allowBills = (isInvoiceType() || m_type == "Payment" || m_type == "Receipt");
    b.push_back(ButtonSpec{"Alt+B", tr("Bill Ref"), QKeySequence("Alt+B"), [this] { editBillAllocations(); },
                           true, allowBills});
    b.push_back(ButtonSpec{"Alt+C", tr("Create Ledger"), QKeySequence("Alt+C"),
                           [this] { emit openScreen(new CreateLedgerScreen(m_session)); },
                           true, !isOrderOrInvType()});
    b.push_back(ButtonSpec{"Alt+I", tr("Create Item"), QKeySequence("Alt+I"),
                           [this] { emit openScreen(new StockItemScreen(m_session)); },
                           true, usesItemGrid()});

    const auto addons = core::loadTdlRegistry(TdlDialog::registryPath(m_session));
    bool firstTdl = true;
    for (const core::TdlAddon& a : addons) {
        if (!a.enabled) continue;
        for (const core::TdlButtonItem& bi : a.buttons) {
            if (bi.targetForm != "Voucher") continue;
            b.push_back(ButtonSpec{bi.keyLabel, bi.title, QKeySequence(bi.keyLabel),
                                   [this, act = bi.actionId] { emit actionRequested(act); },
                                   true, true, firstTdl});
            firstTdl = false;
        }
    }

    const bool printable = (isInvoiceType() || m_type == "Payment" || m_type == "Contra") && (m_editing || m_hasLastSaved);
    const QString printLbl = (m_type == "Payment" || m_type == "Contra") ? tr("Print Cheque") : tr("Print PDF");
    b.push_back(ButtonSpec{"Alt+P", printLbl, QKeySequence(), [this] { printCurrentOrLast(); },
                           true, printable, true});
    b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { deleteVoucher(); },
                           true, m_editing});
    b.push_back(ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); },
                           true, true});

    b.push_back(ButtonSpec{"F12", tr("Configure"), QKeySequence("F12"), [this] { openConfigure(); },
                           true, true, false, true});
    return b;
}

void VoucherScreen::onShown() {
    loadMasters();
    loadConfigFromProfile();
    updateModeUi();
    for (Row& r : m_rows) updateCompleter(r);
    updateItemCompleters();
    refreshLiveBalances();
    if (m_lastFocus) m_lastFocus->setFocus();
    else if (!m_editing && m_skipDate) {
        if (usesItemGrid() && isInvoiceType()) m_itemParty->setFocus();
        else if (usesItemGrid() && !m_itemRows.isEmpty()) m_itemRows[0].item->setFocus();
        else if (!m_rows.isEmpty()) focusRowStart(0);
    } else { m_date->setFocus(); m_date->selectAll(); }
}

bool VoucherScreen::confirmClose() {
    if (m_closing || !dirty()) return true;
    return QMessageBox::question(this, tr("Voucher"), tr("Discard this voucher?"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

// ---------------------------------------------------------------- state
void VoucherScreen::loadConfigFromProfile() {
    if (!m_session) return;
    const core::CompanyProfile p = m_session->profile();
    m_showBalances  = p.cfgShowBalances;
    m_showDiscount  = p.cfgShowDiscount && p.featDiscountCol;
    m_showRef       = p.cfgShowRef;
    m_showSupply    = p.cfgShowSupply;
    m_showNarration = p.cfgShowNarration;
    m_skipDate      = p.cfgSkipDate;
    m_showSideList  = p.cfgShowSideList;
    m_warnNegCash   = p.cfgWarnNegCash;
    m_autoGst       = p.cfgAutoGst && p.featGst;
}

void VoucherScreen::loadMasters() {
    m_ledgers = m_session->ledgers().list();
    m_stockItems = m_session->stockItems().list();
    m_units = m_session->units().list();
    const int y = core::fyStartYear(m_curDate.isValid() ? m_curDate : QDate::currentDate());
    const QDate pFrom = m_session->periodFrom.isValid() ? m_session->periodFrom : QDate(y, 4, 1);
    const QDate pTo   = m_session->periodTo.isValid() ? m_session->periodTo : QDate(y + 1, 3, 31);
    m_booksSnapshot = core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(),
                                        pFrom, pTo, &m_session->stockGroups(), &m_session->units(), &m_session->stockItems(),
                                        &m_session->godowns(), &m_session->costCentres());

    // Infer standard GST slabs from past saved/Tally-synced invoices when stock/sales masters have 0% rate
    m_inferredItemGstBp.clear();
    m_inferredAccountGstBp.clear();
    QHash<QString, const core::Ledger*> ledMap;
    for (const core::Ledger& l : m_ledgers) ledMap.insert(l.id, &l);
    const QVector<core::Voucher> hist = m_session->vouchers().findByDateRange(pFrom, pTo);
    for (const core::Voucher& v : hist) {
        if (v.items.isEmpty()) continue;
        core::Paise sub = 0, gstSum = 0;
        for (const core::InventoryEntry& ie : v.items) sub += ie.amount;
        if (sub <= 0) continue;
        QString acctId;
        for (const core::VoucherEntry& e : v.entries) {
            const core::Ledger* l = ledMap.value(e.ledgerId, nullptr);
            if (!l) continue;
            const QString k = detectGstKind(l);
            if (k == "CGST" || k == "SGST" || k == "IGST") gstSum += e.amount;
            else if (acctId.isEmpty() && (l->groupId == "grp.sales" || l->groupId == "grp.purchase")) acctId = l->id;
        }
        if (gstSum <= 0) continue;
        const int obsBp = int(core::divRoundHalfUp(gstSum * 10000, sub));
        const int snapped = snapGstSlabBp(obsBp);
        if (snapped <= 0) continue;
        if (v.items.size() == 1) m_inferredItemGstBp.insert(v.items[0].itemId, snapped);
        if (!acctId.isEmpty()) m_inferredAccountGstBp.insert(acctId, snapped);
    }
}

int VoucherScreen::effectiveItemGstBp(const core::StockItem* item, const core::Ledger* acct) const {
    if (item && item->gstRateBp > 0) return item->gstRateBp;
    if (item && m_inferredItemGstBp.value(item->id, 0) > 0) return m_inferredItemGstBp.value(item->id);
    if (acct && acct->gstRateBp > 0) return acct->gstRateBp;
    if (acct && m_inferredAccountGstBp.value(acct->id, 0) > 0) return m_inferredAccountGstBp.value(acct->id);
    return 0;
}

void VoucherScreen::refreshLiveBalances() {
    if (!m_showBalances) {
        m_partyBalLabel->clear();
        m_acctBalLabel->clear();
        return;
    }
    auto balStr = [&](const core::Ledger* l) -> QString {
        if (!l) return tr("Current balance :");
        const core::Paise bal = m_booksSnapshot.totals.value(l->id).closing();
        QString s = tr("Current balance : %1").arg(bal == 0 ? QStringLiteral("0.00") : core::formatBalance(bal));
        if (!l->gstin.isEmpty()) s += QString("   (GSTIN: %1)").arg(l->gstin);
        return s;
    };
    m_partyBalLabel->setText(balStr(ledgerByName(m_itemParty->text())));
    m_acctBalLabel->setText(balStr(ledgerByName(m_itemAccount->text())));
}

const core::Ledger* VoucherScreen::ledgerByName(const QString& name) const {
    for (const core::Ledger& l : m_ledgers)
        if (l.name.compare(name.trimmed(), Qt::CaseInsensitive) == 0) return &l;
    return nullptr;
}

const core::StockItem* VoucherScreen::stockItemByName(const QString& name) const {
    for (const core::StockItem& it : m_stockItems)
        if (it.name.compare(name.trimmed(), Qt::CaseInsensitive) == 0) return &it;
    return nullptr;
}

bool VoucherScreen::interState() const { return m_supply->currentIndex() == 1; }

void VoucherScreen::updateModeUi() {
    const bool inv = isInvoiceType();
    const bool invOrOrd = isOrderOrInvType();
    if (!inv && !invOrOrd) m_mode = InvoiceMode::AsVoucher;
    const bool itemM = usesItemGrid();
    const bool acctM = inv && (m_mode == InvoiceMode::AccountingInvoice);

    const bool showRefRow = (inv || invOrOrd) && m_showRef && (m_type != "Sales" || !m_refNo->text().trimmed().isEmpty());
    m_refLabel->setVisible(showRefRow);
    m_refNo->setVisible(showRefRow);
    m_supplyLabel->setVisible(inv && m_mode != InvoiceMode::AsVoucher && m_showSupply);
    m_supply->setVisible(inv && m_mode != InvoiceMode::AsVoucher && m_showSupply);

    m_itemHeaderHost->setVisible(inv && m_mode == InvoiceMode::ItemInvoice);
    m_itemGridHost->setVisible(itemM);
    if (m_itemLedgerHost) m_itemLedgerHost->setVisible(inv && m_mode == InvoiceMode::ItemInvoice);
    m_discHead->setVisible(m_showDiscount);
    for (const ItemRow& r : m_itemRows) r.disc->setVisible(m_showDiscount);

    m_gridHost->setVisible(!itemM);
    m_taxBox->setVisible(inv && (itemM || acctM) && m_autoGst);
    if (m_narHost) m_narHost->setVisible(m_showNarration);
    if (!m_showSideList && m_sidePanel) m_sidePanel->setVisible(false);
    m_badge->setObjectName((itemM || acctM) ? "voucherBadgeInvoice" : "voucherBadge");
    m_badge->style()->unpolish(m_badge);
    m_badge->style()->polish(m_badge);
}

void VoucherScreen::openChangeMode() {
    if (!isInvoiceType()) return;
    QMenu menu(this);
    auto* a1 = menu.addAction(tr("Item Invoice"));
    auto* a2 = menu.addAction(tr("Accounting Invoice"));
    auto* a3 = menu.addAction(tr("As Voucher (Dr / Cr)"));
    a1->setCheckable(true); a1->setChecked(m_mode == InvoiceMode::ItemInvoice);
    a2->setCheckable(true); a2->setChecked(m_mode == InvoiceMode::AccountingInvoice);
    a3->setCheckable(true); a3->setChecked(m_mode == InvoiceMode::AsVoucher);

    QAction* picked = menu.exec(mapToGlobal(QPoint(width() - 230, 80)));
    if (!picked) return;
    InvoiceMode next = m_mode;
    if (picked == a1) next = InvoiceMode::ItemInvoice;
    else if (picked == a2) next = InvoiceMode::AccountingInvoice;
    else if (picked == a3) next = InvoiceMode::AsVoucher;
    setInvoiceMode(next);
}

void VoucherScreen::setInvoiceMode(InvoiceMode mode) {
    if (!isInvoiceType() || mode == m_mode) return;
    if (dirty() && QMessageBox::question(this, tr("Change Mode"),
                                         tr("Changing voucher mode clears entered lines. Continue?"),
                                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    m_mode = mode;
    clearForm();
    emit chromeChanged();
    if (m_mode == InvoiceMode::ItemInvoice) m_itemParty->setFocus();
    else if (!m_rows.isEmpty()) focusRowStart(0);
}

void VoucherScreen::openOtherVouchers() {
    if (m_editing) return;
    QMenu menu(this);
    menu.addAction(tr("Credit Note   (Alt+F6)"), this, [this] { setType("CreditNote"); });
    menu.addAction(tr("Debit Note    (Alt+F5)"), this, [this] { setType("DebitNote"); });
    menu.addSeparator();
    menu.addAction(tr("Sales Order   (Ctrl+F8)"),  this, [this] { setType("SalesOrder"); });
    menu.addAction(tr("Purchase Order (Ctrl+F9)"), this, [this] { setType("PurchaseOrder"); });
    menu.addAction(tr("Delivery Note (Alt+F8)"),   this, [this] { setType("DeliveryNote"); });
    menu.addAction(tr("Receipt Note  (Alt+F9)"),   this, [this] { setType("ReceiptNote"); });
    menu.addAction(tr("Stock Journal (Alt+F7)"),   this, [this] { setType("StockJournal"); });
    menu.addAction(tr("Physical Stock (Ctrl+F7)"), this, [this] { setType("PhysicalStock"); });
    menu.addSeparator();
    menu.addAction(tr("Contra        (F4)"),     this, [this] { setType("Contra"); });
    menu.addAction(tr("Payment       (F5)"),     this, [this] { setType("Payment"); });
    menu.addAction(tr("Receipt       (F6)"),     this, [this] { setType("Receipt"); });
    menu.addAction(tr("Journal       (F7)"),     this, [this] { setType("Journal"); });
    menu.addAction(tr("Sales         (F8)"),     this, [this] { setType("Sales"); });
    menu.addAction(tr("Purchase      (F9)"),     this, [this] { setType("Purchase"); });
    menu.exec(mapToGlobal(QPoint(width() - 240, 120)));
}

void VoucherScreen::openConfigure() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Voucher Configuration (F12)"));
    dlg.setMinimumWidth(520);
    auto* v = new QVBoxLayout(&dlg);

    auto mkYN = [](bool val) {
        auto* cb = new QComboBox;
        cb->addItems({QObject::tr("Yes"), QObject::tr("No")});
        cb->setCurrentIndex(val ? 0 : 1);
        cb->setFixedWidth(78);
        return cb;
    };
    auto isYes = [](QComboBox* cb) { return cb->currentIndex() == 0; };

    auto* gGen = new QGroupBox(tr("General Details"));
    auto* fg = new QFormLayout(gGen);
    auto* cSkipDt  = mkYN(m_skipDate);
    auto* cRef     = mkYN(m_showRef);
    auto* cWarnCsh = mkYN(m_warnNegCash);
    auto* cNar     = mkYN(m_showNarration);
    fg->addRow(tr("Skip the Date field during creation"),           cSkipDt);
    fg->addRow(tr("Provide Reference No. and Date"),                cRef);
    fg->addRow(tr("Warn on Negative Cash Balance"),                 cWarnCsh);
    fg->addRow(tr("Provide Narration for each Voucher"),            cNar);
    v->addWidget(gGen);

    auto* gPty = new QGroupBox(tr("Ledger, GST & Inventory Details"));
    auto* fp = new QFormLayout(gPty);
    auto* cBal     = mkYN(m_showBalances);
    auto* cSide    = mkYN(m_showSideList);
    auto* cSupply  = mkYN(m_showSupply);
    auto* cDisc    = mkYN(m_showDiscount);
    auto* cAutoGst = mkYN(m_autoGst);
    fp->addRow(tr("Show Current Balances of Ledgers"),              cBal);
    fp->addRow(tr("Show List of Ledgers / Items panel on focus"),   cSide);
    fp->addRow(tr("Show Supply Type (Intra / Inter-State GST)"),    cSupply);
    fp->addRow(tr("Provide Discount % column in Item Invoice"),     cDisc);
    fp->addRow(tr("Calculate GST duties automatically in Invoice"), cAutoGst);
    v->addWidget(gPty);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    v->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    m_skipDate      = isYes(cSkipDt);
    m_showRef       = isYes(cRef);
    m_warnNegCash   = isYes(cWarnCsh);
    m_showNarration = isYes(cNar);
    m_showBalances  = isYes(cBal);
    m_showSideList  = isYes(cSide);
    m_showSupply    = isYes(cSupply);
    m_showDiscount  = isYes(cDisc);
    m_autoGst       = isYes(cAutoGst);

    core::CompanyProfile p = m_session->profile();
    p.cfgSkipDate      = m_skipDate;
    p.cfgShowRef       = m_showRef;
    p.cfgWarnNegCash   = m_warnNegCash;
    p.cfgShowNarration = m_showNarration;
    p.cfgShowBalances  = m_showBalances;
    p.cfgShowSideList  = m_showSideList;
    p.cfgShowSupply    = m_showSupply;
    p.cfgShowDiscount  = m_showDiscount;
    p.cfgAutoGst       = m_autoGst;
    QString err;
    m_session->saveProfile(p, &err);

    updateModeUi();
    refreshLiveBalances();
    refreshTotals();
}

QString VoucherScreen::signature() const {
    QString s = m_date->text().trimmed() + "|" + m_refNo->text().trimmed() + "|" + m_narration->text().trimmed();
    if (m_mode == InvoiceMode::ItemInvoice) {
        s += "|I|" + m_itemParty->text().trimmed() + "|" + m_itemAccount->text().trimmed();
        for (const ItemRow& r : m_itemRows) {
            s += "|" + r.item->text().trimmed() + ":" + r.qty->text().trimmed() + ":" +
                 r.rate->text().trimmed() + ":" + r.disc->text().trimmed() + ":" + r.amount->text().trimmed();
        }
        for (const ItemLedgerRow& lr : m_itemLedgerRows) {
            s += "|L|" + lr.ledger->text().trimmed() + ":" + lr.amount->text().trimmed();
        }
    } else {
        for (const Row& r : m_rows)
            s += "|" + QString::number(r.side->currentIndex()) + ":" + r.ledger->text().trimmed() + ":" + r.amount->text().trimmed();
    }
    return s;
}

bool VoucherScreen::dirty() const {
    if (m_editing) return signature() != m_initialSig;
    if (!m_narration->text().trimmed().isEmpty() || !m_refNo->text().trimmed().isEmpty()) return true;
    if (m_mode == InvoiceMode::ItemInvoice) {
        if (!m_itemParty->text().trimmed().isEmpty() || !m_itemAccount->text().trimmed().isEmpty()) return true;
        for (const ItemRow& r : m_itemRows)
            if (!r.item->text().trimmed().isEmpty() || !r.amount->text().trimmed().isEmpty()) return true;
        for (const ItemLedgerRow& lr : m_itemLedgerRows)
            if (!lr.ledger->text().trimmed().isEmpty() || !lr.amount->text().trimmed().isEmpty()) return true;
        return false;
    }
    for (const Row& r : m_rows)
        if (!r.ledger->text().trimmed().isEmpty() || !r.amount->text().trimmed().isEmpty()) return true;
    return false;
}

void VoucherScreen::setType(const QString& type) {
    if (m_editing || type == m_type) return;
    if (dirty() && QMessageBox::question(this, tr("Voucher"), tr("Changing the voucher type clears the lines entered. Continue?"),
                                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    m_type = type;
    if (isInvoiceType()) {
        m_mode = m_stockItems.isEmpty() ? InvoiceMode::AccountingInvoice : InvoiceMode::ItemInvoice;
    } else if (isOrderOrInvType()) {
        m_mode = InvoiceMode::ItemInvoice;
    } else {
        m_mode = InvoiceMode::AsVoucher;
    }
    m_pendingBills.clear();
    m_costAllocs.clear();
    clearForm();
    emit chromeChanged();
    m_lastFocus = nullptr;
    if (m_skipDate) {
        if (usesItemGrid() && isInvoiceType()) m_itemParty->setFocus();
        else if (usesItemGrid() && !m_itemRows.isEmpty()) m_itemRows[0].item->setFocus();
        else if (!m_rows.isEmpty()) focusRowStart(0);
        else { m_date->setFocus(); m_date->selectAll(); }
    } else {
        m_date->setFocus();
        m_date->selectAll();
    }
}

void VoucherScreen::clearForm() {
    for (Row& r : m_rows) { delete r.side; delete r.ledger; delete r.amount; }
    m_rows.clear();
    for (ItemRow& r : m_itemRows) { delete r.item; delete r.qty; delete r.rate; delete r.unit; delete r.disc; delete r.amount; }
    m_itemRows.clear();
    for (ItemLedgerRow& lr : m_itemLedgerRows) { delete lr.ledger; delete lr.amount; }
    m_itemLedgerRows.clear();

    m_refNo->clear();
    m_itemParty->clear();
    m_itemAccount->clear();
    m_narration->clear();
    m_status->clear();
    m_supply->setCurrentIndex(0);
    if (!m_editing) {
        m_pendingBills.clear();
        m_costAllocs.clear();
        m_placeOfSupply.clear(); m_irn.clear(); m_ackNo.clear(); m_ewbNo.clear();
        m_vehicleNo.clear(); m_transporter.clear();
        m_ackDate = QDate(); m_ewbDate = QDate();
        m_distanceKm = 0;
        m_subSupplyType = 1; m_transMode = QStringLiteral("1"); m_vehicleType = QStringLiteral("R");
        m_transporterId.clear(); m_transDocNo.clear(); m_fromPincode.clear(); m_toPincode.clear();
        m_signedQrCode.clear(); m_einvStatus.clear(); m_ewbStatus.clear(); m_itcClaimPeriod.clear();
        m_itcEligibility = QStringLiteral("Eligible");
        m_transDocDate = QDate(); m_ewbValidUpto = QDate();
        m_isReverseCharge = false;
    }
    updateModeUi();

    if (m_mode == InvoiceMode::ItemInvoice) {
        updateItemCompleters();
        addItemRow();
        if (isInvoiceType()) addItemLedgerRow();
    } else {
        addRow(firstRowIsDebit(), 0);
    }
    m_date->setText(m_curDate.toString("dd-MM-yyyy"));
    updateHeader();
    refreshLiveBalances();
    refreshTotals();
}

int VoucherScreen::addRow(bool isDebit, core::Paise amount) {
    const int i = m_rows.size();
    Row r;
    r.side = new QComboBox;
    r.side->addItems({tr("Dr"), tr("Cr")});
    r.side->setCurrentIndex(isDebit ? 0 : 1);
    r.ledger = new QLineEdit;
    r.amount = new QLineEdit;
    r.amount->setAlignment(Qt::AlignRight);
    if (amount > 0) r.amount->setText(core::formatRupees(amount));

    r.model = new QStringListModel(r.ledger);

    const struct { QWidget* w; int role; } parts[] = {{r.side, RSide}, {r.ledger, RLedger}, {r.amount, RAmount}};
    for (const auto& p : parts) {
        p.w->setProperty(kRole, p.role);
        p.w->setProperty(kRowIdx, i);
        p.w->installEventFilter(this);
    }
    m_grid->addWidget(r.side, i + 1, 0);
    m_grid->addWidget(r.ledger, i + 1, 1);
    m_grid->addWidget(r.amount, i + 1, 2);

    connect(r.amount, &QLineEdit::textChanged, this, [this] { refreshTotals(); });
    connect(r.ledger, &QLineEdit::textChanged, this, [this, i] {
        if (i < m_rows.size() && m_lastFocus == m_rows[i].ledger) refreshSidePanel(m_rows[i].ledger);
    });
    connect(r.side, &QComboBox::currentIndexChanged, this, [this, i] {
        if (i < m_rows.size()) { updateCompleter(m_rows[i]); refreshTotals(); }
    });
    m_rows.push_back(r);
    updateCompleter(m_rows.last());
    if (i == 0 && m_type != "Journal" && m_mode != InvoiceMode::AsVoucher && !m_editing) m_rows[0].side->setEnabled(false);
    if (isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice) {
        m_rows[i].side->setEnabled(false);
        if (i == 0) { m_rows[0].amount->setReadOnly(true); m_rows[0].amount->setPlaceholderText(tr("auto")); }
    }
    refreshTotals();
    return i;
}

int VoucherScreen::addItemRow() {
    const int i = m_itemRows.size();
    ItemRow r;
    r.item = new QLineEdit;
    r.qty = new QLineEdit;   r.qty->setAlignment(Qt::AlignRight);   r.qty->setPlaceholderText("1");
    r.rate = new QLineEdit;  r.rate->setAlignment(Qt::AlignRight);  r.rate->setPlaceholderText("0.00");
    r.unit = new QLabel("-"); r.unit->setAlignment(Qt::AlignCenter);
    r.disc = new QLineEdit;  r.disc->setAlignment(Qt::AlignRight);  r.disc->setPlaceholderText("0");
    r.disc->setVisible(m_showDiscount);
    r.amount = new QLineEdit; r.amount->setAlignment(Qt::AlignRight); r.amount->setPlaceholderText("0.00");

    r.model = new QStringListModel(r.item);

    const struct { QWidget* w; int role; } parts[] = {
        {r.item, RItemName}, {r.qty, RItemQty}, {r.rate, RItemRate}, {r.disc, RItemDisc}, {r.amount, RItemAmount}
    };
    for (const auto& p : parts) {
        p.w->setProperty(kRole, p.role);
        p.w->setProperty(kRowIdx, i);
        p.w->installEventFilter(this);
    }
    m_itemGrid->addWidget(r.item,   i + 1, 0);
    m_itemGrid->addWidget(r.qty,    i + 1, 1);
    m_itemGrid->addWidget(r.rate,   i + 1, 2);
    m_itemGrid->addWidget(r.unit,   i + 1, 3);
    m_itemGrid->addWidget(r.disc,   i + 1, 4);
    m_itemGrid->addWidget(r.amount, i + 1, 5);

    connect(r.qty,    &QLineEdit::textChanged, this, [this, i] { recalcItemRowAmount(i); });
    connect(r.rate,   &QLineEdit::textChanged, this, [this, i] { recalcItemRowAmount(i); });
    connect(r.disc,   &QLineEdit::textChanged, this, [this, i] { recalcItemRowAmount(i); });
    connect(r.amount, &QLineEdit::textEdited,  this, [this] { recalcAutoExtraLedgers(); });
    connect(r.amount, &QLineEdit::textChanged, this, [this] { refreshTotals(); });
    connect(r.item,   &QLineEdit::textChanged, this, [this, i] {
        if (i < m_itemRows.size() && m_lastFocus == m_itemRows[i].item) refreshSidePanel(m_itemRows[i].item);
    });

    m_itemRows.push_back(r);
    updateItemCompleters();
    return i;
}

void VoucherScreen::removeLastItemRow() {
    if (m_itemRows.size() <= 1) return;
    ItemRow r = m_itemRows.takeLast();
    delete r.item; delete r.qty; delete r.rate; delete r.unit; delete r.disc; delete r.amount;
}

int VoucherScreen::addItemLedgerRow(const QString& ledgerName, core::Paise amount, bool hasAmount) {
    const int i = m_itemLedgerRows.size();
    ItemLedgerRow r;
    r.ledger = new QLineEdit(ledgerName);
    r.ledger->setPlaceholderText(i == 0 ? tr("CGST / SGST / IGST / Round Off (Enter to skip)") : QString());
    r.amount = new QLineEdit;
    r.amount->setAlignment(Qt::AlignRight);
    r.amount->setPlaceholderText("0.00");
    r.autoAmount = !hasAmount;
    if (hasAmount) r.amount->setText(core::formatRupees(amount));

    r.ledger->setProperty(kRole, RItemExtraLedger);
    r.ledger->setProperty(kRowIdx, i);
    r.ledger->installEventFilter(this);
    r.amount->setProperty(kRole, RItemExtraAmount);
    r.amount->setProperty(kRowIdx, i);
    r.amount->installEventFilter(this);

    m_itemLedgerGrid->addWidget(r.ledger, i, 0);
    m_itemLedgerGrid->addWidget(r.amount, i, 1);

    connect(r.ledger, &QLineEdit::textChanged, this, [this, i] {
        if (i < m_itemLedgerRows.size() && m_lastFocus == m_itemLedgerRows[i].ledger)
            refreshSidePanel(m_itemLedgerRows[i].ledger);
    });
    connect(r.amount, &QLineEdit::textEdited, this, [this, i] {
        if (i < m_itemLedgerRows.size()) {
            m_itemLedgerRows[i].autoAmount = false;
            recalcAutoExtraLedgers();
        }
    });
    connect(r.amount, &QLineEdit::textChanged, this, [this] {
        if (!m_recalcGuard) refreshTotals();
    });

    m_itemLedgerRows.push_back(r);
    return i;
}

void VoucherScreen::removeLastItemLedgerRow() {
    if (m_itemLedgerRows.size() <= 1) return;
    ItemLedgerRow r = m_itemLedgerRows.takeLast();
    delete r.ledger; delete r.amount;
}

void VoucherScreen::finishExtraLedgers() {
    if (m_itemLedgerRows.size() > 1 && m_itemLedgerRows.last().ledger->text().trimmed().isEmpty()) {
        removeLastItemLedgerRow();
    }
    if (m_sidePanel) m_sidePanel->setVisible(false);
    m_status->clear();
    m_narration->setFocus();
}

bool VoucherScreen::resolveExtraLedger(int i) {
    if (i < 0 || i >= m_itemLedgerRows.size()) return false;
    QLineEdit* edit = m_itemLedgerRows[i].ledger;
    const QString text = edit->text().trimmed();
    if (text.isEmpty()) return false;

    const core::Ledger* found = ledgerByName(text);
    if (!found) {
        const core::Ledger* only = nullptr;
        int n = 0;
        for (const core::Ledger& l : m_ledgers) {
            if (l.groupId == "grp.debtors" || l.groupId == "grp.creditors" || core::isCashOrBankGroup(l.groupId)) continue;
            if (l.name.contains(text, Qt::CaseInsensitive)) { only = &l; ++n; }
        }
        if (n == 1) found = only;
    }
    if (!found) { showError(tr("No ledger \"%1\" found. Press Alt+C to create one.").arg(text)); return false; }
    const bool ledgerChanged = (edit->text().trimmed().compare(found->name, Qt::CaseInsensitive) != 0);
    edit->setText(found->name);
    if (ledgerChanged || m_itemLedgerRows[i].amount->text().trimmed().isEmpty()) {
        m_itemLedgerRows[i].autoAmount = true;
    }
    m_status->clear();
    return true;
}

void VoucherScreen::recalcAutoExtraLedgers() {
    if (m_recalcGuard) { refreshTotals(); return; }
    if (!isInvoiceType() || m_mode != InvoiceMode::ItemInvoice) { refreshTotals(); return; }
    m_recalcGuard = true;

    core::Paise itemSubtotal = 0, autoCgst = 0, autoSgst = 0, autoIgst = 0;
    const core::Ledger* acct = ledgerByName(m_itemAccount->text());
    for (const ItemRow& r : m_itemRows) {
        core::Paise amt = 0;
        if (!core::parseRupees(r.amount->text(), &amt) || amt <= 0) continue;
        itemSubtotal += amt;
        const core::StockItem* item = stockItemByName(r.item->text());
        const int effRateBp = effectiveItemGstBp(item, acct);
        if (effRateBp > 0) {
            const core::GstAmounts g = core::gstOn(amt, effRateBp, interState());
            autoCgst += g.cgst; autoSgst += g.sgst; autoIgst += g.igst;
        }
    }

    // Check any manually filled CGST / SGST row so the sibling mirrors it automatically
    core::Paise manualCgst = 0, manualSgst = 0;
    for (const ItemLedgerRow& lr : m_itemLedgerRows) {
        const core::Ledger* l = ledgerByName(lr.ledger->text());
        if (!l || lr.autoAmount) continue;
        core::Paise v = 0;
        if (!parseSignedRupeesOrPercent(lr.amount->text(), itemSubtotal, &v) || v <= 0) continue;
        const QString k = detectGstKind(l);
        if (k == "CGST" && manualCgst == 0) manualCgst = v;
        else if (k == "SGST" && manualSgst == 0) manualSgst = v;
    }

    // Pass 1: auto-calculate GST ledger rows
    for (ItemLedgerRow& lr : m_itemLedgerRows) {
        if (!lr.autoAmount) continue;
        const core::Ledger* l = ledgerByName(lr.ledger->text());
        if (!l || isRoundOffLedger(l)) continue;
        const QString kind = detectGstKind(l);
        if (kind.isEmpty()) continue;

        core::Paise tax = 0;
        if (kind == "CGST") tax = (autoCgst > 0) ? autoCgst : manualSgst;
        else if (kind == "SGST") tax = (autoSgst > 0) ? autoSgst : manualCgst;
        else if (kind == "IGST") tax = autoIgst;
        if (tax == 0 && itemSubtotal > 0) {
            const int ledBp = (l->gstRateBp > 0) ? l->gstRateBp : extractPercentBpFromName(l->name);
            if (ledBp > 0) tax = core::divRoundHalfUp(itemSubtotal * ledBp, 10000);
        }
        if (tax > 0) {
            lr.amount->blockSignals(true);
            lr.amount->setText(core::formatRupees(tax));
            lr.amount->blockSignals(false);
        }
    }

    // Pass 2: auto-calculate Round Off row(s)
    for (int i = 0; i < m_itemLedgerRows.size(); ++i) {
        ItemLedgerRow& lr = m_itemLedgerRows[i];
        if (!lr.autoAmount) continue;
        const core::Ledger* l = ledgerByName(lr.ledger->text());
        if (!l || !isRoundOffLedger(l)) continue;

        core::Paise running = itemSubtotal;
        for (int k = 0; k < m_itemLedgerRows.size(); ++k) {
            if (k == i) continue;
            const core::Ledger* kl = ledgerByName(m_itemLedgerRows[k].ledger->text());
            if (isRoundOffLedger(kl)) continue;
            core::Paise v = 0;
            if (parseSignedRupeesOrPercent(m_itemLedgerRows[k].amount->text(), itemSubtotal, &v)) running += v;
        }
        const core::Paise rounded = ((running + (running >= 0 ? 50 : -50)) / 100) * 100;
        const core::Paise diff = rounded - running;
        lr.amount->blockSignals(true);
        lr.amount->setText(core::formatRupees(diff));
        lr.amount->blockSignals(false);
    }

    m_recalcGuard = false;
    refreshTotals();
}

void VoucherScreen::autoFillExtraLedgerAmount(int i) {
    if (i < 0 || i >= m_itemLedgerRows.size()) return;
    ItemLedgerRow& lr = m_itemLedgerRows[i];
    const core::Ledger* l = ledgerByName(lr.ledger->text());
    if (!l) return;
    if (lr.amount->text().trimmed().isEmpty()) lr.autoAmount = true;
    recalcAutoExtraLedgers();
    if (lr.amount->text().trimmed().isEmpty() && !detectGstKind(l).isEmpty()) {
        showOk(tr("Enter %1 rate % (e.g. 2.5% or 9%) or tax amount.").arg(l->name));
    }
}

void VoucherScreen::recalcItemRowAmount(int i) {
    if (i < 0 || i >= m_itemRows.size()) return;
    ItemRow& r = m_itemRows[i];
    core::MilliQty qty = 0;
    core::Paise rate = 0;
    int discBp = 0;
    const bool discOk = r.disc->text().trimmed().isEmpty() || core::parseRatePercent(r.disc->text(), &discBp);
    if (core::parseQty(r.qty->text(), &qty) && qty > 0 &&
        core::parseRupees(r.rate->text(), &rate) && rate >= 0 && discOk) {
        core::Paise amt = core::divRoundHalfUp(qty * rate, 1000);
        if (discBp > 0) amt -= core::divRoundHalfUp(amt * discBp, 10000);
        r.amount->blockSignals(true);
        r.amount->setText(core::formatRupees(amt));
        r.amount->blockSignals(false);
    }
    recalcAutoExtraLedgers();
}

void VoucherScreen::updateCompleter(Row& r) {
    QStringList names;
    const bool isDr = r.side->currentIndex() == 0;
    const bool acctInv = isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice;
    for (const core::Ledger& l : m_ledgers)
        if (core::ledgerAllowed(m_type, isDr, l.groupId) && !(acctInv && !l.taxKind.isEmpty())) names << l.name;
    r.model->setStringList(names);
}

void VoucherScreen::updateItemCompleters() {
    QStringList partyNames, accountNames, taxRoundNames, otherExtraNames, itemNames;
    const bool pDr = partyIsDebit();
    const bool customerVoucher = (m_type == "Sales" || m_type == "CreditNote");
    for (const core::Ledger& l : m_ledgers) {
        const bool isPartyGrp = core::isCashOrBankGroup(l.groupId) ||
            (customerVoucher ? l.groupId == "grp.debtors" : l.groupId == "grp.creditors");
        if (isPartyGrp) {
            partyNames << l.name;
            continue;
        }
        const bool isSalesPur = (l.groupId == "grp.sales" || l.groupId == "grp.purchase");
        const bool isIncExp = (l.groupId == "grp.indirectinc" || l.groupId == "grp.directinc" ||
                               l.groupId == "grp.indirectexp" || l.groupId == "grp.directexp");
        if (l.taxKind.isEmpty() && (isSalesPur || isIncExp) && core::ledgerAllowed(m_type, !pDr, l.groupId)) {
            accountNames << l.name;
        }
        if (l.groupId == "grp.taxes" || !detectGstKind(&l).isEmpty() || isRoundOffLedger(&l)) {
            taxRoundNames << l.name;
        } else if (isIncExp || isSalesPur) {
            otherExtraNames << l.name;
        }
    }
    for (const core::StockItem& it : m_stockItems) itemNames << it.name;
    m_itemPartyModel->setStringList(partyNames);
    m_itemAccountModel->setStringList(accountNames);
    if (m_itemExtraModel) m_itemExtraModel->setStringList(taxRoundNames + otherExtraNames);
    for (ItemRow& r : m_itemRows) r.model->setStringList(itemNames);
}

void VoucherScreen::updateHeader() {
    const qint64 no = m_editing ? m_number : m_session->vouchers().nextNumber(m_type, m_curDate);
    QString modeTag;
    if (isInvoiceType()) {
        if (m_mode == InvoiceMode::ItemInvoice) modeTag = tr("Item Invoice");
        else if (m_mode == InvoiceMode::AccountingInvoice) modeTag = tr("Accounting Invoice");
        else modeTag = tr("As Voucher");
    }
    m_badge->setText(m_type);
    if (m_itemAcctLabel) {
        if (m_type == "Sales" || m_type == "CreditNote") m_itemAcctLabel->setText(tr("Sales ledger"));
        else if (m_type == "Purchase" || m_type == "DebitNote") m_itemAcctLabel->setText(tr("Purchase ledger"));
        else m_itemAcctLabel->setText(tr("Account ledger"));
    }
    if (m_botDelBtn) m_botDelBtn->setEnabled(m_editing);
    m_vchNoLabel->setText(modeTag.isEmpty()
        ? tr("No. %1").arg(no)
        : tr("No. %1     [%2]").arg(no).arg(modeTag));
    m_weekday->setText(tr("%1  (FY %2)").arg(QLocale::c().dayName(m_curDate.dayOfWeek()), core::fyLabel(m_curDate)));
}

void VoucherScreen::refreshTotals() {
    if (isOrderOrInvType()) {
        const Invoice inv = computeItemInvoice(false);
        m_totals->setText(tr("Total Item Value:   %1").arg(core::formatRupees(inv.total)));
        return;
    }
    if (isInvoiceType() && m_mode != InvoiceMode::AsVoucher) {
        const Invoice inv = (m_mode == InvoiceMode::ItemInvoice) ? computeItemInvoice(false) : computeAccountingInvoice(false);
        if (m_mode == InvoiceMode::AccountingInvoice && !m_rows.isEmpty()) {
            m_rows[0].amount->blockSignals(true);
            m_rows[0].amount->setText(inv.total > 0 ? core::formatRupees(inv.total) : QString());
            m_rows[0].amount->blockSignals(false);
        }
        const QString dir = (m_type == "Sales" || m_type == "CreditNote") ? "Output" : "Input";
        QStringList taxLines;
        if (inv.cgst) taxLines << QString("%1 CGST:  %2").arg(dir, core::formatRupees(inv.cgst));
        if (inv.sgst) taxLines << QString("%1 SGST:  %2").arg(dir, core::formatRupees(inv.sgst));
        if (inv.igst) taxLines << QString("%1 IGST:  %2").arg(dir, core::formatRupees(inv.igst));
        if (taxLines.isEmpty()) {
            m_taxDetails->setText(tr("Item Subtotal: %1   |   Add CGST / SGST / IGST / Round Off below items (or set item GST %)")
                .arg(core::formatRupees(inv.taxable)));
        } else {
            m_taxDetails->setText(tr("Taxable: %1     |     %2").arg(core::formatRupees(inv.taxable), taxLines.join("     ")));
        }

        m_totals->setText(tr("Invoice Total:   %1").arg(core::formatRupees(inv.total)));
        return;
    }

    core::Paise dr = 0, cr = 0;
    for (const Row& r : m_rows) {
        core::Paise p = 0;
        if (core::parseRupees(r.amount->text(), &p)) (r.side->currentIndex() == 0 ? dr : cr) += p;
    }
    QString t = tr("Dr  %1        Cr  %2").arg(core::formatRupees(dr), core::formatRupees(cr));
    if (dr != cr) t += tr("        Difference  %1").arg(core::formatRupees(qAbs(dr - cr)));
    m_totals->setText(t);
}

void VoucherScreen::showError(const QString& msg) { m_status->setStyleSheet("color:#b00020;"); m_status->setText(msg); }
void VoucherScreen::showOk(const QString& msg)    { m_status->setStyleSheet("color:#1b6e3a;"); m_status->setText(msg); }

// ---------------------------------------------------------------- key flow
void VoucherScreen::focusRowStart(int i) {
    Row& r = m_rows[i];
    if (m_type == "Journal" || m_mode == InvoiceMode::AsVoucher) r.side->setFocus();
    else r.ledger->setFocus();
}

bool VoucherScreen::eventFilter(QObject* w, QEvent* e) {
    if (e->type() == QEvent::FocusIn) {
        if (auto* wid = qobject_cast<QWidget*>(w)) {
            m_lastFocus = wid;
            refreshSidePanel(wid);
            if (wid->property(kRole).toInt() == RItemExtraAmount && wid->property(kRowIdx).isValid()) {
                const int ridx = wid->property(kRowIdx).toInt();
                if (ridx >= 0 && ridx < m_itemLedgerRows.size() && !m_itemLedgerRows[ridx].ledger->text().trimmed().isEmpty()) {
                    if (resolveExtraLedger(ridx)) autoFillExtraLedgerAmount(ridx);
                }
            }
        }
        if (auto* le = qobject_cast<QLineEdit*>(w)) QTimer::singleShot(0, le, &QLineEdit::selectAll);
    } else if (e->type() == QEvent::ShortcutOverride) {
        auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_A && (k->modifiers() & Qt::ControlModifier)) { e->ignore(); return true; }
    } else if (e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        auto* wid = qobject_cast<QWidget*>(w);
        const int role = wid ? wid->property(kRole).toInt() : 0;
        const int idx  = (wid && wid->property(kRowIdx).isValid()) ? wid->property(kRowIdx).toInt() : -1;
        const bool isListField = (role == RItemParty || role == RItemAccount || role == RLedger ||
                                  role == RItemName || role == RItemExtraLedger);

        if (isListField && m_sidePanel && m_sidePanel->isVisible() && m_sideList && m_sideList->count() > 0) {
            if (k->key() == Qt::Key_Down || k->key() == Qt::Key_Up ||
                k->key() == Qt::Key_PageDown || k->key() == Qt::Key_PageUp) {
                int step = 0;
                if (k->key() == Qt::Key_Down) step = 1;
                else if (k->key() == Qt::Key_Up) step = -1;
                else if (k->key() == Qt::Key_PageDown) step = 8;
                else step = -8;
                const int cur = m_sideList->currentRow();
                const int next = qBound(0, (cur < 0 ? 0 : cur + step), m_sideList->count() - 1);
                m_sideList->setCurrentRow(next);
                m_sideList->scrollToItem(m_sideList->item(next));
                m_sideList->setProperty("zNavigated", true);
                return true;
            }
            if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
                auto* le = qobject_cast<QLineEdit*>(wid);
                const QString txt = le ? le->text().trimmed() : QString();
                const bool emptyEndOfList =
                    (role == RItemName && idx >= 1 && idx == m_itemRows.size() - 1 && txt.isEmpty()) ||
                    (role == RLedger && isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice &&
                     idx >= 2 && idx == m_rows.size() - 1 && txt.isEmpty());
                const bool navigated = m_sideList->property("zNavigated").toBool();
                const bool exactMatch = (role == RItemName) ? (stockItemByName(txt) != nullptr) : (ledgerByName(txt) != nullptr);
                if (!emptyEndOfList && (navigated || !exactMatch) && le && m_sideList->currentItem()) {
                    QListWidgetItem* pick = m_sideList->currentItem();
                    const QString pData = pick->data(Qt::UserRole).toString();
                    if (pData == "__END__") {
                        finishExtraLedgers();
                        return true;
                    }
                    if (pData == "__CREATE__") {
                        if (m_sideIsStock) emit openScreen(new StockItemScreen(m_session));
                        else               emit openScreen(new CreateLedgerScreen(m_session));
                        return true;
                    }
                    le->setText(pick->text());
                }
            }
        }
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            handleEnter(wid);
            return true;
        }
    }
    return Screen::eventFilter(w, e);
}

void VoucherScreen::refreshSidePanel(QWidget* focusW) {
    if (!m_sidePanel || !m_sideList) return;
    if (!m_showSideList || !focusW) { m_sidePanel->setVisible(false); return; }
    const int role = focusW->property(kRole).toInt();
    const int idx  = focusW->property(kRowIdx).isValid() ? focusW->property(kRowIdx).toInt() : -1;

    if (role != RItemParty && role != RItemAccount && role != RLedger &&
        role != RItemName && role != RItemExtraLedger) {
        m_sidePanel->setVisible(false);
        return;
    }
    auto* le = qobject_cast<QLineEdit*>(focusW);
    m_sideTargetEdit = le;
    const QString filter = le ? le->text().trimmed() : QString();
    m_sideList->clear();

    auto* createIt = new QListWidgetItem(tr("Create"));
    createIt->setData(Qt::UserRole, QStringLiteral("__CREATE__"));
    createIt->setTextAlignment(Qt::AlignRight);
    QFont cf = createIt->font(); cf.setBold(true); createIt->setFont(cf);
    m_sideList->addItem(createIt);

    if (role == RItemName) {
        m_sideIsStock = true;
        m_sideTitle->setText(tr("List of Stock Items"));
        for (const core::StockItem& it : m_stockItems) {
            if (filter.isEmpty() || it.name.contains(filter, Qt::CaseInsensitive)) m_sideList->addItem(it.name);
        }
    } else {
        m_sideIsStock = false;
        m_sideTitle->setText(tr("List of Ledger Accounts"));
        if (role == RItemExtraLedger && filter.isEmpty()) {
            auto* endIt = new QListWidgetItem(tr("End of List"));
            endIt->setData(Qt::UserRole, QStringLiteral("__END__"));
            QFont ef = endIt->font(); ef.setBold(true); endIt->setFont(ef);
            m_sideList->addItem(endIt);
        }
        QStringList items;
        if (role == RItemParty) items = m_itemPartyModel->stringList();
        else if (role == RItemAccount) items = m_itemAccountModel->stringList();
        else if (role == RItemExtraLedger && m_itemExtraModel) items = m_itemExtraModel->stringList();
        else if (role == RLedger && idx >= 0 && idx < m_rows.size()) items = m_rows[idx].model->stringList();
        for (const QString& nm : items) {
            if (filter.isEmpty() || nm.contains(filter, Qt::CaseInsensitive)) m_sideList->addItem(nm);
        }
    }
    if (m_sideList->count() > 1) m_sideList->setCurrentRow(1);
    m_sideList->setProperty("zNavigated", false);
    m_sidePanel->setVisible(true);
}

bool VoucherScreen::commitDate() {
    QDate d;
    if (!core::parseVoucherDate(m_date->text(), m_curDate, &d)) {
        showError(tr("Enter a valid date, e.g. 15-04-2026, or just 15 for the 15th of this month."));
        return false;
    }
    m_curDate = d;
    m_date->setText(d.toString("dd-MM-yyyy"));
    updateHeader();
    m_status->clear();
    return true;
}

bool VoucherScreen::resolveLedgerField(QLineEdit* edit, bool isDr) {
    const QString text = edit->text().trimmed();
    if (text.isEmpty()) { showError(tr("Select a ledger.")); return false; }

    const bool acctInv = isInvoiceType() && m_mode != InvoiceMode::AsVoucher;
    const core::Ledger* found = ledgerByName(text);
    if (!found) {
        const core::Ledger* only = nullptr;
        int n = 0;
        for (const core::Ledger& l : m_ledgers)
            if (core::ledgerAllowed(m_type, isDr, l.groupId) && l.name.contains(text, Qt::CaseInsensitive)) { only = &l; ++n; }
        if (n == 1) found = only;
    }
    if (!found) { showError(tr("No ledger \"%1\" here. Press Alt+C to create one.").arg(text)); return false; }
    if (!core::ledgerAllowed(m_type, isDr, found->groupId)) {
        showError(tr("\"%1\" cannot be used on the %2 side of a %3 voucher.").arg(found->name, isDr ? "Dr" : "Cr", m_type));
        return false;
    }
    if (acctInv && !found->taxKind.isEmpty()) {
        showError(tr("GST ledgers are added automatically in Invoice mode (use Ctrl+H -> As Voucher to enter manually)."));
        return false;
    }
    edit->setText(found->name);
    if (edit == m_itemParty && m_session) {
        const QString myGstin = m_session->profile().gstin.trimmed();
        if (found->gstin.size() >= 2 && myGstin.size() >= 2) {
            const bool sameState = found->gstin.left(2).compare(myGstin.left(2), Qt::CaseInsensitive) == 0;
            m_supply->setCurrentIndex(sameState ? 0 : 1);
            refreshTotals();
        }
    }
    refreshLiveBalances();
    m_status->clear();
    return true;
}

bool VoucherScreen::resolveLedger(int i) {
    return resolveLedgerField(m_rows[i].ledger, m_rows[i].side->currentIndex() == 0);
}

bool VoucherScreen::resolveStockItem(int i) {
    ItemRow& r = m_itemRows[i];
    const QString text = r.item->text().trimmed();
    if (text.isEmpty()) { showError(tr("Select a stock item.")); return false; }
    const core::StockItem* found = stockItemByName(text);
    if (!found) {
        const core::StockItem* only = nullptr;
        int n = 0;
        for (const core::StockItem& it : m_stockItems)
            if (it.name.contains(text, Qt::CaseInsensitive)) { only = &it; ++n; }
        if (n == 1) found = only;
    }
    if (!found) { showError(tr("Stock item \"%1\" not found. Press Alt+I to create one.").arg(text)); return false; }
    r.item->setText(found->name);

    QString unitSym = QStringLiteral("Nos");
    for (const core::Unit& u : m_units) if (u.id == found->unitId) unitSym = u.symbol;
    r.unit->setText(unitSym);

    if (m_showBalances) {
        const core::StockTotals st = m_booksSnapshot.stockTotals.value(found->id);
        showOk(tr("Stock Available (%1): %2   |   Avg Rate: %3   |   GST: %4%")
            .arg(found->name,
                 core::formatQty(st.closeQty(), st.decimals, st.unitSymbol),
                 core::formatRupees(st.closeRate()),
                 core::formatRatePercent(found->gstRateBp)));
    } else {
        m_status->clear();
    }
    return true;
}

void VoucherScreen::handleEnter(QWidget* w) {
    if (!w) return;
    const int role = w->property(kRole).toInt();
    const int i = w->property(kRowIdx).isValid() ? w->property(kRowIdx).toInt() : -1;
    switch (role) {
    case RDate:
        if (commitDate()) {
            if (m_refNo->isVisible()) m_refNo->setFocus();
            else if (isInvoiceType() && m_mode == InvoiceMode::ItemInvoice) m_itemParty->setFocus();
            else if (isOrderOrInvType()) { if (m_itemRows.isEmpty()) addItemRow(); m_itemRows[0].item->setFocus(); }
            else focusRowStart(0);
        }
        break;
    case RRefNo:
        if (isInvoiceType() && m_mode == InvoiceMode::ItemInvoice) m_itemParty->setFocus();
        else if (isOrderOrInvType()) { if (m_itemRows.isEmpty()) addItemRow(); m_itemRows[0].item->setFocus(); }
        else focusRowStart(0);
        break;
    case RSupply:
        if (m_mode == InvoiceMode::ItemInvoice) m_itemParty->setFocus();
        else focusRowStart(0);
        break;
    case RItemParty:
        if (resolveLedgerField(m_itemParty, partyIsDebit())) m_itemAccount->setFocus();
        break;
    case RItemAccount:
        if (resolveLedgerField(m_itemAccount, !partyIsDebit())) {
            if (m_itemRows.isEmpty()) addItemRow();
            m_itemRows[0].item->setFocus();
        }
        break;
    case RItemName:
        if (i >= 1 && i == m_itemRows.size() - 1 && m_itemRows[i].item->text().trimmed().isEmpty()) {
            removeLastItemRow();
            if (isInvoiceType()) {
                if (m_itemLedgerRows.isEmpty()) addItemLedgerRow();
                m_itemLedgerRows[0].ledger->setFocus();
            } else {
                m_narration->setFocus();
            }
            break;
        }
        if (resolveStockItem(i)) m_itemRows[i].qty->setFocus();
        break;
    case RItemExtraLedger:
        if (i >= 0 && i < m_itemLedgerRows.size()) {
            if (m_itemLedgerRows[i].ledger->text().trimmed().isEmpty()) {
                finishExtraLedgers();
                break;
            }
            if (resolveExtraLedger(i)) {
                autoFillExtraLedgerAmount(i);
                m_itemLedgerRows[i].amount->setFocus();
            }
        }
        break;
    case RItemExtraAmount:
        if (i >= 0 && i < m_itemLedgerRows.size()) {
            core::Paise itemSub = 0;
            for (const ItemRow& r : m_itemRows) {
                core::Paise a = 0;
                if (core::parseRupees(r.amount->text(), &a) && a > 0) itemSub += a;
            }
            core::Paise val = 0;
            if (!parseSignedRupeesOrPercent(m_itemLedgerRows[i].amount->text(), itemSub, &val)) {
                showError(tr("Enter a valid amount (e.g. 1,200.00 or -0.20) or rate % (e.g. 2.5%)."));
                return;
            }
            m_itemLedgerRows[i].amount->setText(core::formatRupees(val));
            m_status->clear();
            refreshTotals();
            const int next = (i + 1 < m_itemLedgerRows.size()) ? i + 1 : addItemLedgerRow();
            m_itemLedgerRows[next].ledger->setFocus();
        }
        break;
    case RItemQty: {
        core::MilliQty q = 0;
        if (!core::parseQty(m_itemRows[i].qty->text(), &q) || q <= 0) {
            showError(tr("Enter quantity greater than zero."));
            return;
        }
        m_itemRows[i].rate->setFocus();
        break;
    }
    case RItemRate:
        if (m_showDiscount) m_itemRows[i].disc->setFocus();
        else m_itemRows[i].amount->setFocus();
        break;
    case RItemDisc:
        m_itemRows[i].amount->setFocus();
        break;
    case RItemAmount: {
        core::Paise a = 0;
        if (!core::parseRupees(m_itemRows[i].amount->text(), &a) || a <= 0) {
            showError(tr("Enter item amount greater than zero."));
            return;
        }
        m_itemRows[i].amount->setText(core::formatRupees(a));
        m_status->clear();
        const int next = (i + 1 < m_itemRows.size()) ? i + 1 : addItemRow();
        m_itemRows[next].item->setFocus();
        break;
    }
    case RSide:
        m_rows[i].ledger->setFocus();
        break;
    case RLedger:
        if (isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice) {
            if (i >= 2 && i == m_rows.size() - 1 && m_rows[i].ledger->text().trimmed().isEmpty()) {
                removeLastRow();
                m_narration->setFocus();
                break;
            }
            if (!resolveLedger(i)) break;
            if (i == 0) {
                if (m_rows.size() == 1) addRow(!firstRowIsDebit(), 0);
                m_rows[1].ledger->setFocus();
            } else {
                m_rows[i].amount->setFocus();
            }
            break;
        }
        if (resolveLedger(i)) m_rows[i].amount->setFocus();
        break;
    case RAmount:
        onAmountEntered(i);
        break;
    case RNarration:
        accept();
        break;
    }
}

void VoucherScreen::onAmountEntered(int i) {
    Row& r = m_rows[i];
    if (isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice) {
        core::Paise a = 0;
        if (i == 0) return;
        if (!core::parseRupees(r.amount->text(), &a) || a == 0) {
            showError(tr("Enter the taxable amount as a number greater than zero, e.g. 10,000.00"));
            return;
        }
        r.amount->setText(core::formatRupees(a));
        m_status->clear();
        const int next = (i + 1 < m_rows.size()) ? i + 1 : addRow(!firstRowIsDebit(), 0);
        m_rows[next].ledger->setFocus();
        return;
    }
    core::Paise p = 0;
    const bool blank = r.amount->text().trimmed().isEmpty();
    if (!blank && (!core::parseRupees(r.amount->text(), &p) || p == 0)) {
        showError(tr("Enter the amount as a number greater than zero, e.g. 1,25,000.50"));
        return;
    }

    if (!blank) r.amount->setText(core::formatRupees(p));

    core::Paise dr = 0, cr = 0;
    int filled = 0;
    for (const Row& x : m_rows) {
        core::Paise a = 0;
        if (core::parseRupees(x.amount->text(), &a) && a > 0) { (x.side->currentIndex() == 0 ? dr : cr) += a; ++filled; }
    }
    if (blank && !(filled >= 2 && dr == cr)) { showError(tr("Enter an amount.")); return; }

    m_status->clear();
    if (dr == cr && filled >= 2) { m_narration->setFocus(); return; }

    if (i + 1 < m_rows.size()) { focusRowStart(i + 1); return; }
    const bool needCr = dr > cr;
    const int n = addRow(!needCr, qAbs(dr - cr));
    focusRowStart(n);
}

// ---------------------------------------------------------------- Bill-wise dialog
void VoucherScreen::editBillAllocations() {
    const core::Ledger* party = nullptr;
    core::Paise amount = 0;
    bool isDr = true;

    if (isInvoiceType() && m_mode != InvoiceMode::AsVoucher) {
        const Invoice inv = (m_mode == InvoiceMode::ItemInvoice) ? computeItemInvoice(false) : computeAccountingInvoice(false);
        amount = inv.total;
        isDr = partyIsDebit();
        party = (m_mode == InvoiceMode::ItemInvoice)
            ? ledgerByName(m_itemParty->text())
            : (!m_rows.isEmpty() ? ledgerByName(m_rows[0].ledger->text()) : nullptr);
    } else {
        for (const Row& r : m_rows) {
            const core::Ledger* l = ledgerByName(r.ledger->text());
            if (l && (l->groupId == "grp.debtors" || l->groupId == "grp.creditors")) {
                party = l;
                isDr = (r.side->currentIndex() == 0);
                core::parseRupees(r.amount->text(), &amount);
                break;
            }
        }
    }
    if (!party || (party->groupId != "grp.debtors" && party->groupId != "grp.creditors")) {
        QMessageBox::information(this, tr("Bill-wise Reference"),
            tr("Select a Sundry Debtor or Sundry Creditor ledger first."));
        return;
    }

    const core::Books b = core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(),
                                          QDate(2000, 1, 1), m_curDate);
    const auto openBills = core::outstandingBills(b, party->groupId == "grp.debtors");

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Bill-wise Details — %1").arg(party->name));
    dlg.setMinimumWidth(460);
    auto* form = new QFormLayout(&dlg);

    auto* refType = new QComboBox;
    refType->addItems({"Agst Ref", "New Ref", "Advance", "On Account"});
    auto* agstCombo = new QComboBox;
    for (const core::BillRow& br : openBills) {
        if (br.partyId == party->id) {
            agstCombo->addItem(QString("%1  (Due: %2 | %3)").arg(br.refName, core::formatRupees(br.pendingAmount), br.billDate.toString("dd-MMM-yy")),
                               br.refName);
        }
    }
    auto* refEdit = new QLineEdit(m_pendingBills.isEmpty() ? m_refNo->text().trimmed() : m_pendingBills[0].refName);
    auto* amtEdit = new QLineEdit(amount > 0 ? core::formatRupees(amount) : QString());

    if (!m_pendingBills.isEmpty()) {
        const int idx = refType->findText(m_pendingBills[0].refType);
        if (idx >= 0) refType->setCurrentIndex(idx);
    } else if (agstCombo->count() == 0) {
        refType->setCurrentIndex(1);
    }

    form->addRow(tr("Method of Adj."), refType);
    form->addRow(tr("Pending Bill"), agstCombo);
    form->addRow(tr("Bill / Ref Name"), refEdit);
    form->addRow(tr("Amount"), amtEdit);

    auto syncAgst = [&] {
        const bool isAgst = (refType->currentText() == "Agst Ref" && agstCombo->count() > 0);
        agstCombo->setEnabled(isAgst);
        if (isAgst) refEdit->setText(agstCombo->currentData().toString());
    };
    connect(refType, &QComboBox::currentTextChanged, &dlg, syncAgst);
    connect(agstCombo, &QComboBox::currentIndexChanged, &dlg, syncAgst);
    syncAgst();

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    core::Paise baAmt = 0;
    if (!core::parseRupees(amtEdit->text(), &baAmt) || baAmt <= 0) {
        QMessageBox::warning(this, tr("Bill Reference"), tr("Enter a valid bill amount."));
        return;
    }
    m_pendingBills = {{party->id, refType->currentText(), refEdit->text().trimmed(), baAmt, isDr}};
    showOk(tr("Bill reference set: %1 (%2)").arg(refType->currentText(), refEdit->text().trimmed()));
}

// ---------------------------------------------------------------- e-Invoice & e-Way Bill dialog
void VoucherScreen::editEInvoiceDetails() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("e-Invoice & e-Way Bill Details (Ctrl+E) — india-compliance"));
    dlg.setMinimumWidth(620);
    auto* mv = new QVBoxLayout(&dlg);
    auto* cols = new QHBoxLayout;

    auto* leftForm = new QFormLayout;
    auto* posEdit   = new QLineEdit(m_placeOfSupply);
    posEdit->setPlaceholderText(tr("e.g. 19-West Bengal"));
    auto* irnEdit   = new QLineEdit(m_irn);
    irnEdit->setPlaceholderText(tr("64-char IRN from NIC IRP"));
    auto* ackNoEdit = new QLineEdit(m_ackNo);
    auto* ackDtEdit = new QLineEdit(m_ackDate.isValid() ? m_ackDate.toString("dd-MM-yyyy") : QString());
    auto* einvStatCombo = new QComboBox;
    einvStatCombo->addItems({"", "Generated", "Cancelled"});
    einvStatCombo->setCurrentText(m_einvStatus);
    auto* ewbNoEdit = new QLineEdit(m_ewbNo);
    auto* ewbDtEdit = new QLineEdit(m_ewbDate.isValid() ? m_ewbDate.toString("dd-MM-yyyy") : QString());
    auto* ewbValEdit = new QLineEdit(m_ewbValidUpto.isValid() ? m_ewbValidUpto.toString("dd-MM-yyyy") : QString());
    auto* ewbStatCombo = new QComboBox;
    ewbStatCombo->addItems({"", "Generated", "Extended", "Cancelled"});
    ewbStatCombo->setCurrentText(m_ewbStatus);
    auto* rcmChk = new QCheckBox(tr("Reverse Charge (RCM) Applicable"));
    rcmChk->setChecked(m_isReverseCharge);
    auto* itcCombo = new QComboBox;
    itcCombo->addItems({"Eligible", "Ineligible 17(5)", "PoS Restricted"});
    itcCombo->setCurrentText(m_itcEligibility);

    leftForm->addRow(tr("Place of Supply"), posEdit);
    leftForm->addRow(tr("IRN"), irnEdit);
    leftForm->addRow(tr("IRN Status"), einvStatCombo);
    leftForm->addRow(tr("Ack No."), ackNoEdit);
    leftForm->addRow(tr("Ack Date"), ackDtEdit);
    leftForm->addRow(tr("e-Way Bill No."), ewbNoEdit);
    leftForm->addRow(tr("EWB Status"), ewbStatCombo);
    leftForm->addRow(tr("EWB Date"), ewbDtEdit);
    leftForm->addRow(tr("EWB Valid Upto"), ewbValEdit);
    leftForm->addRow(tr("ITC Eligibility"), itcCombo);
    leftForm->addRow(QString(), rcmChk);

    auto* rightForm = new QFormLayout;
    auto* subSupCombo = new QComboBox;
    subSupCombo->addItem(tr("1 - Supply"), 1);
    subSupCombo->addItem(tr("2 - Import"), 2);
    subSupCombo->addItem(tr("3 - Export"), 3);
    subSupCombo->addItem(tr("4 - Job Work"), 4);
    subSupCombo->addItem(tr("5 - For Own Use"), 5);
    subSupCombo->addItem(tr("6 - Job Work Returns"), 6);
    subSupCombo->addItem(tr("7 - Sales Return"), 7);
    subSupCombo->addItem(tr("8 - Others"), 8);
    subSupCombo->addItem(tr("9 - SKD / CKD"), 9);
    subSupCombo->addItem(tr("12 - Exhibition / Fairs"), 12);
    const int ssIdx = subSupCombo->findData(m_subSupplyType);
    if (ssIdx >= 0) subSupCombo->setCurrentIndex(ssIdx);

    auto* modeCombo = new QComboBox;
    modeCombo->addItem(tr("1 - Road"), QStringLiteral("1"));
    modeCombo->addItem(tr("2 - Rail"), QStringLiteral("2"));
    modeCombo->addItem(tr("3 - Air"), QStringLiteral("3"));
    modeCombo->addItem(tr("4 - Ship"), QStringLiteral("4"));
    const int tmIdx = modeCombo->findData(m_transMode);
    if (tmIdx >= 0) modeCombo->setCurrentIndex(tmIdx);

    auto* vehTypeCombo = new QComboBox;
    vehTypeCombo->addItem(tr("R - Regular"), QStringLiteral("R"));
    vehTypeCombo->addItem(tr("O - Over Dimensional Cargo (ODC)"), QStringLiteral("O"));
    const int vtIdx = vehTypeCombo->findData(m_vehicleType);
    if (vtIdx >= 0) vehTypeCombo->setCurrentIndex(vtIdx);

    auto* vehEdit   = new QLineEdit(m_vehicleNo);
    vehEdit->setPlaceholderText(tr("e.g. WB02AB1234"));
    auto* trnIdEdit = new QLineEdit(m_transporterId);
    trnIdEdit->setPlaceholderText(tr("15-char Transporter GSTIN / ID"));
    auto* trnEdit   = new QLineEdit(m_transporter);
    auto* docNoEdit = new QLineEdit(m_transDocNo);
    auto* docDtEdit = new QLineEdit(m_transDocDate.isValid() ? m_transDocDate.toString("dd-MM-yyyy") : QString());
    auto* distEdit  = new QLineEdit(m_distanceKm > 0 ? QString::number(m_distanceKm) : QString());
    auto* fPinEdit  = new QLineEdit(m_fromPincode.isEmpty() ? m_session->profile().pincode : m_fromPincode);
    fPinEdit->setMaxLength(6);
    auto* tPinEdit  = new QLineEdit(m_toPincode);
    tPinEdit->setMaxLength(6);

    rightForm->addRow(tr("Sub-Supply Type"), subSupCombo);
    rightForm->addRow(tr("Transport Mode"), modeCombo);
    rightForm->addRow(tr("Vehicle Type"), vehTypeCombo);
    rightForm->addRow(tr("Vehicle No."), vehEdit);
    rightForm->addRow(tr("Transporter ID"), trnIdEdit);
    rightForm->addRow(tr("Transporter Name"), trnEdit);
    rightForm->addRow(tr("LR / RR / BL No."), docNoEdit);
    rightForm->addRow(tr("LR / Doc Date"), docDtEdit);
    rightForm->addRow(tr("Distance (km)"), distEdit);
    rightForm->addRow(tr("From Pincode"), fPinEdit);
    rightForm->addRow(tr("To Pincode"), tPinEdit);

    cols->addLayout(leftForm, 1);
    cols->addSpacing(16);
    cols->addLayout(rightForm, 1);
    mv->addLayout(cols);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    if (m_editing || m_hasLastSaved) {
        auto* valBtn     = btns->addButton(tr("Validate Pre-flight"), QDialogButtonBox::ActionRole);
        auto* invJsonBtn = btns->addButton(tr("e-Inv JSON"), QDialogButtonBox::ActionRole);
        auto* ewbJsonBtn = btns->addButton(tr("EWB JSON"), QDialogButtonBox::ActionRole);
        auto* printEwbBtn= btns->addButton(tr("Print EWB PDF"), QDialogButtonBox::ActionRole);
        auto* onlineBtn  = btns->addButton(tr("Portal / API..."), QDialogButtonBox::ActionRole);

        auto buildSrc = [&]() {
            core::Voucher src = m_lastSaved;
            src.placeOfSupply = posEdit->text().trimmed();
            src.vehicleNo = vehEdit->text().trimmed().toUpper();
            src.transporter = trnEdit->text().trimmed();
            src.transporterId = trnIdEdit->text().trimmed().toUpper();
            src.transDocNo = docNoEdit->text().trimmed();
            core::parseVoucherDate(docDtEdit->text(), m_curDate, &src.transDocDate);
            src.distanceKm = distEdit->text().trimmed().toInt();
            src.subSupplyType = subSupCombo->currentData().toInt();
            src.transMode = modeCombo->currentData().toString();
            src.vehicleType = vehTypeCombo->currentData().toString();
            src.fromPincode = fPinEdit->text().trimmed();
            src.toPincode = tPinEdit->text().trimmed();
            src.isReverseCharge = rcmChk->isChecked();
            src.itcEligibility = itcCombo->currentText();
            src.irn = irnEdit->text().trimmed();
            src.ewbNo = ewbNoEdit->text().trimmed();
            return src;
        };

        QDialog* dlgPtr = &dlg;
        connect(valBtn, &QPushButton::clicked, dlgPtr, [this, dlgPtr, buildSrc] {
            const core::Voucher src = buildSrc();
            QStringList errs = core::validateEInvoice(m_booksSnapshot, m_session->manifest().companyName, m_session->profile(), src);
            errs += core::validateEwayBill(m_booksSnapshot, m_session->manifest().companyName, m_session->profile(), src);
            if (errs.isEmpty()) QMessageBox::information(dlgPtr, tr("Validation Passed"), tr("Ready for NIC e-Invoice (IRN) & e-Way Bill generation."));
            else QMessageBox::warning(dlgPtr, tr("Pre-flight Validation Warnings"), errs.join("\n• "));
        });
        auto exportOne = [this, dlgPtr, buildSrc](bool ewb) {
            const core::Voucher src = buildSrc();
            const QString def = QString("%1_%2_%3.json").arg(ewb ? "EWB" : "eInvoice", src.type).arg(src.number);
            const QString path = QFileDialog::getSaveFileName(dlgPtr, tr("Save JSON for Portal Upload"), def, tr("JSON (*.json)"));
            if (path.isEmpty()) return;
            const QByteArray json = ewb
                ? core::exportEwayBillJson(m_booksSnapshot, m_session->manifest().companyName, m_session->profile(), src)
                : core::exportEInvoiceJson(m_booksSnapshot, m_session->manifest().companyName, m_session->profile(), src);
            QFile f(path);
            if (f.open(QIODevice::WriteOnly)) {
                f.write(json);
                QMessageBox::information(dlgPtr, tr("Export JSON"), tr("Saved:\n%1").arg(path));
            }
        };
        connect(invJsonBtn,  &QPushButton::clicked, dlgPtr, [exportOne] { exportOne(false); });
        connect(ewbJsonBtn,  &QPushButton::clicked, dlgPtr, [exportOne] { exportOne(true); });
        connect(printEwbBtn, &QPushButton::clicked, dlgPtr, [this, dlgPtr, buildSrc] { printEwayBillPdf(dlgPtr, m_session, buildSrc()); });
        connect(onlineBtn,   &QPushButton::clicked, dlgPtr, [this, dlgPtr, irnEdit, ackNoEdit, ewbNoEdit, einvStatCombo, ewbStatCombo, ewbValEdit] {
            GstOnlineDialog odlg(m_session, GstOnlineDialog::Target::EInvoice, m_lastSaved.id, dlgPtr);
            odlg.exec();
            for (const core::Voucher& v : m_session->vouchers().findByDateRange(m_lastSaved.date, m_lastSaved.date)) {
                if (v.id == m_lastSaved.id) {
                    if (!v.irn.isEmpty()) irnEdit->setText(v.irn);
                    if (!v.ackNo.isEmpty()) ackNoEdit->setText(v.ackNo);
                    if (!v.ewbNo.isEmpty()) ewbNoEdit->setText(v.ewbNo);
                    if (!v.einvStatus.isEmpty()) einvStatCombo->setCurrentText(v.einvStatus);
                    if (!v.ewbStatus.isEmpty()) ewbStatCombo->setCurrentText(v.ewbStatus);
                    if (v.ewbValidUpto.isValid()) ewbValEdit->setText(v.ewbValidUpto.toString("dd-MM-yyyy"));
                    m_signedQrCode = v.signedQrCode;
                    break;
                }
            }
        });
    }
    mv->addWidget(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    m_placeOfSupply = posEdit->text().trimmed();
    m_irn = irnEdit->text().trimmed();
    m_ackNo = ackNoEdit->text().trimmed();
    m_einvStatus = einvStatCombo->currentText();
    m_ewbNo = ewbNoEdit->text().trimmed();
    m_ewbStatus = ewbStatCombo->currentText();
    m_vehicleNo = vehEdit->text().trimmed().toUpper();
    m_transporterId = trnIdEdit->text().trimmed().toUpper();
    m_transporter = trnEdit->text().trimmed();
    m_transDocNo = docNoEdit->text().trimmed();
    m_subSupplyType = subSupCombo->currentData().toInt();
    m_transMode = modeCombo->currentData().toString();
    m_vehicleType = vehTypeCombo->currentData().toString();
    m_fromPincode = fPinEdit->text().trimmed();
    m_toPincode = tPinEdit->text().trimmed();
    m_isReverseCharge = rcmChk->isChecked();
    m_itcEligibility = itcCombo->currentText();
    m_distanceKm = qMax(0, distEdit->text().trimmed().toInt());
    if (!ackDtEdit->text().trimmed().isEmpty()) core::parseVoucherDate(ackDtEdit->text(), m_curDate, &m_ackDate);
    else m_ackDate = QDate();
    if (!ewbDtEdit->text().trimmed().isEmpty()) core::parseVoucherDate(ewbDtEdit->text(), m_curDate, &m_ewbDate);
    else m_ewbDate = QDate();
    if (!ewbValEdit->text().trimmed().isEmpty()) core::parseVoucherDate(ewbValEdit->text(), m_curDate, &m_ewbValidUpto);
    else m_ewbValidUpto = QDate();
    if (!docDtEdit->text().trimmed().isEmpty()) core::parseVoucherDate(docDtEdit->text(), m_curDate, &m_transDocDate);
    else m_transDocDate = QDate();
    showOk(tr("e-Invoice / e-Way Bill compliance details updated."));
}

void VoucherScreen::editGodownBatchOrCost() {
    if (usesItemGrid()) {
        QVector<int> activeIdx;
        for (int i = 0; i < m_itemRows.size(); ++i) {
            if (!m_itemRows[i].item->text().trimmed().isEmpty()) activeIdx.push_back(i);
        }
        if (activeIdx.isEmpty()) activeIdx.push_back(0);
        if (m_itemRows.isEmpty()) return;

        const QVector<core::Godown> godowns = m_session->godowns().list();
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Godown, Batch & Expiry Details (Ctrl+K)"));
        dlg.setMinimumWidth(460);
        auto* f = new QFormLayout(&dlg);

        auto* rowPick = new QComboBox;
        for (int i : activeIdx) {
            const QString nm = m_itemRows[i].item->text().trimmed();
            rowPick->addItem(tr("Row %1: %2").arg(i + 1).arg(nm.isEmpty() ? tr("(empty)") : nm), i);
        }
        auto* godownCombo = new QComboBox;
        for (const core::Godown& g : godowns) godownCombo->addItem(g.name, g.id);
        if (godownCombo->count() == 0) godownCombo->addItem(tr("Main Location"), QStringLiteral("godown.main"));
        auto* batchEdit = new QLineEdit;
        batchEdit->setPlaceholderText(tr("Batch / Lot No. (optional)"));
        auto* expEdit = new QLineEdit;
        expEdit->setPlaceholderText(tr("DD-MM-YYYY (optional)"));
        auto* dirCombo = new QComboBox;
        dirCombo->addItem(tr("Auto (voucher default)"), -1);
        dirCombo->addItem(tr("Inward (+ Stock)"), 1);
        dirCombo->addItem(tr("Outward (- Stock)"), 0);

        auto loadRowFields = [&]() {
            const int idx = rowPick->currentData().toInt();
            const ItemRow& r = m_itemRows[idx];
            const int gIdx = godownCombo->findData(r.godownId);
            godownCombo->setCurrentIndex(gIdx >= 0 ? gIdx : 0);
            batchEdit->setText(r.batchNo);
            expEdit->setText(r.expiryDate.isValid() ? r.expiryDate.toString("dd-MM-yyyy") : QString());
            const int dIdx = dirCombo->findData(r.inwardOverride);
            dirCombo->setCurrentIndex(dIdx >= 0 ? dIdx : 0);
        };
        auto saveRowFields = [&](int idx) {
            if (idx < 0 || idx >= m_itemRows.size()) return;
            ItemRow& r = m_itemRows[idx];
            r.godownId = godownCombo->currentData().toString();
            r.batchNo = batchEdit->text().trimmed();
            r.expiryDate = QDate();
            if (!expEdit->text().trimmed().isEmpty()) core::parseVoucherDate(expEdit->text(), m_curDate, &r.expiryDate);
            r.inwardOverride = dirCombo->currentData().toInt();
        };

        int curIdx = activeIdx.first();
        loadRowFields();
        connect(rowPick, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&](int) {
            saveRowFields(curIdx);
            curIdx = rowPick->currentData().toInt();
            loadRowFields();
        });

        f->addRow(tr("Item Line"), rowPick);
        f->addRow(tr("Godown / Warehouse"), godownCombo);
        f->addRow(tr("Batch / Lot No."), batchEdit);
        f->addRow(tr("Expiry Date"), expEdit);
        if (isOrderOrInvType()) f->addRow(tr("Stock Movement"), dirCombo);

        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        f->addRow(btns);
        if (dlg.exec() != QDialog::Accepted) return;
        saveRowFields(curIdx);
        showOk(tr("Godown / Batch allocation updated."));
        return;
    }

    const QVector<core::CostCentre> centres = m_session->costCentres().list();
    if (centres.isEmpty()) {
        QMessageBox::information(this, tr("Cost Centres"),
                                 tr("No Cost Centres defined yet. Create one under Masters -> Create Master -> Cost Centre."));
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Cost Centre Allocations (Ctrl+K)"));
    dlg.setMinimumWidth(460);
    auto* v = new QVBoxLayout(&dlg);
    auto* info = new QLabel(tr("Existing allocations: %1").arg(m_costAllocs.size()));
    v->addWidget(info);

    auto* f = new QFormLayout;
    auto* ledCombo = new QComboBox;
    for (const Row& r : m_rows) {
        if (const core::Ledger* l = ledgerByName(r.ledger->text())) {
            ledCombo->addItem(l->name, l->id);
        }
    }
    if (ledCombo->count() == 0) {
        for (const core::Ledger& l : m_ledgers) ledCombo->addItem(l.name, l.id);
    }
    auto* ccCombo = new QComboBox;
    for (const core::CostCentre& c : centres) ccCombo->addItem(c.name, c.id);
    auto* amtEdit = new QLineEdit;
    amtEdit->setPlaceholderText(tr("Amount (Rupees)"));
    for (const Row& r : m_rows) {
        if (!r.amount->text().trimmed().isEmpty()) { amtEdit->setText(r.amount->text().trimmed()); break; }
    }
    f->addRow(tr("Ledger"), ledCombo);
    f->addRow(tr("Cost Centre"), ccCombo);
    f->addRow(tr("Amount"), amtEdit);
    v->addLayout(f);

    auto* btnRow = new QHBoxLayout;
    auto* addBtn = new QPushButton(tr("Add Allocation"));
    auto* clrBtn = new QPushButton(tr("Clear All"));
    auto* closeBtn = new QPushButton(tr("Done"));
    closeBtn->setDefault(true);
    btnRow->addWidget(addBtn);
    btnRow->addWidget(clrBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    v->addLayout(btnRow);

    connect(addBtn, &QPushButton::clicked, &dlg, [&]() {
        core::Paise p = 0;
        if (!core::parseRupees(amtEdit->text(), &p) || p <= 0) return;
        m_costAllocs.push_back({ledCombo->currentData().toString(), ccCombo->currentData().toString(), p});
        info->setText(tr("Existing allocations: %1").arg(m_costAllocs.size()));
    });
    connect(clrBtn, &QPushButton::clicked, &dlg, [&]() {
        m_costAllocs.clear();
        info->setText(tr("Existing allocations: 0"));
    });
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    dlg.exec();
    showOk(tr("Cost Centre allocations: %1").arg(m_costAllocs.size()));
}

// ---------------------------------------------------------------- save
void VoucherScreen::accept() {
    if (!commitDate()) { m_date->setFocus(); return; }

    core::Voucher v;
    v.type = m_type;
    v.date = m_curDate;
    v.narration = m_narration->text().trimmed();

    if (isInvoiceType() || isOrderOrInvType()) {
        v.refNo = m_refNo->text().trimmed();
    }
    if (isInvoiceType()) {
        v.supplyType = interState() ? QStringLiteral("Inter") : QStringLiteral("Intra");
        v.placeOfSupply = m_placeOfSupply;
        v.irn = m_irn;
        v.ackNo = m_ackNo;
        v.ackDate = m_ackDate;
        v.ewbNo = m_ewbNo;
        v.ewbDate = m_ewbDate;
        v.vehicleNo = m_vehicleNo;
        v.transporter = m_transporter;
        v.distanceKm = m_distanceKm;
        v.subSupplyType = m_subSupplyType;
        v.transMode = m_transMode;
        v.vehicleType = m_vehicleType;
        v.transporterId = m_transporterId;
        v.transDocNo = m_transDocNo;
        v.transDocDate = m_transDocDate;
        v.ewbValidUpto = m_ewbValidUpto;
        v.fromPincode = m_fromPincode;
        v.toPincode = m_toPincode;
        v.signedQrCode = m_signedQrCode;
        v.einvStatus = m_einvStatus;
        v.ewbStatus = m_ewbStatus;
        v.isReverseCharge = m_isReverseCharge;
        v.itcEligibility = m_itcEligibility;
        v.itcClaimPeriod = m_itcClaimPeriod;
    }

    if (usesItemGrid()) {
        if (isInvoiceType()) {
            if (!resolveLedgerField(m_itemParty, partyIsDebit())) { m_itemParty->setFocus(); return; }
            if (!resolveLedgerField(m_itemAccount, !partyIsDebit())) { m_itemAccount->setFocus(); return; }
        }
        const Invoice inv = computeItemInvoice(true);
        if (!inv.error.isEmpty()) { showError(inv.error); return; }
        v.entries = inv.entries;
        v.items = inv.items;
    } else if (isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice) {
        for (int i = 0; i < m_rows.size(); ++i) {
            const Row& r = m_rows[i];
            if (i > 0 && r.ledger->text().trimmed().isEmpty() && r.amount->text().trimmed().isEmpty()) continue;
            if (!resolveLedger(i)) { r.ledger->setFocus(); return; }
        }
        const Invoice inv = computeAccountingInvoice(true);
        if (!inv.error.isEmpty()) { showError(inv.error); return; }
        v.entries = inv.entries;
    } else {
        for (int i = 0; i < m_rows.size(); ++i) {
            const Row& r = m_rows[i];
            if (r.ledger->text().trimmed().isEmpty() && r.amount->text().trimmed().isEmpty()) continue;
            if (!resolveLedger(i)) { r.ledger->setFocus(); return; }
            core::Paise p = 0;
            if (!core::parseRupees(r.amount->text(), &p) || p == 0) {
                showError(tr("Enter a valid amount on every line."));
                r.amount->setFocus();
                return;
            }
            v.entries.push_back({ledgerByName(r.ledger->text())->id, p, r.side->currentIndex() == 0});
        }
    }

    v.bills = m_pendingBills;
    v.costs = m_costAllocs;
    if (isInvoiceType() && v.bills.isEmpty() && !v.entries.isEmpty()) {
        for (const core::VoucherEntry& e : v.entries) {
            const core::Ledger* pLed = nullptr;
            for (const core::Ledger& l : m_ledgers) if (l.id == e.ledgerId) pLed = &l;
            if (pLed && (pLed->groupId == "grp.debtors" || pLed->groupId == "grp.creditors")) {
                v.bills.push_back({pLed->id, QStringLiteral("New Ref"), v.refNo, e.amount, e.isDebit});
                break;
            }
        }
    }

    QHash<QString, core::Ledger> byId;
    for (const core::Ledger& l : m_ledgers) byId.insert(l.id, l);
    const QString problem = core::validateVoucher(v, byId);
    if (!problem.isEmpty()) { showError(problem); return; }

    if (m_warnNegCash && !m_editing) {
        for (const core::VoucherEntry& e : v.entries) {
            if (!e.isDebit && byId.value(e.ledgerId).groupId == "grp.cash") {
                const core::Paise cur = m_booksSnapshot.totals.value(e.ledgerId).closing();
                if (cur - e.amount < 0) {
                    const auto r = QMessageBox::question(this, tr("Negative Cash Warning"),
                        tr("Cash ledger \"%1\" balance (%2) will become negative (%3).\nContinue anyway?")
                            .arg(byId.value(e.ledgerId).name,
                                 core::formatBalance(cur),
                                 core::formatBalance(cur - e.amount)),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                    if (r != QMessageBox::Yes) return;
                    break;
                }
            }
        }
    }

    if (m_editing) {
        v.id = m_editId;
        v.number = m_number;
        QString uerr;
        if (!m_session->vouchers().update(v, m_origDate, &uerr)) { QMessageBox::warning(this, tr("Voucher"), uerr); return; }
        m_session->lastVoucherDate = v.date;
        m_closing = true;
        emit closeRequested();
        return;
    }

    if (!m_session->hasFinancialYear(v.date) &&
        QMessageBox::question(this, tr("New financial year"),
                              tr("There are no vouchers yet for financial year %1.\nStart books for %1 now?").arg(core::fyLabel(v.date)),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes) {
        m_date->setFocus();
        return;
    }

    QString err;
    if (!m_session->vouchers().save(v, &err)) { QMessageBox::warning(this, tr("Voucher"), err); return; }

    m_session->lastVoucherDate = v.date;
    m_lastSaved = v;
    m_hasLastSaved = true;
    loadMasters();
    clearForm();
    emit chromeChanged();
    const QString printHint = (v.type == "Payment" || v.type == "Contra") ? tr("Print Cheque") : tr("print PDF");
    showOk(tr("%1 voucher no. %2 saved. (Press Alt+P to %3)").arg(v.type).arg(v.number).arg(printHint));
    m_lastFocus = nullptr;
    if (m_skipDate) {
        if (usesItemGrid() && isInvoiceType()) m_itemParty->setFocus();
        else if (usesItemGrid() && !m_itemRows.isEmpty()) m_itemRows[0].item->setFocus();
        else if (!m_rows.isEmpty()) focusRowStart(0);
        else { m_date->setFocus(); m_date->selectAll(); }
    } else {
        m_date->setFocus();
        m_date->selectAll();
    }
}

void VoucherScreen::printCurrentOrLast() {
    if (!m_hasLastSaved) return;
    if (m_lastSaved.type == "Payment" || m_lastSaved.type == "Contra") {
        printChequePdf(this, m_session, m_lastSaved);
    } else {
        printTaxInvoicePdf(this, m_session, m_lastSaved);
    }
}

// ---------------------------------------------------------------- alteration
void VoucherScreen::populate(const core::Voucher& v) {
    m_refNo->setText(v.refNo);
    if (v.supplyType == "Inter") m_supply->setCurrentIndex(1);
    m_costAllocs = v.costs;

    if (usesItemGrid() && (!v.items.isEmpty() || isOrderOrInvType())) {
        updateModeUi();
        for (ItemRow& r : m_itemRows) { delete r.item; delete r.qty; delete r.rate; delete r.unit; delete r.disc; delete r.amount; }
        m_itemRows.clear();
        for (ItemLedgerRow& lr : m_itemLedgerRows) { delete lr.ledger; delete lr.amount; }
        m_itemLedgerRows.clear();

        if (isInvoiceType()) {
            const bool pDr = partyIsDebit();
            QVector<core::VoucherEntry> extraEntries;
            for (const core::VoucherEntry& e : v.entries) {
                const core::Ledger* led = nullptr;
                for (const core::Ledger& l : m_ledgers) if (l.id == e.ledgerId) led = &l;
                if (!led) continue;
                if (detectGstKind(led) == "IGST") m_supply->setCurrentIndex(1);
                if (e.isDebit == pDr && m_itemParty->text().isEmpty() &&
                    (led->groupId == "grp.debtors" || led->groupId == "grp.creditors" || core::isCashOrBankGroup(led->groupId))) {
                    m_itemParty->setText(led->name);
                    continue;
                }
                if (e.isDebit != pDr && m_itemAccount->text().isEmpty() &&
                    detectGstKind(led).isEmpty() && !isRoundOffLedger(led) &&
                    (led->groupId == "grp.sales" || led->groupId == "grp.purchase")) {
                    m_itemAccount->setText(led->name);
                    continue;
                }
                extraEntries.push_back(e);
            }
            for (const core::VoucherEntry& e : extraEntries) {
                const core::Ledger* led = nullptr;
                for (const core::Ledger& l : m_ledgers) if (l.id == e.ledgerId) led = &l;
                if (!led) continue;
                const core::Paise signedAmt = (e.isDebit != pDr) ? e.amount : -e.amount;
                addItemLedgerRow(led->name, signedAmt, true);
            }
            if (m_itemLedgerRows.isEmpty()) addItemLedgerRow();
        }
        for (const core::InventoryEntry& ie : v.items) {
            const int idx = addItemRow();
            const core::StockItem* sit = nullptr;
            for (const core::StockItem& it : m_stockItems) if (it.id == ie.itemId) sit = &it;
            if (sit) {
                m_itemRows[idx].item->setText(sit->name);
                for (const core::Unit& u : m_units) if (u.id == sit->unitId) m_itemRows[idx].unit->setText(u.symbol);
            }
            m_itemRows[idx].godownId = ie.godownId.isEmpty() ? QStringLiteral("godown.main") : ie.godownId;
            m_itemRows[idx].batchNo = ie.batchNo;
            m_itemRows[idx].expiryDate = ie.expiryDate;
            m_itemRows[idx].inwardOverride = ie.isInward ? 1 : 0;
            m_itemRows[idx].qty->blockSignals(true);
            m_itemRows[idx].rate->blockSignals(true);
            m_itemRows[idx].amount->blockSignals(true);
            m_itemRows[idx].qty->setText(core::formatQty(ie.qtyMilli, 3));
            m_itemRows[idx].rate->setText(core::formatRupees(ie.rate));
            m_itemRows[idx].amount->setText(core::formatRupees(ie.amount));
            m_itemRows[idx].qty->blockSignals(false);
            m_itemRows[idx].rate->blockSignals(false);
            m_itemRows[idx].amount->blockSignals(false);
        }
    } else if (isInvoiceType() && m_mode == InvoiceMode::AccountingInvoice) {
        for (Row& r : m_rows) { delete r.side; delete r.ledger; delete r.amount; }
        m_rows.clear();
        const bool pDr = partyIsDebit();
        bool partyDone = false;
        for (const core::VoucherEntry& e : v.entries) {
            const core::Ledger* led = nullptr;
            for (const core::Ledger& l : m_ledgers) if (l.id == e.ledgerId) led = &l;
            if (!led) continue;
            if (led->taxKind == "IGST") m_supply->setCurrentIndex(1);
            if (!led->taxKind.isEmpty()) continue;
            if (e.isDebit == pDr && !partyDone) {
                if (m_rows.isEmpty()) addRow(pDr, 0);
                m_rows[0].ledger->setText(led->name);
                partyDone = true;
            } else if (e.isDebit != pDr) {
                if (m_rows.isEmpty()) addRow(pDr, 0);
                const int i = addRow(!pDr, e.amount);
                m_rows[i].ledger->setText(led->name);
            }
        }
    } else {
        for (Row& r : m_rows) { delete r.side; delete r.ledger; delete r.amount; }
        m_rows.clear();
        for (const core::VoucherEntry& e : v.entries) {
            const int i = addRow(e.isDebit, e.amount);
            for (const core::Ledger& l : m_ledgers)
                if (l.id == e.ledgerId) m_rows[i].ledger->setText(l.name);
        }
    }

    m_narration->setText(v.narration);
    m_date->setText(v.date.toString("dd-MM-yyyy"));
    updateHeader();
    refreshLiveBalances();
    refreshTotals();
    m_initialSig = signature();
}

void VoucherScreen::deleteVoucher() {
    if (!m_editing) return;
    if (QMessageBox::question(this, tr("Delete voucher"), tr("Delete this voucher permanently?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString err;
    if (!m_session->vouchers().remove(m_editId, m_origDate, &err)) { QMessageBox::warning(this, tr("Delete voucher"), err); return; }
    m_closing = true;
    emit closeRequested();
}

// ---------------------------------------------------------------- Invoice computations
void VoucherScreen::removeLastRow() {
    if (m_rows.size() <= 1) return;
    Row r = m_rows.takeLast();
    delete r.side; delete r.ledger; delete r.amount;
}

VoucherScreen::Invoice VoucherScreen::computeAccountingInvoice(bool strict) const {
    Invoice inv;
    if (m_rows.isEmpty()) return inv;
    const bool pDr = partyIsDebit();
    const QString dir = (m_type == "Sales" || m_type == "CreditNote") ? "Output" : "Input";

    const core::Ledger* party = ledgerByName(m_rows[0].ledger->text());
    QVector<core::VoucherEntry> lines;
    for (int i = 1; i < m_rows.size(); ++i) {
        const QString name = m_rows[i].ledger->text().trimmed();
        core::Paise a = 0;
        const bool amountOk = core::parseRupees(m_rows[i].amount->text(), &a) && a > 0;
        const core::Ledger* l = name.isEmpty() ? nullptr : ledgerByName(name);
        if (!l || !amountOk) {
            if (strict && (!name.isEmpty() || !m_rows[i].amount->text().trimmed().isEmpty()))
                inv.error = tr("Complete line %1: choose a ledger and enter the amount.").arg(i);
            continue;
        }
        lines.push_back({l->id, a, !pDr});
        inv.total += a;
        if (m_autoGst && (l->groupId == "grp.sales" || l->groupId == "grp.purchase") && l->gstRateBp > 0) {
            const core::GstAmounts g = core::gstOn(a, l->gstRateBp, interState());
            inv.taxable += a;
            inv.cgst += g.cgst; inv.sgst += g.sgst; inv.igst += g.igst;
        }
    }
    if (!inv.error.isEmpty()) return inv;

    auto taxLine = [&](const char* kind, core::Paise amount) {
        if (amount <= 0) return;
        for (const core::Ledger& l : m_ledgers)
            if (l.taxKind == kind && l.taxDir == dir) {
                lines.push_back({l.id, amount, !pDr});
                inv.total += amount;
                return;
            }
        inv.error = tr("No \"%1 %2\" ledger found. Create one under Duties & Taxes (Tax type %2, %1).").arg(dir, kind);
    };
    taxLine("CGST", inv.cgst);
    taxLine("SGST", inv.sgst);
    taxLine("IGST", inv.igst);
    if (!inv.error.isEmpty()) return inv;

    if (strict && !party) { inv.error = tr("Select the party ledger on the first line."); return inv; }
    if (strict && lines.isEmpty()) { inv.error = tr("Add at least one item line."); return inv; }
    if (party && inv.total > 0) inv.entries.push_back({party->id, inv.total, pDr});
    inv.entries += lines;
    return inv;
}

VoucherScreen::Invoice VoucherScreen::computeItemInvoice(bool strict) const {
    Invoice inv;
    const bool pDr = partyIsDebit();
    const bool defInward = (m_type == "Purchase" || m_type == "CreditNote" || m_type == "ReceiptNote" ||
                            m_type == "PurchaseOrder" || m_type == "StockJournal" || m_type == "PhysicalStock");
    const QString dir = (m_type == "Sales" || m_type == "CreditNote") ? "Output" : "Input";

    const core::Ledger* party = ledgerByName(m_itemParty->text());
    const core::Ledger* acct = ledgerByName(m_itemAccount->text());

    core::Paise itemSubtotal = 0, autoCgst = 0, autoSgst = 0, autoIgst = 0;
    for (int i = 0; i < m_itemRows.size(); ++i) {
        const ItemRow& r = m_itemRows[i];
        const QString name = r.item->text().trimmed();
        if (name.isEmpty() && r.amount->text().trimmed().isEmpty()) continue;

        const core::StockItem* item = stockItemByName(name);
        core::MilliQty qty = 0;
        core::Paise rate = 0;
        core::Paise amt = 0;
        const bool qtyOk = core::parseQty(r.qty->text(), &qty) && qty > 0;
        const bool rateOk = r.rate->text().trimmed().isEmpty() || (core::parseRupees(r.rate->text(), &rate) && rate >= 0);
        const bool amtOk = core::parseRupees(r.amount->text(), &amt) && amt > 0;
        if (!item || !qtyOk || !rateOk || !amtOk) {
            if (strict) inv.error = tr("Complete stock item line %1 (item, qty > 0, amount > 0).").arg(i + 1);
            continue;
        }
        if (rate == 0 && qty > 0) rate = core::divRoundHalfUp(amt * 1000, qty);
        const bool isInw = (r.inwardOverride == -1) ? defInward : (r.inwardOverride == 1);
        inv.items.push_back({item->id, qty, rate, amt, isInw,
                             r.godownId.isEmpty() ? QStringLiteral("godown.main") : r.godownId,
                             r.batchNo, r.expiryDate});
        itemSubtotal += amt;
        inv.total += amt;

        if (m_autoGst && isInvoiceType()) {
            const int effRateBp = effectiveItemGstBp(item, acct);
            if (effRateBp > 0) {
                const core::GstAmounts g = core::gstOn(amt, effRateBp, interState());
                autoCgst += g.cgst; autoSgst += g.sgst; autoIgst += g.igst;
            }
        }
    }
    inv.taxable = itemSubtotal;
    if (!inv.error.isEmpty()) return inv;

    if (isOrderOrInvType()) {
        if (strict && inv.items.isEmpty()) { inv.error = tr("Add at least one stock item."); return inv; }
        return inv;
    }

    if (strict && !party) { inv.error = tr("Select the Party A/c ledger."); return inv; }
    if (strict && !acct)  { inv.error = tr("Select the Purchase / Sales ledger."); return inv; }
    if (strict && inv.items.isEmpty()) { inv.error = tr("Add at least one stock item."); return inv; }

    QVector<core::VoucherEntry> lines;
    if (acct && itemSubtotal > 0) lines.push_back({acct->id, itemSubtotal, !pDr});

    bool hasManualCgst = false, hasManualSgst = false, hasManualIgst = false;
    for (int i = 0; i < m_itemLedgerRows.size(); ++i) {
        const ItemLedgerRow& lr = m_itemLedgerRows[i];
        const QString lname = lr.ledger->text().trimmed();
        const QString atxt = lr.amount->text().trimmed();
        if (lname.isEmpty() && atxt.isEmpty()) continue;

        const core::Ledger* l = lname.isEmpty() ? nullptr : ledgerByName(lname);
        core::Paise signedAmt = 0;
        const bool amtOk = parseSignedRupeesOrPercent(atxt, itemSubtotal, &signedAmt);
        if (!l || !amtOk) {
            if (strict) inv.error = tr("Complete additional ledger line %1 (CGST / SGST / Round Off).").arg(i + 1);
            continue;
        }
        const QString kind = detectGstKind(l);
        if (kind == "CGST") { hasManualCgst = true; inv.cgst += signedAmt; }
        else if (kind == "SGST") { hasManualSgst = true; inv.sgst += signedAmt; }
        else if (kind == "IGST") { hasManualIgst = true; inv.igst += signedAmt; }

        if (signedAmt > 0) {
            lines.push_back({l->id, signedAmt, !pDr});
            inv.total += signedAmt;
        } else if (signedAmt < 0) {
            lines.push_back({l->id, -signedAmt, pDr});
            inv.total += signedAmt;
        }
    }
    if (!inv.error.isEmpty()) return inv;

    auto taxLine = [&](const char* kind, core::Paise amount) {
        if (amount <= 0) return;
        for (const core::Ledger& l : m_ledgers)
            if ((l.taxKind == kind || detectGstKind(&l) == kind) && (l.taxDir == dir || l.taxDir.isEmpty())) {
                lines.push_back({l.id, amount, !pDr});
                inv.total += amount;
                return;
            }
        inv.error = tr("No \"%1 %2\" ledger found.").arg(dir, kind);
    };
    if (!hasManualCgst) { inv.cgst = autoCgst; taxLine("CGST", autoCgst); }
    if (!hasManualSgst) { inv.sgst = autoSgst; taxLine("SGST", autoSgst); }
    if (!hasManualIgst) { inv.igst = autoIgst; taxLine("IGST", autoIgst); }
    if (!inv.error.isEmpty()) return inv;

    if (party && inv.total > 0) inv.entries.push_back({party->id, inv.total, pDr});
    inv.entries += lines;
    return inv;
}
