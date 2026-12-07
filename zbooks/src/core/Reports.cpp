#include "core/Reports.h"
#include <QStringList>
#include <algorithm>
#include "core/Tax.h"
#include "core/VoucherRules.h"

namespace core {

namespace {

struct Item { QString id, name; Paise amount; QString target; };

void padToSameLength(QVector<ReportRow>& a, QVector<ReportRow>& b) {
    ReportRow blank; blank.blank = true;
    while (a.size() < b.size()) a.push_back(blank);
    while (b.size() < a.size()) b.push_back(blank);
}

ReportRow row(const QString& text, Paise amount, const QString& target = QString(), bool bold = false) {
    ReportRow r; r.text = text; r.amount = amount; r.target = target; r.bold = bold; return r;
}

void addItems(QVector<ReportRow>& side, const QVector<Item>& items) {
    for (const Item& i : items) side.push_back(row(i.name, i.amount, i.target.isEmpty() ? ("group:" + i.id) : i.target));
}

Paise sum(const QVector<Item>& v) { Paise s = 0; for (const Item& i : v) s += i.amount; return s; }

} // namespace

TwoSided profitAndLoss(const Books& b, Paise* grossOut, Paise* netOut) {
    QVector<Item> tradeL, tradeR, pnlL, pnlR;
    if (b.openingStockValue > 0) {
        tradeL.push_back({"", "Opening Stock", b.openingStockValue, "stock:summary"});
    }
    for (const Group& g : b.groups) {
        if (!g.parentId.isEmpty()) continue;
        const LedgerTotals t = b.groupTotals(g.id);
        if (g.nature == "Expense") {
            const Paise amt = t.debit - t.credit;
            if (amt == 0) continue;
            ((g.id == "grp.purchase" || g.id == "grp.directexp") ? tradeL : pnlL).push_back({g.id, g.name, amt, {}});
        } else if (g.nature == "Income") {
            const Paise amt = t.credit - t.debit;
            if (amt == 0) continue;
            ((g.id == "grp.sales" || g.id == "grp.directinc") ? tradeR : pnlR).push_back({g.id, g.name, amt, {}});
        }
    }
    if (b.closingStockValue > 0) {
        tradeR.push_back({"", "Closing Stock", b.closingStockValue, "stock:summary"});
    }

    TwoSided r;
    // ---- trading part ----
    addItems(r.left, tradeL);
    addItems(r.right, tradeR);
    const Paise gross = sum(tradeR) - sum(tradeL);                  // profit positive
    padToSameLength(r.left, r.right);
    if (gross >= 0) r.left.push_back(row("Gross Profit c/o", gross, QString(), true));
    else            r.right.push_back(row("Gross Loss c/o", -gross, QString(), true));
    padToSameLength(r.left, r.right);
    const Paise tradeTotal = sum(tradeL) + (gross >= 0 ? gross : 0);
    r.left.push_back(row("Total", tradeTotal, QString(), true));
    r.right.push_back(row("Total", tradeTotal, QString(), true));

    // ---- profit & loss part ----
    if (gross >= 0) r.right.push_back(row("Gross Profit b/f", gross, QString(), true));
    else            r.left.push_back(row("Gross Loss b/f", -gross, QString(), true));
    addItems(r.left, pnlL);
    addItems(r.right, pnlR);
    const Paise net = gross + sum(pnlR) - sum(pnlL);
    padToSameLength(r.left, r.right);
    if (net >= 0) r.left.push_back(row("Net Profit", net, QString(), true));
    else          r.right.push_back(row("Net Loss", -net, QString(), true));
    padToSameLength(r.left, r.right);
    const Paise plTotal = (gross < 0 ? -gross : 0) + sum(pnlL) + (net >= 0 ? net : 0);
    r.left.push_back(row("Total", plTotal, QString(), true));
    r.right.push_back(row("Total", plTotal, QString(), true));
    r.leftTotal = r.rightTotal = plTotal;

    if (grossOut) *grossOut = gross;
    if (netOut) *netOut = net;
    return r;
}

TwoSided balanceSheet(const Books& b) {
    Paise net = 0;
    profitAndLoss(b, nullptr, &net);

    TwoSided r;
    for (const Group& g : b.groups) {
        if (!g.parentId.isEmpty()) continue;
        const Paise closing = b.groupTotals(g.id).closing();
        if (closing == 0) continue;
        if (g.nature == "Liability")      r.left.push_back(row(g.name, -closing, "group:" + g.id));
        else if (g.nature == "Asset")     r.right.push_back(row(g.name, closing, "group:" + g.id));
    }
    if (b.closingStockValue > 0) {
        r.right.push_back(row("Closing Stock", b.closingStockValue, "stock:summary"));
    }
    const Paise plAccount = -b.priorProfitSigned + net;              // credit (profit) positive
    if (plAccount != 0) r.left.push_back(row("Profit & Loss A/c", plAccount, QString(), true));

    for (const ReportRow& x : r.left)  r.leftTotal += x.amount;
    for (const ReportRow& x : r.right) r.rightTotal += x.amount;
    const Paise diff = r.leftTotal - r.rightTotal;                   // opening balances that don't tally
    if (diff > 0)      { r.right.push_back(row("Difference in Opening Balances", diff, QString(), true)); r.rightTotal += diff; }
    else if (diff < 0) { r.left.push_back(row("Difference in Opening Balances", -diff, QString(), true)); r.leftTotal += -diff; }

    padToSameLength(r.left, r.right);
    r.left.push_back(row("Total", r.leftTotal, QString(), true));
    r.right.push_back(row("Total", r.rightTotal, QString(), true));
    return r;
}

QVector<TbRow> trialBalance(const Books& b, const QString& parentGroupId) {
    QVector<TbRow> out;
    for (const Group& g : b.groups) {
        if (g.parentId != parentGroupId) continue;
        const LedgerTotals t = b.groupTotals(g.id);
        if (t.isZero()) continue;
        TbRow r; r.text = g.name; r.target = "group:" + g.id; r.isGroup = true; r.bold = true; r.t = t;
        out.push_back(r);
    }
    if (!parentGroupId.isEmpty()) {
        for (const Ledger& l : b.ledgers) {
            if (l.groupId != parentGroupId) continue;
            const LedgerTotals t = b.totals.value(l.id);
            if (t.isZero()) continue;
            TbRow r; r.text = l.name; r.target = "ledger:" + l.id; r.t = t;
            out.push_back(r);
        }
        return out;
    }
    if (b.openingStockValue > 0) {
        TbRow r; r.text = "Opening Stock"; r.target = "stock:summary"; r.bold = true; r.t.opening = b.openingStockValue;
        out.push_back(r);
    }
    // Top level: carry the profit/loss of earlier periods, and expose any opening-balance mismatch.
    if (b.priorProfitSigned != 0) {
        TbRow r; r.text = "Profit & Loss A/c"; r.bold = true; r.t.opening = b.priorProfitSigned;
        out.push_back(r);
    }
    Paise openingSum = 0;
    for (const TbRow& r : out) openingSum += r.t.opening;
    if (openingSum != 0) {
        TbRow r; r.text = "Difference in Opening Balances"; r.bold = true; r.t.opening = -openingSum;
        out.push_back(r);
    }
    return out;
}

QVector<LedgerLine> ledgerAccount(const Books& b, const QString& ledgerId) {
    QVector<LedgerLine> out;
    Paise running = b.totals.value(ledgerId).opening;
    for (const Voucher& v : b.periodVouchers) {
        Paise dr = 0, cr = 0;
        for (const VoucherEntry& e : v.entries) if (e.ledgerId == ledgerId) (e.isDebit ? dr : cr) += e.amount;
        if (dr == 0 && cr == 0) continue;

        QStringList others;                                          // the ledgers on the opposite side
        for (const VoucherEntry& e : v.entries) {
            if (e.ledgerId == ledgerId || e.isDebit == (dr > 0)) continue;
            const QString n = b.ledgerById.value(e.ledgerId).name;
            if (!others.contains(n)) others << n;
        }
        LedgerLine l;
        l.date = v.date; l.type = v.type; l.number = v.number; l.voucherId = v.id;
        l.particulars = others.join(", ");
        l.debit = dr; l.credit = cr;
        running += dr - cr;
        l.balance = running;
        out.push_back(l);
    }
    return out;
}

GstSummary gstSummary(const Books& b) {
    GstSummary g;
    for (const Voucher& v : b.periodVouchers) {
        const bool outSide = (v.type == "Sales" || v.type == "CreditNote");
        const bool inSide  = (v.type == "Purchase" || v.type == "DebitNote");
        if (!outSide && !inSide) continue;
        GstLine& line = outSide ? g.outward : g.inward;
        for (const VoucherEntry& e : v.entries) {
            const Ledger l = b.ledgerById.value(e.ledgerId);
            const Paise signedAmt = e.isDebit ? e.amount : -e.amount;          // Dr +
            const Paise forSide = outSide ? -signedAmt : signedAmt;            // Sales Cr+, CN Dr-, Purchase Dr+, DN Cr-
            if (l.groupId == "grp.sales" || l.groupId == "grp.purchase") line.taxable += forSide;
            else if (l.taxKind == "CGST") line.cgst += forSide;
            else if (l.taxKind == "SGST") line.sgst += forSide;
            else if (l.taxKind == "IGST") line.igst += forSide;
        }
    }
    return g;
}

QVector<Gstr1Row> gstr1Report(const Books& b) {
    QVector<Gstr1Row> out;
    for (const Voucher& v : b.periodVouchers) {
        if (v.type != "Sales" && v.type != "CreditNote") continue;
        Gstr1Row row;
        row.voucherId = v.id;
        row.date = v.date;
        row.vchType = v.type;
        row.number = v.number;
        const bool isSales = (v.type == "Sales");
        for (const VoucherEntry& e : v.entries) {
            const Ledger l = b.ledgerById.value(e.ledgerId);
            if ((isSales && e.isDebit) || (!isSales && !e.isDebit)) {
                if (row.partyName.isEmpty()) {
                    row.partyName = l.name;
                    row.partyGstin = l.gstin;
                }
                row.invoiceTotal += e.amount;
            } else if (l.taxKind == "CGST") row.cgst += e.amount;
            else if (l.taxKind == "SGST")   row.sgst += e.amount;
            else if (l.taxKind == "IGST")   row.igst += e.amount;
            else                            row.taxable += e.amount;
        }
        if (v.type == "CreditNote") row.section = "CDNR";
        else if (!row.partyGstin.isEmpty()) row.section = "B2B";
        else row.section = "B2C";
        out.push_back(row);
    }
    return out;
}

QVector<Gstr3bRow> gstr3bReport(const Books& b) {
    const GstSummary g = gstSummary(b);
    Paise interB2C = 0, interIgst = 0;
    for (const Gstr1Row& r : gstr1Report(b)) {
        if (r.section == "B2C" && r.igst > 0) {
            interB2C += r.taxable;
            interIgst += r.igst;
        }
    }
    const GstLine net = g.net();
    return {
        {"3.1(a)", "Outward taxable supplies (other than zero rated, nil rated & exempted)",
         g.outward.taxable, g.outward.igst, g.outward.cgst, g.outward.sgst, false},
        {"3.2",    "Of supplies in 3.1(a), inter-state supplies to unregistered persons (B2C)",
         interB2C, interIgst, 0, 0, false},
        {"4(A)(5)","Eligible ITC - All other ITC (Inward supplies less Debit Notes)",
         g.inward.taxable, g.inward.igst, g.inward.cgst, g.inward.sgst, false},
        {"6.1",    "Net GST Payable (Outward tax less Eligible ITC)",
         0, net.igst, net.cgst, net.sgst, true},
    };
}

QVector<HsnRow> hsnSummary(const Books& b) {
    QHash<QString, HsnRow> map;
    for (const Voucher& v : b.periodVouchers) {
        if (v.type != "Sales" && v.type != "CreditNote") continue;
        const int sign = (v.type == "Sales") ? 1 : -1;
        bool hasIgst = (v.supplyType == "Inter");
        if (v.supplyType.isEmpty()) {
            for (const VoucherEntry& e : v.entries) {
                if (b.ledgerById.value(e.ledgerId).taxKind == "IGST") { hasIgst = true; break; }
            }
        }
        for (const InventoryEntry& ie : v.items) {
            const StockItem item = b.stockItemById.value(ie.itemId);
            const Unit u = b.unitById.value(item.unitId);
            const QString hsn = item.hsn.isEmpty() ? QStringLiteral("UNSPECIFIED") : item.hsn;
            const QString key = hsn + "|" + u.symbol;
            HsnRow& r = map[key];
            if (r.hsn.isEmpty()) {
                r.hsn = hsn;
                r.description = item.name;
                r.uqc = u.symbol;
                r.decimals = u.decimals;
            }
            const GstAmounts ga = gstOn(ie.amount, item.gstRateBp, hasIgst);
            r.totalQty += sign * ie.qtyMilli;
            r.taxable  += sign * ie.amount;
            r.cgst     += sign * ga.cgst;
            r.sgst     += sign * ga.sgst;
            r.igst     += sign * ga.igst;
        }
    }
    QVector<HsnRow> out(map.cbegin(), map.cend());
    std::sort(out.begin(), out.end(), [](const HsnRow& a, const HsnRow& c) { return a.hsn < c.hsn; });
    return out;
}

QVector<TdsRow> tdsSummary(const Books& b) {
    QVector<TdsRow> out;
    for (const Ledger& l : b.ledgers) {
        if (l.taxKind != "TDS") continue;
        const LedgerTotals t = b.totals.value(l.id);
        TdsRow r;
        r.ledgerId = l.id; r.name = l.name; r.section = l.taxSection; r.rateBp = l.gstRateBp;
        r.deducted = t.credit; r.paid = t.debit; r.payable = -t.closing();       // credit balance = still to be deposited
        out.push_back(r);
    }
    return out;
}

// ---- Inventory Reports ----
QVector<StockSummaryRow> stockSummary(const Books& b, const QString& parentStockGroupId) {
    QVector<StockSummaryRow> out;
    for (const StockGroup& sg : b.stockGroups) {
        if (sg.parentId != parentStockGroupId) continue;
        StockSummaryRow r;
        r.text = sg.name; r.target = "stkgrp:" + sg.id; r.isGroup = true; r.bold = true;
        for (const StockItem& it : b.stockItems) {
            if (!b.isStockUnder(it.groupId, sg.id)) continue;
            const StockTotals st = b.stockTotals.value(it.id);
            r.openVal  += st.openVal;
            r.inVal    += st.inVal;
            r.outVal   += st.outVal;
            r.closeVal += st.closeVal();
        }
        if (r.openVal == 0 && r.inVal == 0 && r.outVal == 0 && r.closeVal == 0) continue;
        out.push_back(r);
    }
    for (const StockItem& it : b.stockItems) {
        if (!parentStockGroupId.isEmpty() && it.groupId != parentStockGroupId) continue;
        // At top level, show groups first; only show items directly if inside a group OR if no sub-groups exist under Primary
        if (parentStockGroupId.isEmpty() && b.stockGroups.size() > 1) continue;
        const StockTotals st = b.stockTotals.value(it.id);
        if (st.isZero()) continue;
        StockSummaryRow r;
        r.text = st.name;
        r.target = "item:" + st.itemId;
        r.unitSymbol = st.unitSymbol;
        r.decimals = st.decimals;
        r.openQty = st.openQty; r.openVal = st.openVal;
        r.inQty = st.inQty;     r.inVal = st.inVal;
        r.outQty = st.outQty;   r.outVal = st.outVal;
        r.closeQty = st.closeQty(); r.closeVal = st.closeVal(); r.closeRate = st.closeRate();
        out.push_back(r);
    }
    return out;
}

QVector<StockVoucherLine> stockItemAccount(const Books& b, const QString& itemId) {
    QVector<StockVoucherLine> out;
    const StockTotals st = b.stockTotals.value(itemId);
    MilliQty runQty = st.openQty;
    Paise runVal = st.openVal;

    for (const Voucher& v : b.periodVouchers) {
        MilliQty inQ = 0, outQ = 0;
        Paise inV = 0, outV = 0;
        for (const InventoryEntry& ie : v.items) {
            if (ie.itemId != itemId) continue;
            if (ie.isInward) { inQ += ie.qtyMilli; inV += ie.amount; }
            else             { outQ += ie.qtyMilli; outV += ie.amount; }
        }
        if (inQ == 0 && outQ == 0) continue;

        if (inQ > 0) { runQty += inQ; runVal += inV; }
        if (outQ > 0) {
            Paise cost = (runQty > 0 && runVal > 0) ? divRoundHalfUp(runVal * qMin(runQty, outQ), runQty) : 0;
            runQty -= outQ;
            runVal = qMax<Paise>(0, runVal - cost);
        }
        QStringList parties;
        for (const VoucherEntry& e : v.entries) {
            const Ledger l = b.ledgerById.value(e.ledgerId);
            if (b.isUnder(l.groupId, "grp.debtors") || b.isUnder(l.groupId, "grp.creditors") ||
                isCashOrBankGroup(l.groupId)) {
                if (!parties.contains(l.name)) parties << l.name;
            }
        }
        StockVoucherLine line;
        line.date = v.date;
        line.particulars = parties.isEmpty() ? v.type : parties.join(", ");
        line.vchType = v.type;
        line.number = v.number;
        line.voucherId = v.id;
        line.inQty = inQ; line.inVal = inV;
        line.outQty = outQ; line.outVal = outV;
        line.closeQty = runQty; line.closeVal = runQty > 0 ? runVal : 0;
        out.push_back(line);
    }
    return out;
}

// ---- Bill-by-Bill Outstandings ----
QVector<BillRow> outstandingBills(const Books& b, bool receivables) {
    const QString targetGroup = receivables ? QStringLiteral("grp.debtors") : QStringLiteral("grp.creditors");
    struct Accum { QDate date; QString refName, partyId, partyName; Paise opening = 0, signedPending = 0; };
    QHash<QString, Accum> bills; // key = ledgerId + "|" + refName

    auto applyBill = [&](const QString& ledgerId, const QString& refName, const QDate& dt, Paise amt, bool isDr) {
        const Ledger l = b.ledgerById.value(ledgerId);
        if (!b.isUnder(l.groupId, targetGroup)) return;
        const QString key = ledgerId + "|" + refName;
        Accum& a = bills[key];
        if (a.refName.isEmpty()) {
            a.date = dt;
            a.refName = refName;
            a.partyId = ledgerId;
            a.partyName = l.name;
            a.opening = amt;
        }
        a.signedPending += (isDr ? amt : -amt);
    };

    for (const Voucher& v : b.allVouchers) {
        if (!v.bills.isEmpty()) {
            for (const BillAllocation& ba : v.bills) {
                applyBill(ba.ledgerId, ba.refName.isEmpty() ? QString("%1 #%2").arg(v.type).arg(v.number) : ba.refName,
                          v.date, ba.amount, ba.isDebit);
            }
            continue;
        }
        // Fallback: auto-track Sales/Purchase/CreditNote/DebitNote party entries as invoice bills
        if (v.type == "Sales" || v.type == "Purchase" || v.type == "CreditNote" || v.type == "DebitNote") {
            const QString ref = v.refNo.isEmpty() ? QString("%1 #%2").arg(v.type).arg(v.number) : v.refNo;
            for (const VoucherEntry& e : v.entries) {
                applyBill(e.ledgerId, ref, v.date, e.amount, e.isDebit);
            }
        }
    }

    QVector<BillRow> out;
    for (const Accum& a : bills) {
        const Paise pending = receivables ? a.signedPending : -a.signedPending;
        if (pending <= 0) continue;
        BillRow r;
        r.billDate = a.date;
        r.refName = a.refName;
        r.partyId = a.partyId;
        r.partyName = a.partyName;
        r.openingAmount = a.opening;
        r.pendingAmount = pending;
        r.ageDays = int(a.date.daysTo(b.to));
        out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const BillRow& x, const BillRow& y) { return x.billDate < y.billDate; });
    return out;
}

