#include "ui/ReportScreens.h"
#include <QTableWidget>
#include "core/Money.h"
#include "core/Reports.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"
#include "ui/ExtendedReports.h"
#include "ui/VoucherScreen.h"

// ================================================================ Trial Balance / Group Summary
TrialBalanceScreen::TrialBalanceScreen(storage::CompanySession* s, const QString& groupId, QWidget* parent)
    : ReportScreen(s, parent), m_group(groupId) {}

QString TrialBalanceScreen::title() const {
    if (m_group.isEmpty()) return tr("Trial Balance");
    core::Group g;
    return m_session->groups().find(m_group, &g) ? tr("Group Summary - %1").arg(g.name) : tr("Group Summary");
}

void TrialBalanceScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::trialBalance(b, m_group);
    setHeaders({tr("Particulars"), tr("Opening Balance"), tr("Debit"), tr("Credit"), tr("Closing Balance")}, {0});
    m_table->setRowCount(rows.size() + 1);

    core::Paise open = 0, dr = 0, cr = 0, close = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.text, r.bold, false, r.target);
        put(i, 1, core::formatBalance(r.t.opening), r.bold, true, r.target);
        put(i, 2, amountText(r.t.debit), r.bold, true, r.target);
        put(i, 3, amountText(r.t.credit), r.bold, true, r.target);
        put(i, 4, core::formatBalance(r.t.closing()), r.bold, true, r.target);
        open += r.t.opening; dr += r.t.debit; cr += r.t.credit; close += r.t.closing();
    }
    const int t = rows.size();
    put(t, 0, tr("Grand Total"), true);
    put(t, 1, core::formatBalance(open), true, true);
    put(t, 2, amountText(dr), true, true);
    put(t, 3, amountText(cr), true, true);
    put(t, 4, core::formatBalance(close), true, true);
}

void TrialBalanceScreen::drill(const QString& target) {
    if (target.startsWith("group:"))       emit openScreen(new TrialBalanceScreen(m_session, target.mid(6)));
    else if (target.startsWith("ledger:")) emit openScreen(new LedgerAccountScreen(m_session, target.mid(7)));
    else if (target == "stock:summary")    emit openScreen(new StockSummaryScreen(m_session));
}

// ================================================================ Ledger account
LedgerAccountScreen::LedgerAccountScreen(storage::CompanySession* s, const QString& ledgerId, QWidget* parent)
    : ReportScreen(s, parent), m_ledger(ledgerId) {}

QString LedgerAccountScreen::title() const {
    core::Ledger l;
    return m_session->ledgers().find(m_ledger, &l) ? tr("Ledger - %1").arg(l.name) : tr("Ledger");
}

void LedgerAccountScreen::reload() {
    const core::Books b = loadBooks();
    const auto lines = core::ledgerAccount(b, m_ledger);
    m_vouchers.clear();
    for (const core::Voucher& v : b.periodVouchers) m_vouchers.insert(v.id, v);

    setHeaders({tr("Date"), tr("Particulars"), tr("Vch Type"), tr("Vch No."), tr("Debit"), tr("Credit")}, {1});
    m_table->setRowCount(lines.size() + 3);

    const core::LedgerTotals t = b.totals.value(m_ledger);
    put(0, 1, tr("Opening Balance"), true);
    put(0, 4, t.opening > 0 ? amountText(t.opening) : QString(), true, true);
    put(0, 5, t.opening < 0 ? amountText(-t.opening) : QString(), true, true);

    core::Paise dr = 0, cr = 0;
    for (int i = 0; i < lines.size(); ++i) {
        const auto& l = lines[i];
        const QString tgt = "voucher:" + l.voucherId;
        put(i + 1, 0, l.date.toString("d-MMM-yy"), false, false, tgt);
        put(i + 1, 1, l.particulars, false, false, tgt);
        put(i + 1, 2, l.type, false, false, tgt);
        put(i + 1, 3, QString::number(l.number), false, true, tgt);
        put(i + 1, 4, amountText(l.debit), false, true, tgt);
        put(i + 1, 5, amountText(l.credit), false, true, tgt);
        dr += l.debit; cr += l.credit;
    }
    const int tot = lines.size() + 1;
    put(tot, 1, tr("Current Total"), true);
    put(tot, 4, amountText(dr), true, true);
    put(tot, 5, amountText(cr), true, true);
    const core::Paise close = t.opening + dr - cr;
    put(tot + 1, 1, tr("Closing Balance"), true);
    put(tot + 1, 4, close > 0 ? amountText(close) : QString(), true, true);
    put(tot + 1, 5, close < 0 ? amountText(-close) : QString(), true, true);
}

