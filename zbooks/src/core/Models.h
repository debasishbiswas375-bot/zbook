#pragma once
#include <QDate>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace core {

// Money is ALWAYS stored as whole paise (integer). Never use float/double for accounts.
using Paise = qint64;
// Quantities are stored in milli-units (1.000 = 1000) to avoid floating-point drift.
using MilliQty = qint64;

struct Group  { QString id; QString name; QString parentId; QString nature; };  // nature: Asset/Liability/Income/Expense

struct Ledger {
    QString id;                // stable ID (never the name - names can be renamed)
    QString name;
    QString groupId;
    Paise   openingBalance = 0;
    bool    openingIsDebit = true;
    // --- tax set-up ---
    int     gstRateBp = 0;     // rate in basis points: 18% = 1800. Used by Sales/Purchase ledgers (GST) and TDS ledgers
    QString taxKind;           // Duties & Taxes ledgers: "CGST", "SGST", "IGST" or "TDS"; otherwise ""
    QString taxDir;            // "Output" (collected on sales) or "Input" (paid on purchases)
    QString taxSection;        // TDS section, e.g. "194C"
    QString gstin;             // party ledgers
    QString pan;
};

struct StockGroup {
    QString id;
    QString name;
    QString parentId;
};

struct Unit {
    QString id;
    QString symbol;            // e.g. "Nos", "Kg", "Box"
    QString formalName;        // e.g. "Numbers", "Kilograms"
    int     decimals = 2;
};

struct StockItem {
    QString  id;
    QString  name;
    QString  groupId;
    QString  unitId;
    QString  hsn;
    int      gstRateBp = 0;
    MilliQty openingQtyMilli = 0;
    Paise    openingRate = 0;  // per whole unit, in paise
};

struct VoucherEntry { QString ledgerId; Paise amount = 0; bool isDebit = true; };

struct InventoryEntry {
    QString  itemId;
    MilliQty qtyMilli = 0;
    Paise    rate = 0;         // per whole unit, in paise
    Paise    amount = 0;
    bool     isInward = false; // true for Purchase / CreditNote (sales return); false for Sales / DebitNote
};

struct BillAllocation {
    QString ledgerId;          // Sundry Debtor or Sundry Creditor ledger
    QString refType;           // "New Ref", "Agst Ref", "Advance", "On Account"
    QString refName;           // invoice / bill reference
    Paise   amount = 0;
    bool    isDebit = true;
};

struct Voucher {
    QString id;
    QString type;              // Contra, Payment, Receipt, Journal, Sales, Purchase, CreditNote, DebitNote
    qint64  number = 0;
    QDate   date;
    QString narration;
    QString supplyType;        // "Intra", "Inter", or ""
    QString refNo;             // supplier invoice / original invoice no.
    QDate   refDate;
    QDate   bankDate;          // Bank Reconciliation date (invalid = unreconciled)
    QVector<VoucherEntry> entries;
    QVector<InventoryEntry> items;
    QVector<BillAllocation> bills;

    // Double-entry rule: total debits must equal total credits.
    bool isBalanced() const {
        if (entries.size() < 2) return false;
        Paise dr = 0, cr = 0;
        for (const auto& e : entries) (e.isDebit ? dr : cr) += e.amount;
        return dr == cr && dr > 0;
    }
};

} // namespace core