// ---- Bank Reconciliation ----
BrsReport bankReconciliation(const Books& b, const QString& bankLedgerId) {
    BrsReport rep;
    const LedgerTotals bankTot = b.totals.value(bankLedgerId);
    rep.balanceAsPerBooks = bankTot.closing();

    for (const Voucher& v : b.allVouchers) {
        Paise dr = 0, cr = 0;
        for (const VoucherEntry& e : v.entries) {
            if (e.ledgerId == bankLedgerId) (e.isDebit ? dr : cr) += e.amount;
        }
        if (dr == 0 && cr == 0) continue;

        const bool inPeriod = (v.date >= b.from && v.date <= b.to);
        const bool clearedByTo = v.bankDate.isValid() && v.bankDate <= b.to;
        if (!clearedByTo) {
            rep.unclearedDeposits += dr;
            rep.unclearedPayments += cr;
        }
        if (!inPeriod && clearedByTo) continue;

        QStringList others;
        for (const VoucherEntry& e : v.entries) {
            if (e.ledgerId == bankLedgerId) continue;
            const QString n = b.ledgerById.value(e.ledgerId).name;
            if (!others.contains(n)) others << n;
        }
        BrsLine ln;
        ln.voucherId = v.id;
        ln.date = v.date;
        ln.particulars = others.join(", ");
        ln.vchType = v.type;
        ln.number = v.number;
        ln.debit = dr;
        ln.credit = cr;
        ln.bankDate = v.bankDate;
        rep.lines.push_back(ln);
    }
    return rep;
}

