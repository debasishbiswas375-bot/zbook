#include "ui/VoucherScreen.h"
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QStringListModel>
#include <QTimer>
#include <QVBoxLayout>
#include "core/Books.h"
#include "core/FinancialYear.h"
#include "core/Money.h"
#include "core/Reports.h"
#include "core/Tax.h"
#include "core/VoucherRules.h"
#include "storage/CompanySession.h"
#include "ui/CreateLedgerScreen.h"
#include "ui/InvoicePrint.h"
#include "ui/StockMasterScreens.h"

namespace {
const char* kRole = "zRole";
const char* kRowIdx = "zRow";
enum Role {
    RSide = 0, RLedger = 1, RAmount = 2,
    RDate = 10, RNarration = 11, RSupply = 12, RRefNo = 13,
    RItemParty = 20, RItemAccount = 21, RItemName = 22, RItemQty = 23, RItemRate = 24, RItemAmount = 25
};
} // namespace

VoucherScreen::VoucherScreen(storage::CompanySession* session, const QString& type, QWidget* parent)
    : Screen(parent), m_session(session), m_type(type) {
    m_curDate = m_session->lastVoucherDate.isValid() ? m_session->lastVoucherDate : QDate::currentDate();
    buildUi();
    loadMasters();
    if (isInvoiceType() && !m_stockItems.isEmpty()) m_itemMode = true;
    clearForm();
}

VoucherScreen::VoucherScreen(storage::CompanySession* session, const core::Voucher& v, QWidget* parent)
    : Screen(parent), m_session(session), m_type(v.type) {
    m_editing = true;
    m_editId = v.id;
    m_origDate = v.date;
    m_number = v.number;
    m_curDate = v.date;
    m_itemMode = !v.items.isEmpty();
    m_pendingBills = v.bills;
    m_lastSaved = v;
    m_hasLastSaved = true;
    buildUi();
    loadMasters();
    clearForm();
    populate(v);
}

