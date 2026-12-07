#pragma once
#include <QHash>
#include <QString>
#include "core/FinancialYear.h"
#include "core/Models.h"

namespace core {

inline bool isCashOrBankGroup(const QString& groupId) {
    return groupId == "grp.cash" || groupId == "grp.bank" || groupId == "grp.bankod";
}

// Which ledgers may appear on which side of which voucher type (Tally's rules):
//  Payment   : Cr = cash/bank (or a tax ledger, for TDS), Dr = others
//  Receipt   : Dr = cash/bank (or loans/advances), Cr = others
//  Contra    : cash/bank only      Journal: never cash/bank
//  Sales     : Dr = customer/cash/bank, Cr = sales + taxes + other income
//  Purchase  : Cr = supplier/cash/bank, Dr = purchases + taxes + expenses
//  CreditNote: Cr = customer/cash/bank, Dr = sales + taxes + other income (reverses Sales)
//  DebitNote : Dr = supplier/cash/bank, Cr = purchases + taxes + expenses (reverses Purchase)
inline bool ledgerAllowed(const QString& type, bool isDebit, const QString& g) {
    const bool cb = isCashOrBankGroup(g);
    if (type == "Journal") return !cb;
    if (type == "Contra")  return cb;
    if (type == "Payment") return isDebit ? !cb : (cb || g == "grp.taxes");
    if (type == "Receipt") return isDebit ? (cb || g == "grp.loansadv") : !cb;
    if (type == "Sales")
        return isDebit ? (g == "grp.debtors" || cb)
                       : (g == "grp.sales" || g == "grp.taxes" || g == "grp.indirectinc" || g == "grp.directinc");
    if (type == "Purchase")
        return isDebit ? (g == "grp.purchase" || g == "grp.taxes" || g == "grp.directexp" || g == "grp.indirectexp")
                       : (g == "grp.creditors" || cb);
    if (type == "CreditNote")
        return isDebit ? (g == "grp.sales" || g == "grp.taxes" || g == "grp.indirectinc" || g == "grp.directinc")
                       : (g == "grp.debtors" || cb);
    if (type == "DebitNote")
        return isDebit ? (g == "grp.creditors" || cb)
                       : (g == "grp.purchase" || g == "grp.taxes" || g == "grp.directexp" || g == "grp.indirectexp");
    return true;
}

// Returns "" when the voucher is acceptable, otherwise a message for the user.
inline QString validateVoucher(const Voucher& v, const QHash<QString, Ledger>& ledgersById) {
    if (!v.date.isValid()) return QStringLiteral("Enter a valid date.");
    if (Voucher::isOrderType(v.type) || Voucher::isInventoryOnlyType(v.type)) {
        if (v.items.isEmpty()) return QStringLiteral("Add at least one stock item line.");
        for (const InventoryEntry& ie : v.items) {
            if (ie.qtyMilli <= 0) return QStringLiteral("Item quantity must be greater than zero.");
            if (ie.amount <= 0) return QStringLiteral("Item amount must be greater than zero.");
        }
        return {};
    }
    if (v.entries.size() < 2) return QStringLiteral("A voucher needs at least two lines.");

    Paise dr = 0, cr = 0;
    bool cashBankDr = false, cashBankCr = false;
    for (const VoucherEntry& e : v.entries) {
        const auto it = ledgersById.constFind(e.ledgerId);
        if (it == ledgersById.constEnd()) return QStringLiteral("Choose a valid ledger on every line.");
        if (e.amount <= 0) return QStringLiteral("Amount must be greater than zero on every line.");
        if (!ledgerAllowed(v.type, e.isDebit, it->groupId))
            return QStringLiteral("\"%1\" cannot be used on the %2 side of a %3 voucher.")
                       .arg(it->name, e.isDebit ? "Dr" : "Cr", v.type);
        (e.isDebit ? dr : cr) += e.amount;
        if (isCashOrBankGroup(it->groupId)) (e.isDebit ? cashBankDr : cashBankCr) = true;
    }
    if (v.type == "Payment" && !cashBankCr) return QStringLiteral("A Payment voucher needs a cash or bank ledger on the credit side.");
    if (v.type == "Receipt" && !cashBankDr) return QStringLiteral("A Receipt voucher needs a cash or bank ledger on the debit side.");
    if (dr != cr)
        return QStringLiteral("Debit and credit totals are not equal (Dr %1, Cr %2 paise).").arg(dr).arg(cr);
    return {};
}

} // namespace core
