#include "core/ExtendedCoreReports.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <algorithm>
#include "core/Money.h"
#include "core/Reports.h"
#include "core/Tax.h"

namespace core {

namespace {
Paise jsonPaise(const QJsonValue& v) { return qRound64(v.toDouble() * 100.0); }

QString normInv(QString s) {
    s = s.trimmed().toUpper();
    s.remove(' ');
    return s;
}

QDate parseGstDate(const QString& s) {
    QDate d = QDate::fromString(s.trimmed(), "dd-MM-yyyy");
    if (d.isValid()) return d;
    d = QDate::fromString(s.trimmed(), "dd/MM/yyyy");
    if (d.isValid()) return d;
    return QDate::fromString(s.trimmed(), Qt::ISODate);
}

struct PortalInv {
    QString gstin, name, invNo;
    QDate date;
    Paise taxable = 0, tax = 0;
    bool matched = false;
};
} // namespace

QVector<Gstr2MatchRow> reconcileGstr2Json(const Books& b, const QByteArray& rawJson, QString* errorOut) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = QObject::tr("Invalid GSTR-2A / 2B JSON: %1").arg(pe.errorString());
        return {};
    }

    QVector<PortalInv> portalList;
    const QJsonObject root = doc.object();

    auto parseB2bArray = [&](const QJsonArray& arr, bool isCreditNote) {
        const int sign = isCreditNote ? -1 : 1;
        for (const QJsonValue& supVal : arr) {
            const QJsonObject sup = supVal.toObject();
            const QString ctin = sup.value("ctin").toString().trimmed().toUpper();
            const QString trdnm = sup.value("trdnm").toString().trimmed();
            const QJsonArray invs = sup.value(isCreditNote ? "nt" : "inv").toArray();
            for (const QJsonValue& iv : invs) {
                const QJsonObject inv = iv.toObject();
                PortalInv pi;
                pi.gstin = ctin;
                pi.name = trdnm;
                pi.invNo = inv.value(isCreditNote ? "ntnum" : "inum").toString().trimmed();
                if (pi.invNo.isEmpty()) pi.invNo = inv.value("nt_num").toString().trimmed();
                pi.date = parseGstDate(inv.value(isCreditNote ? "ntdt" : "idt").toString());
                if (!pi.date.isValid()) pi.date = parseGstDate(inv.value("dt").toString());

                // GSTR-2B puts txval/igst/cgst/sgst directly inside inv OR inside items[]
                if (inv.contains("txval")) {
                    pi.taxable += sign * jsonPaise(inv.value("txval"));
                    pi.tax     += sign * (jsonPaise(inv.value("igst")) + jsonPaise(inv.value("cgst")) + jsonPaise(inv.value("sgst")));
                }
                for (const QJsonValue& itv : inv.value("itms").toArray()) {
                    const QJsonObject it = itv.toObject();
                    const QJsonObject det = it.contains("itm_det") ? it.value("itm_det").toObject() : it;
                    pi.taxable += sign * jsonPaise(det.value("txval"));
                    pi.tax     += sign * (jsonPaise(det.value("iamt")) + jsonPaise(det.value("camt")) + jsonPaise(det.value("samt")) +
                                          jsonPaise(det.value("igst")) + jsonPaise(det.value("cgst")) + jsonPaise(det.value("sgst")));
                }
                portalList.push_back(pi);
            }
        }
    };

    // GSTR-2B structure: root.data.docdata.{b2b, cdnr} or root.data.{b2b, cdnr}
    const QJsonObject dataObj = root.value("data").toObject();
    const QJsonObject docData = dataObj.value("docdata").toObject();
    if (!docData.isEmpty()) {
        parseB2bArray(docData.value("b2b").toArray(), false);
        parseB2bArray(docData.value("cdnr").toArray(), true);
    } else if (!dataObj.isEmpty()) {
        parseB2bArray(dataObj.value("b2b").toArray(), false);
        parseB2bArray(dataObj.value("cdn").toArray(), true);
        parseB2bArray(dataObj.value("cdnr").toArray(), true);
    } else {
        // GSTR-2A structure: root.{b2b, cdn, cdnr}
        parseB2bArray(root.value("b2b").toArray(), false);
        parseB2bArray(root.value("cdn").toArray(), true);
        parseB2bArray(root.value("cdnr").toArray(), true);
    }

    QVector<Gstr2MatchRow> out;
    for (const Voucher& v : b.periodVouchers) {
        if (v.type != "Purchase" && v.type != "DebitNote") continue;
        const int sign = (v.type == "Purchase") ? 1 : -1;
        const bool pCr = (v.type == "Purchase");
        Ledger party;
        Paise taxable = 0, tax = 0;
        for (const VoucherEntry& e : v.entries) {
            const Ledger l = b.ledgerById.value(e.ledgerId);
            if (e.isDebit != pCr) {
                if (party.id.isEmpty()) party = l;
            } else if (!l.taxKind.isEmpty() && l.taxKind != "TDS") {
                tax += sign * e.amount;
            } else {
                taxable += sign * e.amount;
            }
        }
        const QString invNo = v.refNo.isEmpty() ? QString("%1 #%2").arg(v.type).arg(v.number) : v.refNo;
        const QString nInv = normInv(invNo);

        int foundIdx = -1;
        for (int i = 0; i < portalList.size(); ++i) {
            if (portalList[i].matched) continue;
            const bool gstinOk = party.gstin.isEmpty() || portalList[i].gstin.isEmpty() || portalList[i].gstin == party.gstin;
            if (gstinOk && normInv(portalList[i].invNo) == nInv) { foundIdx = i; break; }
        }

        Gstr2MatchRow row;
        row.supplierGstin = party.gstin;
        row.supplierName = party.name;
        row.invNo = invNo;
        row.invDate = v.date;
        row.voucherId = v.id;
        row.booksTaxable = taxable;
        row.booksTax = tax;

        if (foundIdx >= 0) {
            portalList[foundIdx].matched = true;
            row.portalTaxable = portalList[foundIdx].taxable;
            row.portalTax = portalList[foundIdx].tax;
            if (row.supplierGstin.isEmpty()) row.supplierGstin = portalList[foundIdx].gstin;
            const bool ok = (qAbs(row.booksTaxable - row.portalTaxable) <= 100 &&
                             qAbs(row.booksTax - row.portalTax) <= 100);
            row.status = ok ? QStringLiteral("Matched") : QStringLiteral("Mismatch");
        } else {
            row.status = QStringLiteral("Only in Books");
        }
        out.push_back(row);
    }

    for (const PortalInv& pi : portalList) {
        if (pi.matched) continue;
        Gstr2MatchRow row;
        row.status = QStringLiteral("Only in 2A/2B");
        row.supplierGstin = pi.gstin;
        row.supplierName = pi.name.isEmpty() ? pi.gstin : pi.name;
        row.invNo = pi.invNo;
        row.invDate = pi.date;
        row.portalTaxable = pi.taxable;
        row.portalTax = pi.tax;
        out.push_back(row);
    }
    return out;
}