void VoucherScreen::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 16, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("formBox");
    box->setFixedWidth(840);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 12);
    v->setSpacing(0);

    m_header = new QLabel;
    m_header->setObjectName("gatewayHeader");
    m_header->setAlignment(Qt::AlignCenter);
    v->addWidget(m_header);

    auto* top = new QHBoxLayout;
    top->setContentsMargins(20, 10, 20, 4);
    m_date = new QLineEdit;
    m_date->setFixedWidth(120);
    m_weekday = new QLabel;
    top->addWidget(new QLabel(tr("Date")));
    top->addWidget(m_date);
    top->addWidget(m_weekday);
    top->addStretch(1);

    m_refLabel = new QLabel(tr("Ref No."));
    m_refNo = new QLineEdit;
    m_refNo->setFixedWidth(120);
    m_refNo->setPlaceholderText(tr("optional"));
    top->addWidget(m_refLabel);
    top->addWidget(m_refNo);
    top->addSpacing(8);

    m_supplyLabel = new QLabel(tr("Supply"));
    m_supply = new QComboBox;
    m_supply->addItems({tr("Within state (CGST + SGST)"), tr("Other state (IGST)")});
    top->addWidget(m_supplyLabel);
    top->addWidget(m_supply);
    v->addLayout(top);

    // ---- Item Invoice Header (Party + Sales/Purchase Ledger) ----
    m_itemHeaderHost = new QWidget;
    auto* ih = new QFormLayout(m_itemHeaderHost);
    ih->setContentsMargins(20, 6, 20, 6);
    ih->setVerticalSpacing(6);
    m_itemParty = new QLineEdit;
    m_itemPartyModel = new QStringListModel(m_itemParty);
    auto* pc = new QCompleter(m_itemPartyModel, m_itemParty);
    pc->setCaseSensitivity(Qt::CaseInsensitive);
    pc->setFilterMode(Qt::MatchContains);
    m_itemParty->setCompleter(pc);

    m_itemAccount = new QLineEdit;
    m_itemAccountModel = new QStringListModel(m_itemAccount);
    auto* ac = new QCompleter(m_itemAccountModel, m_itemAccount);
    ac->setCaseSensitivity(Qt::CaseInsensitive);
    ac->setFilterMode(Qt::MatchContains);
    m_itemAccount->setCompleter(ac);

    ih->addRow(tr("Party A/c Name"), m_itemParty);
    ih->addRow(tr("Sales / Purchase A/c"), m_itemAccount);
    v->addWidget(m_itemHeaderHost);

    // ---- Item Invoice Grid ----
    m_itemGridHost = new QWidget;
    m_itemGrid = new QGridLayout(m_itemGridHost);
    m_itemGrid->setContentsMargins(20, 4, 20, 4);
    m_itemGrid->setSpacing(6);
    m_itemGrid->setColumnStretch(0, 1);
    m_itemGrid->setColumnMinimumWidth(1, 100);
    m_itemGrid->setColumnMinimumWidth(2, 120);
    m_itemGrid->setColumnMinimumWidth(3, 140);
    m_itemGrid->addWidget(new QLabel(tr("Name of Item")), 0, 0);
    auto* qh = new QLabel(tr("Quantity")); qh->setAlignment(Qt::AlignRight); m_itemGrid->addWidget(qh, 0, 1);
    auto* rh = new QLabel(tr("Rate"));     rh->setAlignment(Qt::AlignRight); m_itemGrid->addWidget(rh, 0, 2);
    auto* ah = new QLabel(tr("Amount"));   ah->setAlignment(Qt::AlignRight); m_itemGrid->addWidget(ah, 0, 3);
    v->addWidget(m_itemGridHost);

    // ---- Accounting Grid ----
    m_gridHost = new QWidget;
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(20, 4, 20, 4);
    m_grid->setSpacing(6);
    m_grid->setColumnStretch(1, 1);
    m_grid->setColumnMinimumWidth(0, 80);
    m_grid->setColumnMinimumWidth(2, 170);
    m_grid->addWidget(new QLabel(tr("Dr / Cr")), 0, 0);
    m_grid->addWidget(new QLabel(tr("Particulars")), 0, 1);
    auto* amtHead = new QLabel(tr("Amount"));
    amtHead->setAlignment(Qt::AlignRight);
    m_grid->addWidget(amtHead, 0, 2);
    v->addWidget(m_gridHost);

    m_totals = new QLabel;
    m_totals->setObjectName("voucherTotals");
    m_totals->setAlignment(Qt::AlignRight);
    m_totals->setContentsMargins(20, 4, 20, 4);
    v->addWidget(m_totals);

    auto* nl = new QFormLayout;
    nl->setContentsMargins(20, 4, 20, 4);
    m_narration = new QLineEdit;
    nl->addRow(tr("Narration"), m_narration);
    v->addLayout(nl);

    m_status = new QLabel;
    m_status->setContentsMargins(20, 2, 20, 0);
    v->addWidget(m_status);

    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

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
    connect(m_supply, &QComboBox::currentIndexChanged, this, [this] { refreshTotals(); });
    connect(m_itemAccount, &QLineEdit::textChanged, this, [this] { refreshTotals(); });
}

