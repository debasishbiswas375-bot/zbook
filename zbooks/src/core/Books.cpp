#include "core/Books.h"
#include "core/Tax.h"

namespace core {

Paise StockTotals::closeRate() const {
    const MilliQty cq = closeQty();
    if (cq <= 0) return 0;
    return divRoundHalfUp(closeVal() * 1000, cq);
}

bool Books::isUnder(const QString& groupId, const QString& ancestorId) const {
    QString g = groupId;
    for (int guard = 0; !g.isEmpty() && guard < 64; ++guard) {
        if (g == ancestorId) return true;
        g = groupById.value(g).parentId;
    }
    return false;
}

bool Books::isStockUnder(const QString& stockGroupId, const QString& ancestorId) const {
    QString g = stockGroupId;
    for (int guard = 0; !g.isEmpty() && guard < 64; ++guard) {
        if (g == ancestorId) return true;
        g = stockGroupById.value(g).parentId;
    }
    return false;
}

LedgerTotals Books::groupTotals(const QString& groupId) const {
    LedgerTotals t;
    for (const Ledger& l : ledgers) {
        if (!isUnder(l.groupId, groupId)) continue;
        const LedgerTotals lt = totals.value(l.id);
        t.opening += lt.opening; t.debit += lt.debit; t.credit += lt.credit;
    }
    return t;
}

Books Books::load(IGroupRepository& g, ILedgerRepository& l, IVoucherRepository& v,
                  const QDate& from, const QDate& to,
                  IStockGroupRepository* sgRepo, IUnitRepository* unRepo, IStockItemRepository* siRepo,
                  IGodownRepository* gdRepo, ICostCentreRepository* ccRepo) {
    Books b;
    b.from = from;
    b.to = to;
    b.groups = g.list();
    b.ledgers = l.list();
    for (const Group& x : b.groups) b.groupById.insert(x.id, x);
    for (const Ledger& x : b.ledgers) {
        b.ledgerById.insert(x.id, x);
        LedgerTotals t;
        t.opening = x.openingIsDebit ? x.openingBalance : -x.openingBalance;
        b.totals.insert(x.id, t);
    }

    // Track weighted-average stock valuation up to `to`.
    struct RunningStock {
        MilliQty qty = 0;
        Paise    val = 0;
        MilliQty inQty = 0;
        Paise    inVal = 0;
        MilliQty outQty = 0;
        Paise    outVal = 0;
        Paise    outCost = 0;
        MilliQty openQty = 0;
        Paise    openVal = 0;
    };
    QHash<QString, RunningStock> runStock;
    Paise initialStockOpeningVal = 0;

    if (sgRepo && unRepo && siRepo) {
        b.stockGroups = sgRepo->list();
        b.units = unRepo->list();
        b.stockItems = siRepo->list();
        for (const StockGroup& sg : b.stockGroups) b.stockGroupById.insert(sg.id, sg);
        for (const Unit& un : b.units) b.unitById.insert(un.id, un);
        for (const StockItem& it : b.stockItems) {
            b.stockItemById.insert(it.id, it);
            RunningStock rs;
            rs.qty = it.openingQtyMilli;
            rs.val = (it.openingQtyMilli > 0 && it.openingRate > 0)
                         ? divRoundHalfUp(it.openingQtyMilli * it.openingRate, 1000) : 0;
            rs.openQty = rs.qty;
            rs.openVal = rs.val;
            runStock.insert(it.id, rs);
            initialStockOpeningVal += rs.val;
        }
    }
    if (gdRepo) {
        b.godowns = gdRepo->list();
        for (const Godown& gd : b.godowns) b.godownById.insert(gd.id, gd);
    }
    if (ccRepo) {
        b.costCentres = ccRepo->list();
        for (const CostCentre& cc : b.costCentres) b.costCentreById.insert(cc.id, cc);
    }

    b.allVouchers = v.findByDateRange(QDate(2000, 1, 1), to);
    bool enteredPeriod = false;
    for (const Voucher& vo : b.allVouchers) {
        const bool inPeriod = vo.date >= from;
        if (inPeriod && !enteredPeriod) {
            // Snapshot running stock at period start (`from`).
            for (auto it = runStock.begin(); it != runStock.end(); ++it) {
                it->openQty = it->qty;
                it->openVal = it->val;
            }
            enteredPeriod = true;
        }

        for (const VoucherEntry& e : vo.entries) {
            auto it = b.totals.find(e.ledgerId);
            if (it == b.totals.end()) continue;
            if (!inPeriod)        it->opening += e.isDebit ? e.amount : -e.amount;
            else if (e.isDebit)   it->debit += e.amount;
            else                  it->credit += e.amount;
        }
        if (!Voucher::isOrderType(vo.type)) {
            for (const InventoryEntry& ie : vo.items) {
                auto st = runStock.find(ie.itemId);
                if (st == runStock.end()) continue;
                if (ie.isInward) {
                    st->qty += ie.qtyMilli;
                    st->val += ie.amount;
                    if (inPeriod) { st->inQty += ie.qtyMilli; st->inVal += ie.amount; }
                } else {
                    Paise cost = 0;
                    if (st->qty > 0 && st->val > 0) {
                        const MilliQty used = qMin(st->qty, ie.qtyMilli);
                        cost = divRoundHalfUp(st->val * used, st->qty);
                    }
                    st->qty -= ie.qtyMilli;
                    st->val = qMax<Paise>(0, st->val - cost);
                    if (inPeriod) { st->outQty += ie.qtyMilli; st->outVal += ie.amount; st->outCost += cost; }
                }
            }
        }
        if (inPeriod) b.periodVouchers.push_back(vo);
    }

    if (!enteredPeriod) {
        for (auto it = runStock.begin(); it != runStock.end(); ++it) {
            it->openQty = it->qty;
            it->openVal = it->val;
        }
    }

    for (const StockItem& item : b.stockItems) {
        const RunningStock& rs = runStock.value(item.id);
        const Unit u = b.unitById.value(item.unitId);
        StockTotals st;
        st.itemId = item.id;
        st.name = item.name;
        st.groupId = item.groupId;
        st.unitSymbol = u.symbol;
        st.hsn = item.hsn;
        st.decimals = u.decimals;
        st.openQty = rs.openQty;
        st.openVal = rs.openVal;
        st.inQty = rs.inQty;
        st.inVal = rs.inVal;
        st.outQty = rs.outQty;
        st.outVal = rs.outVal;
        st.outCost = rs.outCost;
        b.stockTotals.insert(item.id, st);
        b.openingStockValue += st.openVal;
        b.closingStockValue += st.closeVal();
    }

    for (const Ledger& x : b.ledgers) {          // profit & loss ledgers restart at zero each period
        const QString nat = b.natureOf(x);
        if (nat == "Income" || nat == "Expense") {
            LedgerTotals& t = b.totals[x.id];
            b.priorProfitSigned += t.opening;
            t.opening = 0;
        }
    }
    // Prior periods' net stock change (closing - initial opening) was part of prior periods' P&L.
    b.priorProfitSigned -= (b.openingStockValue - initialStockOpeningVal);
    return b;
}

} // namespace core