// ---- GSTR-9 ----
QVector<Gstr9Row> gstr9Summary(const Books& b) {
    Paise b2cTx = 0, b2cIg = 0, b2cCg = 0, b2cSg = 0;
    Paise b2bTx = 0, b2bIg = 0, b2bCg = 0, b2bSg = 0;
    Paise cnTx = 0, cnIg = 0, cnCg = 0, cnSg = 0;
    for (const Gstr1Row& r : gstr1Report(b)) {
        if (r.section == "B2C")      { b2cTx += r.taxable; b2cIg += r.igst; b2cCg += r.cgst; b2cSg += r.sgst; }
        else if (r.section == "B2B") { b2bTx += r.taxable; b2bIg += r.igst; b2bCg += r.cgst; b2bSg += r.sgst; }
        else                         { cnTx += r.taxable;  cnIg += r.igst;  cnCg += r.cgst;  cnSg += r.sgst; }
    }
    const GstSummary gs = gstSummary(b);
    const GstLine net = gs.net();
    return {
        {"4A", "Supplies made to un-registered persons (B2C)", b2cTx, b2cIg, b2cCg, b2cSg, false},
        {"4B", "Supplies made to registered persons (B2B)",    b2bTx, b2bIg, b2bCg, b2bSg, false},
        {"4I", "Less: Credit Notes issued on taxable supplies",cnTx,  cnIg,  cnCg,  cnSg,  false},
        {"4N", "Total Outward Supplies (Net)",                 gs.outward.taxable, gs.outward.igst, gs.outward.cgst, gs.outward.sgst, true},
        {"6B", "ITC Availed on Inward Supplies (Inputs/Services)", gs.inward.taxable, gs.inward.igst, gs.inward.cgst, gs.inward.sgst, false},
        {"9",  "Net Tax Payable / (Excess ITC) for the Year",  0, net.igst, net.cgst, net.sgst, true},
    };
}