// ---------------------------------------------------------------- chrome
QList<ButtonSpec> VoucherScreen::buttons() {
    QList<ButtonSpec> b;
    if (!m_editing) {
        auto typeBtn = [this](const char* key, const QString& label, const char* type) {
            return ButtonSpec{QString::fromLatin1(key), label, QKeySequence(QString::fromLatin1(key)),
                              [this, type] { setType(QString::fromLatin1(type)); }};
        };
        b << typeBtn("F4",     tr("Contra"),      "Contra")
          << typeBtn("F5",     tr("Payment"),     "Payment")
          << typeBtn("F6",     tr("Receipt"),     "Receipt")
          << typeBtn("F7",     tr("Journal"),     "Journal")
          << typeBtn("F8",     tr("Sales"),       "Sales")
          << typeBtn("F9",     tr("Purchase"),    "Purchase")
          << typeBtn("Alt+F6", tr("Credit Note"), "CreditNote")
          << typeBtn("Alt+F5", tr("Debit Note"),  "DebitNote");
    }
    if (isInvoiceType()) {
        b.push_back(ButtonSpec{"Ctrl+H", m_itemMode ? tr("Acct Mode") : tr("Item Mode"),
                               QKeySequence("Ctrl+H"), [this] { toggleItemMode(); }});
    }
    if (isInvoiceType() || m_type == "Payment" || m_type == "Receipt") {
        b.push_back(ButtonSpec{"Alt+B", tr("Bill Ref"), QKeySequence("Alt+B"), [this] { editBillAllocations(); }});
    }
    b.push_back(ButtonSpec{"Alt+C", tr("Create Ledger"), QKeySequence("Alt+C"),
                           [this] { emit openScreen(new CreateLedgerScreen(m_session)); }});
    if (m_itemMode) {
        b.push_back(ButtonSpec{"Alt+I", tr("Create Item"), QKeySequence("Alt+I"),
                               [this] { emit openScreen(new StockItemScreen(m_session)); }});
    }
    if (isInvoiceType() && (m_editing || m_hasLastSaved)) {
        b.push_back(ButtonSpec{"Alt+P", tr("Print PDF"), QKeySequence("Alt+P"), [this] { printCurrentOrLast(); }});
    }
    b.push_back(ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }});
    if (m_editing) {
        b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { deleteVoucher(); }});
    }
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}

void VoucherScreen::onShown() {
    loadMasters();
    for (Row& r : m_rows) updateCompleter(r);
    updateItemCompleters();
    if (m_lastFocus) m_lastFocus->setFocus();
    else { m_date->setFocus(); m_date->selectAll(); }
}

