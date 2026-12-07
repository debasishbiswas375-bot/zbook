#include "core/GstExport.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "core/Reports.h"
#include "core/Tax.h"

namespace core {

namespace {
double toRupees(Paise p) { return double(p) / 100.0; }
double toQtyDouble(MilliQty q) { return double(q) / 1000.0; }

struct ParsedInvParty {
    Ledger party;
    Paise total = 0, taxable = 0, cgst = 0, sgst = 0, igst = 0;
    bool inter = false;
    QVector<VoucherEntry> accountLines;
};

ParsedInvParty inspectInvoice(const Books& b, const Voucher& v) {
    ParsedInvParty r;
    const bool pDr = (v.type == "Sales" || v.type == "DebitNote");
    for (const VoucherEntry& e : v.entries) {
        const Ledger l = b.ledgerById.value(e.ledgerId);
        if (e.isDebit == pDr) {
            if (r.party.id.isEmpty()) r.party = l;
            r.total += e.amount;
        } else if (l.taxKind == "CGST") r.cgst += e.amount;
        else if (l.taxKind == "SGST")   r.sgst += e.amount;
        else if (l.taxKind == "IGST")   r.igst += e.amount;
        else { r.taxable += e.amount; r.accountLines.push_back(e); }
    }
    r.inter = (v.supplyType == "Inter") || (r.igst > 0);
    return r;
}

QString posCode(const Voucher& v, const Ledger& party, const QString& fallbackGstin) {
    if (v.placeOfSupply.size() >= 2 && v.placeOfSupply[0].isDigit() && v.placeOfSupply[1].isDigit())
        return v.placeOfSupply.left(2);
    if (party.gstin.size() >= 2) return party.gstin.left(2);
    if (fallbackGstin.size() >= 2) return fallbackGstin.left(2);
    return QStringLiteral("19");
}
} // namespace

QString gstStateName(const QString& code) {
    static const QHash<QString, QString> kStates = {
        {"01","Jammu & Kashmir"}, {"02","Himachal Pradesh"}, {"03","Punjab"}, {"04","Chandigarh"},
        {"05","Uttarakhand"}, {"06","Haryana"}, {"07","Delhi"}, {"08","Rajasthan"},
        {"09","Uttar Pradesh"}, {"10","Bihar"}, {"11","Sikkim"}, {"12","Arunachal Pradesh"},
        {"13","Nagaland"}, {"14","Manipur"}, {"15","Mizoram"}, {"16","Tripura"},
        {"17","Meghalaya"}, {"18","Assam"}, {"19","West Bengal"}, {"20","Jharkhand"},
        {"21","Odisha"}, {"22","Chhattisgarh"}, {"23","Madhya Pradesh"}, {"24","Gujarat"},
        {"26","Dadra & Nagar Haveli and Daman & Diu"}, {"27","Maharashtra"}, {"29","Karnataka"},
        {"30","Goa"}, {"31","Lakshadweep"}, {"32","Kerala"}, {"33","Tamil Nadu"},
        {"34","Puducherry"}, {"35","Andaman & Nicobar Islands"}, {"36","Telangana"},
        {"37","Andhra Pradesh"}, {"38","Ladakh"}, {"97","Other Territory"},
    };
    return kStates.value(code);
}

QString gstStateCodeFromGstin(const QString& gstin) {
    const QString g = gstin.trimmed().toUpper();
    return (g.size() >= 2 && g[0].isDigit() && g[1].isDigit()) ? g.left(2) : QString();
}

QByteArray exportGstr1Json(const Books& b, const QString& sellerGstin, const QString& fpMMYYYY) {
    QHash<QString, QJsonArray> b2bByCtin;
    QHash<QString, QJsonArray> cdnrByCtin;
    struct B2cAgg { QString pos, splyTy; int rateBp = 0; Paise txval = 0, igst = 0, cgst = 0, sgst = 0; };
    QHash<QString, B2cAgg> b2csMap;

    for (const Voucher& v : b.periodVouchers) {
        if (v.type != "Sales" && v.type != "CreditNote") continue;
        const ParsedInvParty p = inspectInvoice(b, v);
        const QString pos = posCode(v, p.party, sellerGstin);
        const QString inum = v.refNo.isEmpty() ? QString("%1-%2").arg(v.type == "Sales" ? "INV" : "CN").arg(v.number) : v.refNo;

        // Build rate-wise item summary for the invoice
        struct RateBucket { Paise tx = 0, cg = 0, sg = 0, ig = 0; };
        QHash<int, RateBucket> buckets;
        if (!v.items.isEmpty()) {
            for (const InventoryEntry& ie : v.items) {
                const int rt = b.stockItemById.value(ie.itemId).gstRateBp;
                const GstAmounts ga = gstOn(ie.amount, rt, p.inter);
                RateBucket& rb = buckets[rt];
                rb.tx += ie.amount; rb.cg += ga.cgst; rb.sg += ga.sgst; rb.ig += ga.igst;
            }
        } else {
            for (const VoucherEntry& e : p.accountLines) {
                const int rt = b.ledgerById.value(e.ledgerId).gstRateBp;
                const GstAmounts ga = gstOn(e.amount, rt, p.inter);
                RateBucket& rb = buckets[rt];
                rb.tx += e.amount; rb.cg += ga.cgst; rb.sg += ga.sgst; rb.ig += ga.igst;
            }
        }

        if (!p.party.gstin.isEmpty()) {
            QJsonArray itms;
            int idx = 1;
            for (auto it = buckets.constBegin(); it != buckets.constEnd(); ++it) {
                QJsonObject det{{"rt", double(it.key()) / 100.0}, {"txval", toRupees(it.value().tx)}};
                if (p.inter) det["iamt"] = toRupees(it.value().ig);
                else { det["camt"] = toRupees(it.value().cg); det["samt"] = toRupees(it.value().sg); }
                itms.append(QJsonObject{{"num", idx++ * 100 + 1}, {"itm_det", det}});
            }

            if (v.type == "Sales") {
                b2bByCtin[p.party.gstin].append(QJsonObject{
                    {"inum", inum}, {"idt", v.date.toString("dd-MM-yyyy")}, {"val", toRupees(p.total)},
                    {"pos", pos}, {"rchrg", "N"}, {"inv_typ", "R"}, {"itms", itms}
                });
            } else {
                cdnrByCtin[p.party.gstin].append(QJsonObject{
                    {"nt_num", inum}, {"nt_dt", v.date.toString("dd-MM-yyyy")}, {"ntty", "C"},
                    {"val", toRupees(p.total)}, {"pos", pos}, {"rchrg", "N"}, {"nt_typ", "R"}, {"itms", itms}
                });
            }
        } else {
            const int sign = (v.type == "Sales") ? 1 : -1;
            const QString sply = p.inter ? QStringLiteral("INTER") : QStringLiteral("INTRA");
            for (auto it = buckets.constBegin(); it != buckets.constEnd(); ++it) {
                const QString k = pos + "|" + sply + "|" + QString::number(it.key());
                B2cAgg& agg = b2csMap[k];
                agg.pos = pos; agg.splyTy = sply; agg.rateBp = it.key();
                agg.txval += sign * it.value().tx;
                agg.igst  += sign * it.value().ig;
                agg.cgst  += sign * it.value().cg;
                agg.sgst  += sign * it.value().sg;
            }
        }
    }

    QJsonArray b2bArr, cdnrArr, b2csArr, hsnArr;
    for (auto it = b2bByCtin.constBegin(); it != b2bByCtin.constEnd(); ++it)
        b2bArr.append(QJsonObject{{"ctin", it.key()}, {"inv", it.value()}});
    for (auto it = cdnrByCtin.constBegin(); it != cdnrByCtin.constEnd(); ++it)
        cdnrArr.append(QJsonObject{{"ctin", it.key()}, {"nt", it.value()}});
    for (const B2cAgg& agg : b2csMap) {
        QJsonObject o{{"sply_ty", agg.splyTy}, {"rt", double(agg.rateBp) / 100.0},
                      {"typ", "OE"}, {"pos", agg.pos}, {"txval", toRupees(agg.txval)}};
        if (agg.splyTy == "INTER") o["iamt"] = toRupees(agg.igst);
        else { o["camt"] = toRupees(agg.cgst); o["samt"] = toRupees(agg.sgst); }
        b2csArr.append(o);
    }

    int hsnIdx = 1;
    for (const HsnRow& h : hsnSummary(b)) {
        hsnArr.append(QJsonObject{
            {"num", hsnIdx++}, {"hsn_sc", h.hsn}, {"desc", h.description},
            {"uqc", h.uqc.isEmpty() ? QStringLiteral("OTH") : h.uqc.toUpper()},
            {"qty", toQtyDouble(h.totalQty)}, {"val", toRupees(h.taxable + h.totalTax())},
            {"txval", toRupees(h.taxable)}, {"iamt", toRupees(h.igst)},
            {"camt", toRupees(h.cgst)}, {"samt", toRupees(h.sgst)}
        });
    }

    QJsonObject root{
        {"gstin", sellerGstin.trimmed().toUpper()},
        {"fp", fpMMYYYY},
        {"version", "GST3.1.6"},
        {"hash", "hash"},
        {"b2b", b2bArr},
        {"b2cs", b2csArr},
        {"cdnr", cdnrArr},
        {"hsn", QJsonObject{{"data", hsnArr}}}
    };
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QByteArray exportGstr3bJson(const Books& b, const QString& sellerGstin, const QString& fpMMYYYY) {
    const GstSummary g = gstSummary(b);
    const GstLine net = g.net();

    QJsonArray unregInter;
    for (const Gstr1Row& r : gstr1Report(b)) {
        if (r.section == "B2C" && r.igst > 0) {
            unregInter.append(QJsonObject{
                {"pos", gstStateCodeFromGstin(sellerGstin).isEmpty() ? QStringLiteral("19") : gstStateCodeFromGstin(sellerGstin)},
                {"txval", toRupees(r.taxable)},
                {"iamt", toRupees(r.igst)}
            });
        }
    }

    QJsonObject root{
        {"gstin", sellerGstin.trimmed().toUpper()},
        {"ret_period", fpMMYYYY},
        {"sup_details", QJsonObject{
            {"osup_det", QJsonObject{
                {"txval", toRupees(g.outward.taxable)},
                {"iamt", toRupees(g.outward.igst)},
                {"camt", toRupees(g.outward.cgst)},
                {"samt", toRupees(g.outward.sgst)},
                {"csamt", 0}
            }}
        }},
        {"inter_sup", QJsonObject{{"unreg_details", unregInter}}},
        {"itc_elg", QJsonObject{
            {"itc_avl", QJsonArray{QJsonObject{
                {"ty", "OTH"},
                {"iamt", toRupees(g.inward.igst)},
                {"camt", toRupees(g.inward.cgst)},
                {"samt", toRupees(g.inward.sgst)},
                {"csamt", 0}
            }}}
        }},
        {"net_tax_payable", QJsonObject{
            {"igst", toRupees(net.igst)},
            {"cgst", toRupees(net.cgst)},
            {"sgst", toRupees(net.sgst)}
        }}
    };
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QByteArray exportEInvoiceJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v) {
    const ParsedInvParty p = inspectInvoice(b, v);
    const QString sCode = gstStateCodeFromGstin(seller.gstin).isEmpty() ? QStringLiteral("19") : gstStateCodeFromGstin(seller.gstin);
    const QString bCode = posCode(v, p.party, seller.gstin);
    const QString docNo = v.refNo.isEmpty() ? QString("%1/%2").arg(v.type.left(3).toUpper()).arg(v.number) : v.refNo;
    QString docTyp = QStringLiteral("INV");
    if (v.type == "CreditNote") docTyp = QStringLiteral("CRN");
    else if (v.type == "DebitNote") docTyp = QStringLiteral("DBN");

    QJsonArray itemList;
    int sl = 1;
    if (!v.items.isEmpty()) {
        for (const InventoryEntry& ie : v.items) {
            const StockItem sit = b.stockItemById.value(ie.itemId);
            const Unit u = b.unitById.value(sit.unitId);
            const GstAmounts ga = gstOn(ie.amount, sit.gstRateBp, p.inter);
            itemList.append(QJsonObject{
                {"SlNo", QString::number(sl++)},
                {"PrdDesc", sit.name},
                {"IsServc", "N"},
                {"HsnCd", sit.hsn.isEmpty() ? QStringLiteral("0000") : sit.hsn},
                {"Qty", toQtyDouble(ie.qtyMilli)},
                {"Unit", u.symbol.isEmpty() ? QStringLiteral("NOS") : u.symbol.toUpper()},
                {"UnitPrice", toRupees(ie.rate)},
                {"TotAmt", toRupees(ie.amount)},
                {"Discount", 0},
                {"AssAmt", toRupees(ie.amount)},
                {"GstRt", double(sit.gstRateBp) / 100.0},
                {"IgstAmt", toRupees(ga.igst)},
                {"CgstAmt", toRupees(ga.cgst)},
                {"SgstAmt", toRupees(ga.sgst)},
                {"TotItemVal", toRupees(ie.amount + ga.total())}
            });
        }
    } else {
        for (const VoucherEntry& e : p.accountLines) {
            const Ledger led = b.ledgerById.value(e.ledgerId);
            const GstAmounts ga = gstOn(e.amount, led.gstRateBp, p.inter);
            itemList.append(QJsonObject{
                {"SlNo", QString::number(sl++)},
                {"PrdDesc", led.name},
                {"IsServc", "Y"},
                {"HsnCd", "9983"},
                {"Qty", 1},
                {"Unit", "OTH"},
                {"UnitPrice", toRupees(e.amount)},
                {"TotAmt", toRupees(e.amount)},
                {"Discount", 0},
                {"AssAmt", toRupees(e.amount)},
                {"GstRt", double(led.gstRateBp) / 100.0},
                {"IgstAmt", toRupees(ga.igst)},
                {"CgstAmt", toRupees(ga.cgst)},
                {"SgstAmt", toRupees(ga.sgst)},
                {"TotItemVal", toRupees(e.amount + ga.total())}
            });
        }
    }

    QJsonObject doc{
        {"Version", "1.1"},
        {"TranDtls", QJsonObject{{"TaxSch", "GST"}, {"SupTyp", p.party.gstin.isEmpty() ? "B2C" : "B2B"}, {"RegRev", "N"}}},
        {"DocDtls", QJsonObject{{"Typ", docTyp}, {"No", docNo}, {"Dt", v.date.toString("dd/MM/yyyy")}}},
        {"SellerDtls", QJsonObject{
            {"Gstin", seller.gstin}, {"LglNm", companyName}, {"Addr1", seller.address.isEmpty() ? companyName : seller.address},
            {"Loc", seller.stateName.isEmpty() ? gstStateName(sCode) : seller.stateName}, {"Pin", 700001}, {"Stcd", sCode}
        }},
        {"BuyerDtls", QJsonObject{
            {"Gstin", p.party.gstin.isEmpty() ? QStringLiteral("URP") : p.party.gstin},
            {"LglNm", p.party.name}, {"Pos", bCode}, {"Addr1", p.party.name},
            {"Loc", gstStateName(bCode)}, {"Pin", 700001}, {"Stcd", bCode}
        }},
        {"ItemList", itemList},
        {"ValDtls", QJsonObject{
            {"AssVal", toRupees(p.taxable)},
            {"CgstVal", toRupees(p.cgst)}, {"SgstVal", toRupees(p.sgst)}, {"IgstVal", toRupees(p.igst)},
            {"TotInvVal", toRupees(p.total)}
        }}
    };
    if (!v.vehicleNo.isEmpty() || v.distanceKm > 0) {
        doc["EwbDtls"] = QJsonObject{
            {"TransName", v.transporter}, {"Distance", v.distanceKm}, {"VehNo", v.vehicleNo}, {"TransMode", "1"}
        };
    }
    return QJsonDocument(QJsonArray{doc}).toJson(QJsonDocument::Indented);
}

QByteArray exportEwayBillJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v) {
    const ParsedInvParty p = inspectInvoice(b, v);
    const bool outward = (v.type == "Sales" || v.type == "DebitNote");
    const QString sCode = gstStateCodeFromGstin(seller.gstin).isEmpty() ? QStringLiteral("19") : gstStateCodeFromGstin(seller.gstin);
    const QString bCode = posCode(v, p.party, seller.gstin);
    const QString docNo = v.refNo.isEmpty() ? QString("%1/%2").arg(v.type.left(3).toUpper()).arg(v.number) : v.refNo;

    QJsonArray itemList;
    int sl = 1;
    for (const InventoryEntry& ie : v.items) {
        const StockItem sit = b.stockItemById.value(ie.itemId);
        const Unit u = b.unitById.value(sit.unitId);
        const double ratePct = double(sit.gstRateBp) / 100.0;
        itemList.append(QJsonObject{
            {"itemNo", sl++}, {"productName", sit.name}, {"productDesc", sit.name},
            {"hsnCode", sit.hsn.toInt()},
            {"quantity", toQtyDouble(ie.qtyMilli)},
            {"qtyUnit", u.symbol.isEmpty() ? QStringLiteral("NOS") : u.symbol.toUpper()},
            {"taxableAmount", toRupees(ie.amount)},
            {"cgstRate", p.inter ? 0.0 : ratePct / 2.0},
            {"sgstRate", p.inter ? 0.0 : ratePct / 2.0},
            {"igstRate", p.inter ? ratePct : 0.0}
        });
    }

    QJsonObject bill{
        {"supplyType", outward ? "O" : "I"},
        {"subSupplyType", 1},
        {"docType", "INV"},
        {"docNo", docNo},
        {"docDate", v.date.toString("dd/MM/yyyy")},
        {"fromGstin", outward ? seller.gstin : (p.party.gstin.isEmpty() ? QStringLiteral("URP") : p.party.gstin)},
        {"fromTrdName", outward ? companyName : p.party.name},
        {"fromStateCode", (outward ? sCode : bCode).toInt()},
        {"toGstin", outward ? (p.party.gstin.isEmpty() ? QStringLiteral("URP") : p.party.gstin) : seller.gstin},
        {"toTrdName", outward ? p.party.name : companyName},
        {"toStateCode", (outward ? bCode : sCode).toInt()},
        {"totalValue", toRupees(p.taxable)},
        {"cgstValue", toRupees(p.cgst)}, {"sgstValue", toRupees(p.sgst)}, {"igstValue", toRupees(p.igst)},
        {"totInvValue", toRupees(p.total)},
        {"transMode", 1},
        {"transDistance", v.distanceKm},
        {"transporterName", v.transporter},
        {"vehicleNo", v.vehicleNo},
        {"itemList", itemList}
    };
    return QJsonDocument(QJsonObject{{"version", "1.0.08"}, {"billLists", QJsonArray{bill}}}).toJson(QJsonDocument::Indented);
}

} // namespace core
