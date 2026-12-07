#pragma once
#include <QDate>
#include <QHash>
#include <QVector>
#include "core/Models.h"
#include "core/Repository.h"

namespace core {

// Signed convention everywhere in reports: Debit = positive, Credit = negative.
struct LedgerTotals {
    Paise opening = 0;   // balance brought forward at the start of the period
    Paise debit = 0;     // period debits
    Paise credit = 0;    // period credits
    Paise closing() const { return opening + debit - credit; }
    bool isZero() const { return opening == 0 && debit == 0 && credit == 0; }
};

struct StockTotals {
    QString  itemId;
    QString  name;
    QString  groupId;
    QString  unitSymbol;
    QString  hsn;
    int      decimals = 2;
    MilliQty openQty = 0;
    Paise    openVal = 0;
    MilliQty inQty = 0;
    Paise    inVal = 0;
    MilliQty outQty = 0;
    Paise    outVal = 0;   // invoice outward value
    Paise    outCost = 0;  // weighted-average COGS value

    MilliQty closeQty() const { return openQty + inQty - outQty; }
    Paise    closeVal() const {
        const MilliQty cq = closeQty();
        if (cq <= 0) return 0;
        return qMax<Paise>(0, openVal + inVal - outCost);
    }
    Paise    closeRate() const;
    bool     isZero() const { return openQty == 0 && inQty == 0 && outQty == 0; }
};

// Everything the reports need for one period [from, to]: masters + all vouchers up to `to`,
// already totalled per ledger and per stock item.
class Books {
public:
    static Books load(IGroupRepository& groups, ILedgerRepository& ledgers, IVoucherRepository& vouchers,
                      const QDate& from, const QDate& to,
                      IStockGroupRepository* stockGroups = nullptr,
                      IUnitRepository* units = nullptr,
                      IStockItemRepository* stockItems = nullptr,
                      IGodownRepository* godowns = nullptr,
                      ICostCentreRepository* costCentres = nullptr);

    QDate from, to;
    QVector<Group> groups;
    QVector<Ledger> ledgers;
    QHash<QString, Group> groupById;
    QHash<QString, Ledger> ledgerById;
    QHash<QString, LedgerTotals> totals;      // by ledger id
    QVector<Voucher> allVouchers;             // vouchers dated up to `to`, oldest first
    QVector<Voucher> periodVouchers;          // vouchers dated within [from, to], oldest first
    Paise priorProfitSigned = 0;              // Dr positive: a past PROFIT is negative

    // Inventory state (empty if stock repositories are omitted)
    QVector<StockGroup> stockGroups;
    QVector<Unit> units;
    QVector<StockItem> stockItems;
    QVector<Godown> godowns;
    QVector<CostCentre> costCentres;
    QHash<QString, StockGroup> stockGroupById;
    QHash<QString, Unit> unitById;
    QHash<QString, StockItem> stockItemById;
    QHash<QString, Godown> godownById;
    QHash<QString, CostCentre> costCentreById;
    QHash<QString, StockTotals> stockTotals;  // by item id
    Paise openingStockValue = 0;
    Paise closingStockValue = 0;

    QString natureOf(const Ledger& l) const { return groupById.value(l.groupId).nature; }
    bool isUnder(const QString& groupId, const QString& ancestorId) const;
    bool isStockUnder(const QString& stockGroupId, const QString& ancestorId) const;
    LedgerTotals groupTotals(const QString& groupId) const;
};

} // namespace core