bool VoucherScreen::confirmClose() {
    if (m_closing || !dirty()) return true;
    return QMessageBox::question(this, tr("Voucher"), tr("Discard this voucher?"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

// ---------------------------------------------------------------- state
void VoucherScreen::loadMasters() {
    m_ledgers = m_session->ledgers().list();
    m_stockItems = m_session->stockItems().list();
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
    if (!inv) m_itemMode = false;
    m_refLabel->setVisible(inv);
    m_refNo->setVisible(inv);
    m_supplyLabel->setVisible(inv);
    m_supply->setVisible(inv);

    m_itemHeaderHost->setVisible(inv && m_itemMode);
    m_itemGridHost->setVisible(inv && m_itemMode);
    m_gridHost->setVisible(!inv || !m_itemMode);
}

void VoucherScreen::toggleItemMode() {
    if (!isInvoiceType()) return;
    if (dirty() && QMessageBox::question(this, tr("Change Mode"),
                                         tr("Switching between Item Invoice and Accounting Invoice clears entered lines. Continue?"),
                                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    m_itemMode = !m_itemMode;
    clearForm();
    emit chromeChanged();
    if (m_itemMode) m_itemParty->setFocus();
    else if (!m_rows.isEmpty()) m_rows[0].ledger->setFocus();
}

QString VoucherScreen::signature() const {
    QString s = m_date->text().trimmed() + "|" + m_refNo->text().trimmed() + "|" + m_narration->text().trimmed();
    if (m_itemMode) {
        s += "|I|" + m_itemParty->text().trimmed() + "|" + m_itemAccount->text().trimmed();
        for (const ItemRow& r : m_itemRows)
            s += "|" + r.item->text().trimmed() + ":" + r.qty->text().trimmed() + ":" + r.rate->text().trimmed() + ":" + r.amount->text().trimmed();
    } else {
        for (const Row& r : m_rows)
            s += "|" + QString::number(r.side->currentIndex()) + ":" + r.ledger->text().trimmed() + ":" + r.amount->text().trimmed();
    }
    return s;
}

bool VoucherScreen::dirty() const {
    if (m_editing) return signature() != m_initialSig;
    if (!m_narration->text().trimmed().isEmpty() || !m_refNo->text().trimmed().isEmpty()) return true;
    if (m_itemMode) {
        if (!m_itemParty->text().trimmed().isEmpty() || !m_itemAccount->text().trimmed().isEmpty()) return true;
        for (const ItemRow& r : m_itemRows)
            if (!r.item->text().trimmed().isEmpty() || !r.amount->text().trimmed().isEmpty()) return true;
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
    if (isInvoiceType() && !m_stockItems.isEmpty()) m_itemMode = true;
    else if (!isInvoiceType()) m_itemMode = false;
    m_pendingBills.clear();
    clearForm();
    emit chromeChanged();
    m_lastFocus = nullptr;
    m_date->setFocus();
    m_date->selectAll();
}

void VoucherScreen::clearForm() {
    for (Row& r : m_rows) { delete r.side; delete r.ledger; delete r.amount; }
    m_rows.clear();
    for (ItemRow& r : m_itemRows) { delete r.item; delete r.qty; delete r.rate; delete r.amount; }
    m_itemRows.clear();

    m_refNo->clear();
    m_itemParty->clear();
    m_itemAccount->clear();
    m_narration->clear();
    m_status->clear();
    m_supply->setCurrentIndex(0);
    if (!m_editing) m_pendingBills.clear();
    updateModeUi();

    if (m_itemMode) {
        updateItemCompleters();
        addItemRow();
    } else {
        addRow(firstRowIsDebit(), 0);
    }
    m_date->setText(m_curDate.toString("dd-MM-yyyy"));
    updateHeader();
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
    auto* comp = new QCompleter(r.model, r.ledger);
    comp->setCaseSensitivity(Qt::CaseInsensitive);
    comp->setFilterMode(Qt::MatchContains);
    r.ledger->setCompleter(comp);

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
    connect(r.side, &QComboBox::currentIndexChanged, this, [this, i] {
        if (i < m_rows.size()) { updateCompleter(m_rows[i]); refreshTotals(); }
    });
    m_rows.push_back(r);
    updateCompleter(m_rows.last());
    if (i == 0 && m_type != "Journal" && !m_editing) m_rows[0].side->setEnabled(false);
    if (isInvoiceType()) {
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
    r.qty = new QLineEdit;
    r.qty->setAlignment(Qt::AlignRight);
    r.qty->setPlaceholderText("1");
    r.rate = new QLineEdit;
    r.rate->setAlignment(Qt::AlignRight);
    r.rate->setPlaceholderText("0.00");
    r.amount = new QLineEdit;
    r.amount->setAlignment(Qt::AlignRight);
    r.amount->setPlaceholderText("0.00");

    r.model = new QStringListModel(r.item);
    auto* comp = new QCompleter(r.model, r.item);
    comp->setCaseSensitivity(Qt::CaseInsensitive);
    comp->setFilterMode(Qt::MatchContains);
    r.item->setCompleter(comp);

    const struct { QWidget* w; int role; } parts[] = {
        {r.item, RItemName}, {r.qty, RItemQty}, {r.rate, RItemRate}, {r.amount, RItemAmount}
    };
    for (const auto& p : parts) {
        p.w->setProperty(kRole, p.role);
        p.w->setProperty(kRowIdx, i);
        p.w->installEventFilter(this);
    }
    m_itemGrid->addWidget(r.item, i + 1, 0);
    m_itemGrid->addWidget(r.qty, i + 1, 1);
    m_itemGrid->addWidget(r.rate, i + 1, 2);
    m_itemGrid->addWidget(r.amount, i + 1, 3);

    connect(r.qty,  &QLineEdit::textChanged, this, [this, i] { recalcItemRowAmount(i); });
    connect(r.rate, &QLineEdit::textChanged, this, [this, i] { recalcItemRowAmount(i); });
    connect(r.amount, &QLineEdit::textChanged, this, [this] { refreshTotals(); });

    m_itemRows.push_back(r);
    updateItemCompleters();
    return i;
}

void VoucherScreen::removeLastItemRow() {
    if (m_itemRows.size() <= 1) return;
    ItemRow r = m_itemRows.takeLast();
    delete r.item; delete r.qty; delete r.rate; delete r.amount;
}

void VoucherScreen::recalcItemRowAmount(int i) {
    if (i < 0 || i >= m_itemRows.size()) return;
    ItemRow& r = m_itemRows[i];
    core::MilliQty qty = 0;
    core::Paise rate = 0;
    if (core::parseQty(r.qty->text(), &qty) && qty > 0 &&
        core::parseRupees(r.rate->text(), &rate) && rate >= 0) {
        const core::Paise amt = core::divRoundHalfUp(qty * rate, 1000);
        r.amount->blockSignals(true);
        r.amount->setText(core::formatRupees(amt));
        r.amount->blockSignals(false);
    }
    refreshTotals();
}

void VoucherScreen::updateCompleter(Row& r) {
    QStringList names;
    const bool isDr = r.side->currentIndex() == 0;
    for (const core::Ledger& l : m_ledgers)
        if (core::ledgerAllowed(m_type, isDr, l.groupId) && !(isInvoiceType() && !l.taxKind.isEmpty())) names << l.name;
    r.model->setStringList(names);
}

void VoucherScreen::updateItemCompleters() {
    QStringList partyNames, accountNames, itemNames;
    const bool pDr = partyIsDebit();
    for (const core::Ledger& l : m_ledgers) {
        if (core::ledgerAllowed(m_type, pDr, l.groupId)) partyNames << l.name;
        if (core::ledgerAllowed(m_type, !pDr, l.groupId) && l.taxKind.isEmpty()) accountNames << l.name;
    }
    for (const core::StockItem& it : m_stockItems) itemNames << it.name;
    m_itemPartyModel->setStringList(partyNames);
    m_itemAccountModel->setStringList(accountNames);
    for (ItemRow& r : m_itemRows) r.model->setStringList(itemNames);
}

void VoucherScreen::updateHeader() {
    const qint64 no = m_editing ? m_number : m_session->vouchers().nextNumber(m_type, m_curDate);
    const QString modeTag = isInvoiceType() ? (m_itemMode ? tr(" [Item Invoice]") : tr(" [Accounting]")) : QString();
    m_header->setText(m_editing ? tr("%1 Voucher%2 (Alteration)     No. %3").arg(m_type, modeTag).arg(no)
                                : tr("%1 Voucher%2     No. %3").arg(m_type, modeTag).arg(no));
    m_weekday->setText(tr("%1   (FY %2)").arg(QLocale::c().dayName(m_curDate.dayOfWeek()), core::fyLabel(m_curDate)));
}

void VoucherScreen::refreshTotals() {
    if (isInvoiceType()) {
        const Invoice inv = m_itemMode ? computeItemInvoice(false) : computeAccountingInvoice(false);
        if (!m_itemMode && !m_rows.isEmpty()) {
            m_rows[0].amount->blockSignals(true);
            m_rows[0].amount->setText(inv.total > 0 ? core::formatRupees(inv.total) : QString());
            m_rows[0].amount->blockSignals(false);
        }
        QString t = tr("Taxable  %1").arg(core::formatRupees(inv.taxable));
        if (inv.cgst) t += tr("      CGST  %1").arg(core::formatRupees(inv.cgst));
        if (inv.sgst) t += tr("      SGST  %1").arg(core::formatRupees(inv.sgst));
        if (inv.igst) t += tr("      IGST  %1").arg(core::formatRupees(inv.igst));
        t += tr("      Invoice total  %1").arg(core::formatRupees(inv.total));
        m_totals->setText(t);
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
    if (m_type == "Journal") r.side->setFocus(); else r.ledger->setFocus();
}

bool VoucherScreen::eventFilter(QObject* w, QEvent* e) {
    if (e->type() == QEvent::FocusIn) {
        if (auto* wid = qobject_cast<QWidget*>(w)) m_lastFocus = wid;
        if (auto* le = qobject_cast<QLineEdit*>(w)) QTimer::singleShot(0, le, &QLineEdit::selectAll);
    } else if (e->type() == QEvent::ShortcutOverride) {
        auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_A && (k->modifiers() & Qt::ControlModifier)) { e->ignore(); return true; }
    } else if (e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            handleEnter(qobject_cast<QWidget*>(w));
            return true;
        }
    }
    return Screen::eventFilter(w, e);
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
    if (isInvoiceType() && !found->taxKind.isEmpty()) {
        showError(tr("GST ledgers are added automatically from the item / account GST rate."));
        return false;
    }
    edit->setText(found->name);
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
    m_status->clear();
    return true;
}

void VoucherScreen::handleEnter(QWidget* w) {
    if (!w) return;
    const int role = w->property(kRole).toInt();
    const int i = w->property(kRowIdx).isValid() ? w->property(kRowIdx).toInt() : -1;
    switch (role) {
    case RDate:
        if (commitDate()) {
            if (isInvoiceType()) m_refNo->setFocus();
            else focusRowStart(0);
        }
        break;
    case RRefNo:
        m_supply->setFocus();
        break;
    case RSupply:
        if (m_itemMode) m_itemParty->setFocus();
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
            m_narration->setFocus();
            break;
        }
        if (resolveStockItem(i)) m_itemRows[i].qty->setFocus();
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
        if (isInvoiceType()) {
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
    if (isInvoiceType()) {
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
    // Identify party ledger & total amount
    const core::Ledger* party = nullptr;
    core::Paise amount = 0;
    bool isDr = true;

    if (isInvoiceType()) {
        const Invoice inv = m_itemMode ? computeItemInvoice(false) : computeAccountingInvoice(false);
        amount = inv.total;
        isDr = partyIsDebit();
        party = m_itemMode ? ledgerByName(m_itemParty->text())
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
        refType->setCurrentIndex(1); // New Ref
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

// ---------------------------------------------------------------- save
void VoucherScreen::accept() {
    if (!commitDate()) { m_date->setFocus(); return; }

    core::Voucher v;
    v.type = m_type;
    v.date = m_curDate;
    v.narration = m_narration->text().trimmed();

    if (isInvoiceType()) {
        v.supplyType = interState() ? QStringLiteral("Inter") : QStringLiteral("Intra");
        v.refNo = m_refNo->text().trimmed();
        if (m_itemMode) {
            if (!resolveLedgerField(m_itemParty, partyIsDebit())) { m_itemParty->setFocus(); return; }
            if (!resolveLedgerField(m_itemAccount, !partyIsDebit())) { m_itemAccount->setFocus(); return; }
            const Invoice inv = computeItemInvoice(true);
            if (!inv.error.isEmpty()) { showError(inv.error); return; }
            v.entries = inv.entries;
            v.items = inv.items;
        } else {
            for (int i = 0; i < m_rows.size(); ++i) {
                const Row& r = m_rows[i];
                if (i > 0 && r.ledger->text().trimmed().isEmpty() && r.amount->text().trimmed().isEmpty()) continue;
                if (!resolveLedger(i)) { r.ledger->setFocus(); return; }
            }
            const Invoice inv = computeAccountingInvoice(true);
            if (!inv.error.isEmpty()) { showError(inv.error); return; }
            v.entries = inv.entries;
        }
        v.bills = m_pendingBills;
        if (v.bills.isEmpty() && !v.entries.isEmpty()) {
            const core::Ledger* pLed = nullptr;
            for (const core::Ledger& l : m_ledgers) if (l.id == v.entries[0].ledgerId) pLed = &l;
            if (pLed && (pLed->groupId == "grp.debtors" || pLed->groupId == "grp.creditors")) {
                v.bills.push_back({pLed->id, QStringLiteral("New Ref"), v.refNo, v.entries[0].amount, v.entries[0].isDebit});
            }
        }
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
        v.bills = m_pendingBills;
    }

    QHash<QString, core::Ledger> byId;
    for (const core::Ledger& l : m_ledgers) byId.insert(l.id, l);
    const QString problem = core::validateVoucher(v, byId);
    if (!problem.isEmpty()) { showError(problem); return; }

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
    clearForm();
    emit chromeChanged();
    showOk(tr("%1 voucher no. %2 saved. (Press Alt+P to print PDF)").arg(v.type).arg(v.number));
    m_lastFocus = nullptr;
    m_date->setFocus();
    m_date->selectAll();
}

void VoucherScreen::printCurrentOrLast() {
    if (m_hasLastSaved) printTaxInvoicePdf(this, m_session, m_lastSaved);
}

// ---------------------------------------------------------------- alteration
void VoucherScreen::populate(const core::Voucher& v) {
    m_refNo->setText(v.refNo);
    if (v.supplyType == "Inter") m_supply->setCurrentIndex(1);

    if (isInvoiceType() && !v.items.isEmpty()) {
        m_itemMode = true;
        updateModeUi();
        for (ItemRow& r : m_itemRows) { delete r.item; delete r.qty; delete r.rate; delete r.amount; }
        m_itemRows.clear();

        const bool pDr = partyIsDebit();
        for (const core::VoucherEntry& e : v.entries) {
            const core::Ledger* led = nullptr;
            for (const core::Ledger& l : m_ledgers) if (l.id == e.ledgerId) led = &l;
            if (!led) continue;
            if (led->taxKind == "IGST") m_supply->setCurrentIndex(1);
            if (!led->taxKind.isEmpty()) continue;
            if (e.isDebit == pDr && m_itemParty->text().isEmpty()) m_itemParty->setText(led->name);
            else if (e.isDebit != pDr && m_itemAccount->text().isEmpty()) m_itemAccount->setText(led->name);
        }
        for (const core::InventoryEntry& ie : v.items) {
            const int idx = addItemRow();
            const core::StockItem* sit = nullptr;
            for (const core::StockItem& it : m_stockItems) if (it.id == ie.itemId) sit = &it;
            if (sit) m_itemRows[idx].item->setText(sit->name);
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
    } else if (isInvoiceType()) {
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
        if ((l->groupId == "grp.sales" || l->groupId == "grp.purchase") && l->gstRateBp > 0) {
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
    const bool isInward = (m_type == "Purchase" || m_type == "CreditNote");
    const QString dir = (m_type == "Sales" || m_type == "CreditNote") ? "Output" : "Input";

    const core::Ledger* party = ledgerByName(m_itemParty->text());
    const core::Ledger* acct = ledgerByName(m_itemAccount->text());

    core::Paise itemSubtotal = 0;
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
        inv.items.push_back({item->id, qty, rate, amt, isInward});
        itemSubtotal += amt;
        inv.total += amt;

        const int effRateBp = (item->gstRateBp > 0) ? item->gstRateBp : (acct ? acct->gstRateBp : 0);
        if (effRateBp > 0) {
            const core::GstAmounts g = core::gstOn(amt, effRateBp, interState());
            inv.taxable += amt;
            inv.cgst += g.cgst; inv.sgst += g.sgst; inv.igst += g.igst;
        }
    }
    if (!inv.error.isEmpty()) return inv;

    if (strict && !party) { inv.error = tr("Select the Party A/c ledger."); return inv; }
    if (strict && !acct)  { inv.error = tr("Select the Sales / Purchase A/c ledger."); return inv; }
    if (strict && inv.items.isEmpty()) { inv.error = tr("Add at least one stock item."); return inv; }

    QVector<core::VoucherEntry> lines;
    if (acct && itemSubtotal > 0) lines.push_back({acct->id, itemSubtotal, !pDr});

    auto taxLine = [&](const char* kind, core::Paise amount) {
        if (amount <= 0) return;
        for (const core::Ledger& l : m_ledgers)
            if (l.taxKind == kind && l.taxDir == dir) {
                lines.push_back({l.id, amount, !pDr});
                inv.total += amount;
                return;
            }
        inv.error = tr("No \"%1 %2\" ledger found.").arg(dir, kind);
    };
    taxLine("CGST", inv.cgst);
    taxLine("SGST", inv.sgst);
    taxLine("IGST", inv.igst);
    if (!inv.error.isEmpty()) return inv;

    if (party && inv.total > 0) inv.entries.push_back({party->id, inv.total, pDr});
    inv.entries += lines;
    return inv;
}