// ---- Godown Summary ----
QVector<GodownStockRow> godownSummary(const Books& b) {
    struct Acc { MilliQty inQ = 0, outQ = 0; };
    QHash<QString, Acc> map; // godownId + "|" + itemId

    for (const StockItem& it : b.stockItems) {
        if (it.openingQtyMilli > 0) {
            map[QStringLiteral("godown.main|") + it.id].inQ += it.openingQtyMilli;
        }
    }
    for (const Voucher& v : b.allVouchers) {
        if (Voucher::isOrderType(v.type)) continue;
        for (const InventoryEntry& ie : v.items) {
            const QString gid = ie.godownId.isEmpty() ? QStringLiteral("godown.main") : ie.godownId;
            Acc& a = map[gid + "|" + ie.itemId];
            if (ie.isInward) a.inQ += ie.qtyMilli;
            else             a.outQ += ie.qtyMilli;
        }
    }

    QVector<GodownStockRow> out;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        const QStringList parts = it.key().split('|');
        const QString gid = parts[0], iid = parts[1];
        const StockItem item = b.stockItemById.value(iid);
        const Unit u = b.unitById.value(item.unitId);
        const Godown gd = b.godownById.value(gid);
        GodownStockRow r;
        r.godownId = gid;
        r.godownName = gd.name.isEmpty() ? QStringLiteral("Main Location") : gd.name;
        r.itemId = iid;
        r.itemName = item.name;
        r.unitSymbol = u.symbol;
        r.decimals = u.decimals;
        r.inQty = it.value().inQ;
        r.outQty = it.value().outQ;
        r.balanceQty = r.inQty - r.outQty;
        out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const GodownStockRow& x, const GodownStockRow& y) {
        return x.godownName == y.godownName ? x.itemName < y.itemName : x.godownName < y.godownName;
    });
    return out;
}

// ---- Batch & Expiry Summary ----
QVector<BatchRow> batchSummary(const Books& b) {
    struct Acc { QDate exp; MilliQty inQ = 0, outQ = 0; };
    QHash<QString, Acc> map; // itemId + "|" + batchNo
    for (const Voucher& v : b.allVouchers) {
        if (Voucher::isOrderType(v.type)) continue;
        for (const InventoryEntry& ie : v.items) {
            if (ie.batchNo.trimmed().isEmpty()) continue;
            Acc& a = map[ie.itemId + "|" + ie.batchNo.trimmed()];
            if (ie.expiryDate.isValid()) a.exp = ie.expiryDate;
            if (ie.isInward) a.inQ += ie.qtyMilli;
            else             a.outQ += ie.qtyMilli;
        }
    }
    QVector<BatchRow> out;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        const QStringList parts = it.key().split('|');
        const StockItem item = b.stockItemById.value(parts[0]);
        const Unit u = b.unitById.value(item.unitId);
        BatchRow r;
        r.itemId = parts[0];
        r.itemName = item.name;
        r.batchNo = parts[1];
        r.expiryDate = it.value().exp;
        r.unitSymbol = u.symbol;
        r.decimals = u.decimals;
        r.inQty = it.value().inQ;
        r.outQty = it.value().outQ;
        r.balanceQty = r.inQty - r.outQty;
        if (!r.expiryDate.isValid()) r.status = QStringLiteral("No Expiry");
        else if (r.expiryDate < b.to) r.status = QStringLiteral("Expired");
        else if (b.to.daysTo(r.expiryDate) <= 30) r.status = QStringLiteral("Expiring <=30d");
        else r.status = QStringLiteral("OK");
        out.push_back(r);
    }
    return out;
}

// ---- Order Book ----
QVector<OrderRow> orderBook(const Books& b, bool salesOrders) {
    const QString target = salesOrders ? QStringLiteral("SalesOrder") : QStringLiteral("PurchaseOrder");
    QVector<OrderRow> out;
    for (const Voucher& v : b.periodVouchers) {
        if (v.type != target) continue;
        for (const InventoryEntry& ie : v.items) {
            const StockItem item = b.stockItemById.value(ie.itemId);
            const Unit u = b.unitById.value(item.unitId);
            out.push_back({v.id, v.type, v.refNo, item.name, u.symbol, v.number, v.date,
                           u.decimals, ie.qtyMilli, ie.rate, ie.amount});
        }
    }
    return out;
}