// ---- Cash Flow & Funds Flow ----
TwoSided cashFlow(const Books& b) {
    Paise openCB = 0, closeCB = 0;
    for (const Ledger& l : b.ledgers) {
        if (isCashOrBankGroup(l.groupId)) {
            const LedgerTotals t = b.totals.value(l.id);
            openCB += t.opening;
            closeCB += t.closing();
        }
    }
    QHash<QString, Paise> inflowByGroup, outflowByGroup;
    for (const Voucher& v : b.periodVouchers) {
        Paise cbDr = 0, cbCr = 0;
        for (const VoucherEntry& e : v.entries) {
            if (isCashOrBankGroup(b.ledgerById.value(e.ledgerId).groupId)) (e.isDebit ? cbDr : cbCr) += e.amount;
        }
        const Paise netCb = cbDr - cbCr;
        if (netCb == 0) continue;
        for (const VoucherEntry& e : v.entries) {
            const Ledger l = b.ledgerById.value(e.ledgerId);
            if (isCashOrBankGroup(l.groupId)) continue;
            const Group g = b.groupById.value(l.groupId);
            if (netCb > 0 && !e.isDebit) inflowByGroup[g.name] += qMin(e.amount, netCb);
            else if (netCb < 0 && e.isDebit) outflowByGroup[g.name] += qMin(e.amount, -netCb);
        }
    }

    TwoSided r;
    Paise inTotal = 0, outTotal = 0;
    for (auto it = inflowByGroup.constBegin(); it != inflowByGroup.constEnd(); ++it) {
        r.left.push_back(row(it.key(), it.value()));
        inTotal += it.value();
    }
    for (auto it = outflowByGroup.constBegin(); it != outflowByGroup.constEnd(); ++it) {
        r.right.push_back(row(it.key(), it.value()));
        outTotal += it.value();
    }
    padToSameLength(r.left, r.right);
    r.left.push_back(row("Total Inflow", inTotal, QString(), true));
    r.right.push_back(row("Total Outflow", outTotal, QString(), true));
    r.left.push_back(row("Opening Cash & Bank", openCB, QString(), true));
    r.right.push_back(row("Closing Cash & Bank", closeCB, QString(), true));
    r.leftTotal = inTotal;
    r.rightTotal = outTotal;
    return r;
}