void LedgerAccountScreen::drill(const QString& target) {
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

// ================================================================ Day Book
DayBookScreen::DayBookScreen(storage::CompanySession* s, QWidget* parent) : ReportScreen(s, parent) {}

void DayBookScreen::reload() {
    const core::Books b = loadBooks();
    m_vouchers.clear();
    setHeaders({tr("Date"), tr("Particulars"), tr("Vch Type"), tr("Vch No."), tr("Debit Amount"), tr("Credit Amount")}, {1});
    m_table->setRowCount(b.periodVouchers.size());
    for (int i = 0; i < b.periodVouchers.size(); ++i) {
        const core::Voucher& v = b.periodVouchers[i];
        m_vouchers.insert(v.id, v);
        // Tally lists a voucher against the party side: Cr for Receipt, Purchase and Credit Note, else Dr.
        const bool debitSide = !(v.type == "Receipt" || v.type == "Purchase" || v.type == "CreditNote");
        QStringList names;
        core::Paise total = 0;
        for (const core::VoucherEntry& e : v.entries)
            if (e.isDebit == debitSide) { names << b.ledgerById.value(e.ledgerId).name; total += e.amount; }
        const QString tgt = "voucher:" + v.id;
        put(i, 0, v.date.toString("d-MMM-yy"), false, false, tgt);
        put(i, 1, names.join(", "), false, false, tgt);
        put(i, 2, v.type, false, false, tgt);
        put(i, 3, QString::number(v.number), false, true, tgt);
        put(i, 4, debitSide ? amountText(total) : QString(), false, true, tgt);
        put(i, 5, debitSide ? QString() : amountText(total), false, true, tgt);
    }
}

void DayBookScreen::drill(const QString& target) {
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

// ================================================================ Profit & Loss / Balance Sheet
TwoSidedScreen::TwoSidedScreen(storage::CompanySession* s, bool bs, QWidget* parent) : ReportScreen(s, parent), m_bs(bs) {}

void TwoSidedScreen::reload() {
    const core::Books b = loadBooks();
    const core::TwoSided ts = m_bs ? core::balanceSheet(b) : core::profitAndLoss(b);
    const QString span = m_bs
        ? tr("as at %1").arg(m_session->periodTo.toString("d-MMM-yy"))
        : tr("%1 to %2").arg(m_session->periodFrom.toString("d-MMM-yy"), m_session->periodTo.toString("d-MMM-yy"));
    setHeaders({m_bs ? tr("Liabilities") : tr("Particulars"), span,
                m_bs ? tr("Assets") : tr("Particulars"), span}, {0, 2});
    const int n = qMax(ts.left.size(), ts.right.size());
    // The last row on both sides is "Total"; leave a filler row above it.
    m_table->setRowCount(n > 0 ? n + 1 : 0);
    for (int i = 0; i < n; ++i) {
        const int row = (i == n - 1) ? n : i;
        if (i < ts.left.size() && !ts.left[i].blank) {
            const auto& r = ts.left[i];
            put(row, 0, r.text, r.bold, false, r.target);
            put(row, 1, core::formatRupees(r.amount), r.bold, true, r.target);
        }
        if (i < ts.right.size() && !ts.right[i].blank) {
            const auto& r = ts.right[i];
            put(row, 2, r.text, r.bold, false, r.target);
            put(row, 3, core::formatRupees(r.amount), r.bold, true, r.target);
        }
    }
    if (n > 0) setSpacerRow(n - 1);
}

void TwoSidedScreen::drill(const QString& target) {
    if (target.startsWith("group:"))    emit openScreen(new TrialBalanceScreen(m_session, target.mid(6)));
    else if (target == "stock:summary") emit openScreen(new StockSummaryScreen(m_session));
}

// ================================================================ GST Summary
void GstSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const core::GstSummary g = core::gstSummary(b);
    setHeaders({tr("Particulars"), tr("Taxable Value"), tr("CGST"), tr("SGST"), tr("IGST"), tr("Total Tax")}, {0});
    m_table->setRowCount(3);
    auto line = [&](int r, const QString& label, const core::GstLine& l, bool showTaxable, bool bold) {
        put(r, 0, label, bold);
        put(r, 1, showTaxable ? core::formatRupees(l.taxable) : QString(), bold, true);
        put(r, 2, core::formatRupees(l.cgst), bold, true);
        put(r, 3, core::formatRupees(l.sgst), bold, true);
        put(r, 4, core::formatRupees(l.igst), bold, true);
        put(r, 5, core::formatRupees(l.tax()), bold, true);
    };
    line(0, tr("Outward supplies (Sales) - GST collected"), g.outward, true, false);
    line(1, tr("Inward supplies (Purchase) - input tax credit"), g.inward, true, false);
    line(2, tr("GST payable (collected less input credit)"), g.net(), false, true);
}

// ================================================================ TDS Summary
void TdsSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::tdsSummary(b);
    setHeaders({tr("TDS ledger"), tr("Section"), tr("Rate %"), tr("Deducted"), tr("Deposited / adjusted"), tr("Payable")}, {0});
    m_table->setRowCount(rows.size() + 1);
    core::Paise ded = 0, paid = 0, pay = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        const QString tgt = "ledger:" + r.ledgerId;
        put(i, 0, r.name, false, false, tgt);
        put(i, 1, r.section, false, false, tgt);
        put(i, 2, r.rateBp > 0 ? core::formatRatePercent(r.rateBp) : QString(), false, true, tgt);
        put(i, 3, core::formatRupees(r.deducted), false, true, tgt);
        put(i, 4, core::formatRupees(r.paid), false, true, tgt);
        put(i, 5, core::formatRupees(r.payable), false, true, tgt);
        ded += r.deducted; paid += r.paid; pay += r.payable;
    }
    const int t = rows.size();
    put(t, 0, tr("Total"), true);
    put(t, 3, core::formatRupees(ded), true, true);
    put(t, 4, core::formatRupees(paid), true, true);
    put(t, 5, core::formatRupees(pay), true, true);
}

void TdsSummaryScreen::drill(const QString& target) {
    if (target.startsWith("ledger:")) emit openScreen(new LedgerAccountScreen(m_session, target.mid(7)));
}