// ---- Cost Centre Summary ----
QVector<CostSummaryRow> costCentreSummary(const Books& b) {
    QHash<QString, CostSummaryRow> map;
    for (const CostCentre& cc : b.costCentres) {
        map.insert(cc.id, {cc.id, cc.name, cc.category, 0, 0});
    }
    for (const Voucher& v : b.periodVouchers) {
        for (const CostAllocation& ca : v.costs) {
            CostSummaryRow& r = map[ca.costCentreId];
            if (r.name.isEmpty()) r.name = ca.costCentreId;
            if (ca.isDebit) r.debit += ca.amount;
            else            r.credit += ca.amount;
        }
    }
    QVector<CostSummaryRow> out;
    for (const CostSummaryRow& r : map) {
        if (r.debit > 0 || r.credit > 0) out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const CostSummaryRow& x, const CostSummaryRow& y) { return x.name < y.name; });
    return out;
}

// ---- Ratio Analysis ----
QVector<RatioRow> ratioAnalysis(const Books& b) {
    const Paise curAssets = b.groupTotals("grp.curassets").closing() + b.closingStockValue;
    const Paise curLiab   = -b.groupTotals("grp.curliab").closing();
    const Paise workingCap = curAssets - curLiab;
    const Paise quickAssets = curAssets - b.closingStockValue;
    const Paise loans = -b.groupTotals("grp.loans").closing();
    const Paise capital = -b.groupTotals("grp.capital").closing();
    const Paise sales = -b.groupTotals("grp.sales").closing();
    const Paise debtors = b.groupTotals("grp.debtors").closing();

    Paise gp = 0, np = 0;
    profitAndLoss(b, &gp, &np);

    auto ratioStr = [](Paise num, Paise den) -> QString {
        if (den <= 0) return QStringLiteral("N/A");
        return QString("%1 : 1").arg(double(num) / double(den), 0, 'f', 2);
    };
    auto pctStr = [](Paise num, Paise den) -> QString {
        if (den <= 0) return QStringLiteral("N/A");
        return QString("%1 %").arg(double(num) * 100.0 / double(den), 0, 'f', 2);
    };

    const QString recDays = (sales > 0 && debtors > 0)
        ? QString("%1 days").arg(double(debtors) * qMax<qint64>(1, b.from.daysTo(b.to) + 1) / double(sales), 0, 'f', 1)
        : QStringLiteral("0 days");

    return {
        {"Working Capital",        "Current Assets - Current Liabilities", formatBalance(workingCap)},
        {"Current Ratio",          "Current Assets / Current Liabilities", ratioStr(curAssets, curLiab)},
        {"Quick Ratio",            "(Current Assets - Stock) / Cur. Liab", ratioStr(quickAssets, curLiab)},
        {"Debt / Equity Ratio",    "Loans (Liability) / Capital Account",  ratioStr(loans, capital)},
        {"Gross Profit %",         "Gross Profit / Net Sales",             pctStr(gp, sales)},
        {"Net Profit %",           "Net Profit / Net Sales",               pctStr(np, sales)},
        {"Closing Stock Value",    "Weighted Average Stock",               formatRupees(b.closingStockValue)},
        {"Receivable Turnover",    "Sundry Debtors / Sales (Days)",        recDays},
    };
}

// ---- Interest Calculation ----
QVector<InterestLine> interestCalculation(const Books& b, const QString& ledgerId, int annualRateBp) {
    QVector<InterestLine> out;
    if (ledgerId.isEmpty() || !b.from.isValid() || !b.to.isValid() || b.from > b.to) return out;

    Paise running = b.totals.value(ledgerId).opening;
    QDate cur = b.from;

    auto addSlice = [&](const QDate& toExclusive) {
        const int days = int(cur.daysTo(toExclusive));
        if (days <= 0) return;
        const Paise absBal = qAbs(running);
        const Paise absInt = (absBal > 0 && annualRateBp > 0)
            ? divRoundHalfUp(absBal * annualRateBp * days, 3650000LL) : 0;
        const Paise signedInt = (running >= 0) ? absInt : -absInt;
        out.push_back({cur, toExclusive.addDays(-1), days, running, signedInt});
        cur = toExclusive;
    };

    for (const Voucher& v : b.periodVouchers) {
        Paise delta = 0;
        for (const VoucherEntry& e : v.entries) {
            if (e.ledgerId == ledgerId) delta += (e.isDebit ? e.amount : -e.amount);
        }
        if (delta == 0) continue;
        if (v.date > cur) addSlice(v.date);
        running += delta;
    }
    addSlice(b.to.addDays(1));
    return out;
}

} // namespace core