TwoSided fundsFlow(const Books& b) {
    // Working capital = Current Assets (+ Closing Stock) - Current Liabilities
    auto workingCapital = [&](bool opening) -> Paise {
        Paise ca = opening ? b.openingStockValue : b.closingStockValue;
        Paise cl = 0;
        for (const Ledger& l : b.ledgers) {
            const LedgerTotals t = b.totals.value(l.id);
            const Paise bal = opening ? t.opening : t.closing();
            if (b.isUnder(l.groupId, "grp.curassets")) ca += bal;
            else if (b.isUnder(l.groupId, "grp.curliab")) cl += -bal;
        }
        return ca - cl;
    };

    const Paise openWC = workingCapital(true);
    const Paise closeWC = workingCapital(false);
    const Paise wcChange = closeWC - openWC; // positive = increase in working capital (Application of Funds)

    Paise netProfit = 0;
    profitAndLoss(b, nullptr, &netProfit);

    TwoSided r;
    if (netProfit > 0) r.left.push_back(row("Funds from Operations (Net Profit)", netProfit));
    else if (netProfit < 0) r.right.push_back(row("Loss from Operations", -netProfit));

    for (const Group& g : b.groups) {
        if (!g.parentId.isEmpty()) continue;
        if (g.id == "grp.curassets" || g.id == "grp.curliab" || g.nature == "Income" || g.nature == "Expense") continue;
        const LedgerTotals t = b.groupTotals(g.id);
        const Paise delta = t.closing() - t.opening; // Dr +
        if (delta < 0) r.left.push_back(row("Increase in " + g.name, -delta, "group:" + g.id));
        else if (delta > 0) r.right.push_back(row("Increase in " + g.name, delta, "group:" + g.id));
    }
    if (wcChange < 0) r.left.push_back(row("Decrease in Working Capital", -wcChange, QString(), true));
    else if (wcChange > 0) r.right.push_back(row("Increase in Working Capital", wcChange, QString(), true));

    for (const ReportRow& x : r.left) r.leftTotal += x.amount;
    for (const ReportRow& x : r.right) r.rightTotal += x.amount;
    padToSameLength(r.left, r.right);
    r.left.push_back(row("Total Sources", r.leftTotal, QString(), true));
    r.right.push_back(row("Total Applications", r.rightTotal, QString(), true));
    return r;
}

} // namespace core
