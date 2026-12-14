#include "core/GstExport.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QtMath>
#include "core/Reports.h"
#include "core/Tax.h"

namespace core {

namespace {
double toRupees(Paise p) { return double(p) / 100.0; }
double toQtyDouble(MilliQty q) { return double(q) / 1000.0; }

QString sanitizeAscii(QString s, int maxLen = 100) {
    s = s.trimmed();
    QString out;
    out.reserve(s.size());
    for (QChar ch : s) {
        if (ch.unicode() >= 32 && ch.unicode() <= 126) out += ch;
        else if (ch.isSpace()) out += QLatin1Char(' ');
    }
    if (out.size() > maxLen) out.truncate(maxLen);
    return out;
}

QString ledgerGstKind(const Ledger& l) {
    if (!l.taxKind.isEmpty()) return l.taxKind;
    QString c = l.name;
    c.remove(' ');
    if (c.contains("CGST", Qt::CaseInsensitive)) return QStringLiteral("CGST");
    if (c.contains("SGST", Qt::CaseInsensitive)) return QStringLiteral("SGST");
    if (c.contains("IGST", Qt::CaseInsensitive)) return QStringLiteral("IGST");
    return {};
}

bool ledgerIsRoundOff(const Ledger& l) {
    QString c = l.name;
    c.remove(' ');
    return c.contains("round", Qt::CaseInsensitive);
}

bool isValidGstRateBp(int bp) {
    static const int kRates[] = {0, 10, 25, 100, 150, 300, 500, 600, 750, 1200, 1800, 2800, 4000};
    for (int r : kRates) if (r == bp) return true;
    return false;
}

struct ParsedInvParty {
    Ledger party;
    Paise total = 0, taxable = 0, cgst = 0, sgst = 0, igst = 0;
    Paise roundOff = 0, otherCharges = 0, discount = 0;
    bool inter = false;
    QVector<VoucherEntry> accountLines;
};

ParsedInvParty inspectInvoice(const Books& b, const Voucher& v) {
    ParsedInvParty r;
    const bool pDr = (v.type == "Sales" || v.type == "DebitNote");
    for (const VoucherEntry& e : v.entries) {
        const Ledger l = b.ledgerById.value(e.ledgerId);
        const bool onPartySide = (e.isDebit == pDr);
        const bool isPartyGrp = (l.groupId == "grp.debtors" || l.groupId == "grp.creditors" ||
                                 l.groupId == "grp.cash" || l.groupId == "grp.bank" || l.groupId == "grp.bankod");
        if (onPartySide && isPartyGrp) {
            if (r.party.id.isEmpty()) r.party = l;
            r.total += e.amount;
            continue;
        }
        const Paise signedAmt = onPartySide ? -e.amount : e.amount;
        const QString tk = ledgerGstKind(l);
        if (tk == "CGST") r.cgst += signedAmt;
        else if (tk == "SGST") r.sgst += signedAmt;
        else if (tk == "IGST") r.igst += signedAmt;
        else if (ledgerIsRoundOff(l)) r.roundOff += signedAmt;
        else if (!v.items.isEmpty() && (l.groupId == "grp.indirectexp" || l.groupId == "grp.indirectinc" ||
                                        l.groupId == "grp.directexp" || l.groupId == "grp.directinc")) {
            if (signedAmt < 0) r.discount += (-signedAmt);
            else r.otherCharges += signedAmt;
        } else {
            r.taxable += signedAmt;
            r.accountLines.push_back(e);
        }
    }
    if (!v.items.isEmpty()) {
        Paise itemSum = 0;
        for (const InventoryEntry& ie : v.items) itemSum += ie.amount;
        if (itemSum > 0) r.taxable = itemSum;
    }
    if (r.total == 0) {
        r.total = r.taxable + r.cgst + r.sgst + r.igst + r.otherCharges + r.roundOff - r.discount;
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

int defaultPinForState(const QString& sc) {
    static const QHash<QString, int> kDefaultPin = {
        {"01",190001},{"02",171001},{"03",141001},{"04",160001},{"05",248001},{"06",122001},
        {"07",110001},{"08",302001},{"09",226001},{"10",800001},{"11",737101},{"12",791111},
        {"13",797001},{"14",795001},{"15",796001},{"16",799001},{"17",793001},{"18",781001},
        {"19",700001},{"20",834001},{"21",751001},{"22",492001},{"23",462001},{"24",380001},
        {"26",396210},{"27",400001},{"29",560001},{"30",403001},{"31",682555},{"32",682001},
        {"33",600001},{"34",605001},{"35",744101},{"36",500001},{"37",520001},{"38",194101},
        {"96",999999},{"97",999999}
    };
    return kDefaultPin.value(sc, 700001);
}
} // namespace

bool isValidPincodeForState(const QString& pincode, const QString& stateCode) {
    const QString pin = pincode.trimmed();
    if (stateCode == "96" || stateCode == "97") return pin.isEmpty() || pin == "999999";
    if (pin.isEmpty()) return true; // optional when master pincode not stored
    static const QRegularExpression pinRe(QStringLiteral("^\\d{6}$"));
    if (!pinRe.match(pin).hasMatch()) return false;
    const int p2 = pin.left(2).toInt();
    static const QHash<QString, QPair<int, int>> kRanges = {
        {"01",{18,19}},{"02",{17,17}},{"03",{14,16}},{"04",{14,16}},{"05",{24,26}},
        {"06",{12,13}},{"07",{11,11}},{"08",{30,34}},{"09",{20,28}},{"10",{80,85}},
        {"11",{73,73}},{"12",{79,79}},{"13",{79,79}},{"14",{79,79}},{"15",{79,79}},
        {"16",{79,79}},{"17",{79,79}},{"18",{78,78}},{"19",{70,74}},{"20",{81,83}},
        {"21",{75,77}},{"22",{49,49}},{"23",{45,48}},{"24",{36,39}},{"26",{39,39}},
        {"27",{40,44}},{"29",{56,59}},{"30",{40,40}},{"31",{68,68}},{"32",{67,69}},
        {"33",{60,64}},{"34",{53,60}},{"35",{74,74}},{"36",{50,50}},{"37",{51,53}},
        {"38",{19,19}}
    };
    if (!kRanges.contains(stateCode)) return true;
    const auto rg = kRanges.value(stateCode);
    return p2 >= rg.first && p2 <= rg.second;
}

QString nicErrorDescription(const QString& code) {
    static const QHash<QString, QString> kNic = {
        {"2150", "Duplicate IRN — Invoice already registered on NIC IRP (fetch existing IRN details)."},
        {"2148", "e-Way Bill for this IRN is blocked directly — fallback to standalone EWB generation."},
        {"2283", "IRN details older than 2 days cannot be retrieved via standard Get-IRN endpoint."},
        {"4002", "e-Way Bill already generated for this IRN — retrieve existing EWB No."},
        {"2174", "HSN code is invalid or missing in GST master."},
        {"2182", "Recipient GSTIN is inactive / cancelled or invalid."},
        {"2265", "Recipient State Code does not match Pincode."},
        {"3028", "Supply Type mismatch with Supplier/Recipient GSTINs (B2B vs SEZ/EXP)."},
        {"604",  "Timeout / Duplicate request on EWB portal — check GetEwayBillsByDate to link existing EWB."},
        {"238",  "Invalid Vehicle Number format (e.g. WB02AB1234)."},
        {"312",  "Validity extension allowed only within +/- 8 hours of EWB expiry."}
    };
    return kNic.value(code.trimmed());
}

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
        {"37","Andhra Pradesh"}, {"38","Ladakh"}, {"96","Other Country"}, {"97","Other Territory"},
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

QStringList validateEInvoice(const Books& b, const QString& companyName,
                             const CompanyProfile& seller, const Voucher& v) {
    Q_UNUSED(companyName);
    QStringList errs;
    const ParsedInvParty p = inspectInvoice(b, v);
    const QString sGstin = seller.gstin.trimmed().toUpper();
    const QString sCode = gstStateCodeFromGstin(sGstin);
    const QString bCode = posCode(v, p.party, sGstin);
    const QString docNo = v.refNo.isEmpty() ? QString("%1/%2").arg(v.type.left(3).toUpper()).arg(v.number) : v.refNo.trimmed();

    if (!isValidGstin(sGstin)) errs << QStringLiteral("Seller GSTIN is missing or invalid (configure in F11 Features).");
    if (p.party.gstin.isEmpty() && !v.isReverseCharge)
        errs << QStringLiteral("e-Invoice requires Buyer GSTIN (B2C invoices cannot generate IRN directly).");
    else if (!p.party.gstin.isEmpty() && !isValidGstin(p.party.gstin))
        errs << QStringLiteral("Buyer GSTIN \"%1\" is invalid.").arg(p.party.gstin);

    static const QRegularExpression docRe(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9\\-\\/]{0,15}$"));
    if (!docRe.match(docNo).hasMatch())
        errs << QStringLiteral("Invoice No. \"%1\" exceeds 16 chars or contains invalid characters for NIC IRP.").arg(docNo);

    if (!v.items.isEmpty()) {
        if (v.items.size() > 1000) errs << QStringLiteral("NIC e-Invoice supports at most 1,000 line items per invoice.");
        for (int i = 0; i < v.items.size(); ++i) {
            const StockItem sit = b.stockItemById.value(v.items[i].itemId);
            const QString hsn = sit.hsn.trimmed();
            if (!(hsn.size() == 4 || hsn.size() == 6 || hsn.size() == 8) || !hsn.toLongLong())
                errs << QStringLiteral("Item \"%1\" needs a valid 4/6/8-digit HSN code.").arg(sit.name);
            if (!isValidGstRateBp(sit.gstRateBp))
                errs << QStringLiteral("Item \"%1\" GST rate %2% is not a valid NIC slab.").arg(sit.name).arg(double(sit.gstRateBp) / 100.0);
        }
    } else if (p.accountLines.isEmpty()) {
        errs << QStringLiteral("No item or accounting lines found on invoice.");
    }

    const QString fromPin = v.fromPincode.trimmed().isEmpty() ? seller.pincode.trimmed() : v.fromPincode.trimmed();
    if (!fromPin.isEmpty() && !isValidPincodeForState(fromPin, sCode))
        errs << QStringLiteral("Seller Pincode %1 does not match state code %2.").arg(fromPin, sCode);
    if (!v.toPincode.trimmed().isEmpty() && !isValidPincodeForState(v.toPincode, bCode))
        errs << QStringLiteral("Buyer Pincode %1 does not match state code %2.").arg(v.toPincode, bCode);
    return errs;
}

QStringList validateEwayBill(const Books& b, const QString& companyName,
                             const CompanyProfile& seller, const Voucher& v) {
    Q_UNUSED(companyName);
    QStringList errs;
    const ParsedInvParty p = inspectInvoice(b, v);
    const QString sCode = gstStateCodeFromGstin(seller.gstin).isEmpty() ? QStringLiteral("19") : gstStateCodeFromGstin(seller.gstin);
    const QString bCode = posCode(v, p.party, seller.gstin);

    bool hasGoods = false;
    QSet<QString> distinctGroups;
    for (const InventoryEntry& ie : v.items) {
        const StockItem sit = b.stockItemById.value(ie.itemId);
        const Unit u = b.unitById.value(sit.unitId);
        if (!sit.hsn.startsWith("99")) hasGoods = true;
        if (sit.hsn.trimmed().isEmpty())
            errs << QStringLiteral("Item \"%1\" is missing HSN code required for e-Way Bill.").arg(sit.name);
        distinctGroups.insert(sit.hsn + "|" + u.symbol + "|" + QString::number(sit.gstRateBp));
    }
    if (!hasGoods && !v.items.isEmpty())
        errs << QStringLiteral("e-Way Bill cannot be generated for service-only invoices (all HSNs start with 99).");
    if (distinctGroups.size() > 250)
        errs << QStringLiteral("Consolidated HSN/UOM/rate rows (%1) exceed NIC EWB limit of 250.").arg(distinctGroups.size());

    if (v.distanceKm < 0 || v.distanceKm >= 4000)
        errs << QStringLiteral("Distance must be between 0 and 3999 km.");

    const QString mode = v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode;
    const bool hasTransId = !v.transporterId.trimmed().isEmpty();
    if (mode == "1" && v.vehicleNo.trimmed().isEmpty() && !hasTransId)
        errs << QStringLiteral("Road transport requires Vehicle No. (Part-B) or Transporter ID (Part-A).");
    else if (mode == "4" && (v.vehicleNo.trimmed().isEmpty() || v.transDocNo.trimmed().isEmpty()))
        errs << QStringLiteral("Ship transport requires both Vehicle/Vessel No. and Bill of Lading No.");
    else if ((mode == "2" || mode == "3") && v.transDocNo.trimmed().isEmpty() && !hasTransId)
        errs << QStringLiteral("Rail / Air transport requires RR / Airway Bill No. (or Transporter ID).");

    const QString fromPin = v.fromPincode.trimmed().isEmpty() ? seller.pincode.trimmed() : v.fromPincode.trimmed();
    if (!fromPin.isEmpty() && !isValidPincodeForState(fromPin, sCode))
        errs << QStringLiteral("Consignor Pincode %1 does not match state %2.").arg(fromPin, sCode);
    if (!v.toPincode.trimmed().isEmpty() && !isValidPincodeForState(v.toPincode, bCode))
        errs << QStringLiteral("Consignee Pincode %1 does not match state %2.").arg(v.toPincode, bCode);
    return errs;
}

QByteArray exportEInvoiceJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v) {
    const ParsedInvParty p = inspectInvoice(b, v);
    const QString sCode = gstStateCodeFromGstin(seller.gstin).isEmpty() ? QStringLiteral("19") : gstStateCodeFromGstin(seller.gstin);
    const QString bCode = posCode(v, p.party, seller.gstin);
    const QString docNo = v.refNo.isEmpty() ? QString("%1/%2").arg(v.type.left(3).toUpper()).arg(v.number) : v.refNo.trimmed();
    QString docTyp = QStringLiteral("INV");
    if (v.type == "CreditNote") docTyp = QStringLiteral("CRN");
    else if (v.type == "DebitNote") docTyp = QStringLiteral("DBN");

    QString supTyp = p.party.gstin.isEmpty() ? QStringLiteral("B2C") : QStringLiteral("B2B");
    if (bCode == "96") supTyp = (p.igst > 0) ? QStringLiteral("EXPWP") : QStringLiteral("EXPWOP");
    else if (v.isReverseCharge && p.party.gstin.isEmpty()) supTyp = QStringLiteral("RCMDOM");

    QJsonArray itemList;
    int sl = 1;
    // Track item-level tax totals with residual carry for exact reconciliation against ValDtls
    Paise sumItemCg = 0, sumItemSg = 0, sumItemIg = 0;
    if (!v.items.isEmpty()) {
        for (int idx = 0; idx < v.items.size(); ++idx) {
            const InventoryEntry& ie = v.items[idx];
            const StockItem sit = b.stockItemById.value(ie.itemId);
            const Unit u = b.unitById.value(sit.unitId);
            GstAmounts ga = gstOn(ie.amount, sit.gstRateBp, p.inter);
            if (idx == v.items.size() - 1) {
                if (p.inter && p.igst > 0) ga.igst = qMax<Paise>(0, p.igst - sumItemIg);
                else {
                    if (p.cgst > 0) ga.cgst = qMax<Paise>(0, p.cgst - sumItemCg);
                    if (p.sgst > 0) ga.sgst = qMax<Paise>(0, p.sgst - sumItemSg);
                }
            }
            sumItemCg += ga.cgst; sumItemSg += ga.sgst; sumItemIg += ga.igst;

            const bool isSvc = sit.hsn.startsWith("99");
            const double unitPrice = (ie.qtyMilli > 0) ? (double(ie.amount) / 100.0) / (double(ie.qtyMilli) / 1000.0) : toRupees(ie.rate);
            itemList.append(QJsonObject{
                {"SlNo", QString::number(sl++)},
                {"PrdDesc", sanitizeAscii(sit.name, 300)},
                {"IsServc", isSvc ? "Y" : "N"},
                {"HsnCd", sit.hsn.isEmpty() ? QStringLiteral("0000") : sit.hsn},
                {"Qty", toQtyDouble(ie.qtyMilli)},
                {"Unit", u.symbol.isEmpty() ? QStringLiteral("NOS") : u.symbol.left(8).toUpper()},
                {"UnitPrice", qRound64(unitPrice * 1000.0) / 1000.0},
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
                {"PrdDesc", sanitizeAscii(led.name, 300)},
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

    const int sPin = (v.fromPincode.toInt() > 0) ? v.fromPincode.toInt()
                   : (seller.pincode.toInt() > 0 ? seller.pincode.toInt() : defaultPinForState(sCode));
    const int bPin = (v.toPincode.toInt() > 0) ? v.toPincode.toInt() : defaultPinForState(bCode);

    // india-compliance ValDtls adjustment: Discount / OthChrg / RndOffAmt
    const Paise effTax = p.cgst + p.sgst + p.igst;
    const Paise residual = p.total - (p.taxable + effTax + p.roundOff + p.otherCharges - p.discount);
    Paise rndOff = p.roundOff;
    Paise othChrg = p.otherCharges;
    Paise discAmt = p.discount;
    if (residual != 0) {
        if (qAbs(residual) < 10) rndOff += residual;
        else if (residual > 0) othChrg += residual;
        else discAmt += (-residual);
    }

    QJsonObject doc{
        {"Version", "1.1"},
        {"TranDtls", QJsonObject{{"TaxSch", "GST"}, {"SupTyp", supTyp}, {"RegRev", v.isReverseCharge ? "Y" : "N"}}},
        {"DocDtls", QJsonObject{{"Typ", docTyp}, {"No", docNo.left(16)}, {"Dt", v.date.toString("dd/MM/yyyy")}}},
        {"SellerDtls", QJsonObject{
            {"Gstin", seller.gstin.trimmed().toUpper()},
            {"LglNm", sanitizeAscii(companyName, 100)},
            {"Addr1", sanitizeAscii(seller.address.isEmpty() ? companyName : seller.address, 100)},
            {"Loc", sanitizeAscii(seller.stateName.isEmpty() ? gstStateName(sCode) : seller.stateName, 50)},
            {"Pin", sPin}, {"Stcd", sCode}
        }},
        {"BuyerDtls", QJsonObject{
            {"Gstin", p.party.gstin.isEmpty() ? QStringLiteral("URP") : p.party.gstin.trimmed().toUpper()},
            {"LglNm", sanitizeAscii(p.party.name, 100)},
            {"Pos", bCode},
            {"Addr1", sanitizeAscii(p.party.name, 100)},
            {"Loc", sanitizeAscii(gstStateName(bCode), 50)},
            {"Pin", bPin}, {"Stcd", bCode}
        }},
        {"ItemList", itemList},
        {"ValDtls", QJsonObject{
            {"AssVal", toRupees(p.taxable)},
            {"CgstVal", toRupees(p.cgst)},
            {"SgstVal", toRupees(p.sgst)},
            {"IgstVal", toRupees(p.igst)},
            {"Discount", toRupees(discAmt)},
            {"OthChrg", toRupees(othChrg)},
            {"RndOffAmt", toRupees(rndOff)},
            {"TotInvVal", toRupees(p.total)}
        }}
    };
    if (docTyp == "CRN" && !v.refNo.isEmpty()) {
        doc["RefDtls"] = QJsonObject{
            {"PrecDocDtls", QJsonArray{QJsonObject{
                {"InvNo", v.refNo.left(16)},
                {"InvDt", (v.refDate.isValid() ? v.refDate : v.date).toString("dd/MM/yyyy")}
            }}}
        };
    }
    if (!v.vehicleNo.isEmpty() || v.distanceKm > 0 || !v.transporterId.isEmpty() || !v.transporter.isEmpty()) {
        QJsonObject ewb{
            {"TransId", v.transporterId.trimmed().toUpper()},
            {"TransName", sanitizeAscii(v.transporter, 100)},
            {"TransMode", v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode},
            {"Distance", qBound(0, v.distanceKm, 3999)},
            {"VehNo", v.vehicleNo.trimmed().toUpper()},
            {"VehType", v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType}
        };
        if (!v.transDocNo.isEmpty()) ewb["TransDocNo"] = v.transDocNo.trimmed();
        if (v.transDocDate.isValid()) ewb["TransDocDt"] = v.transDocDate.toString("dd/MM/yyyy");
        doc["EwbDtls"] = ewb;
    }
    return QJsonDocument(QJsonArray{doc}).toJson(QJsonDocument::Indented);
}

QByteArray exportEwayBillJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v, bool offlineFormat) {
    const ParsedInvParty p = inspectInvoice(b, v);
    const bool outward = (v.type == "Sales" || v.type == "DebitNote");
    const QString sCode = gstStateCodeFromGstin(seller.gstin).isEmpty() ? QStringLiteral("19") : gstStateCodeFromGstin(seller.gstin);
    const QString bCode = posCode(v, p.party, seller.gstin);
    const QString docNo = v.refNo.isEmpty() ? QString("%1/%2").arg(v.type.left(3).toUpper()).arg(v.number) : v.refNo.trimmed();

    bool allExempt = !v.items.isEmpty();
    for (const InventoryEntry& ie : v.items) {
        if (b.stockItemById.value(ie.itemId).gstRateBp > 0) { allExempt = false; break; }
    }
    const QString docType = (allExempt || bCode == "96") ? QStringLiteral("BIL") : QStringLiteral("INV");

    // Auto-consolidate by (hsnCode, qtyUnit, gstRateBp) if items exceed 250 (india-compliance ITEM_LIMIT)
    struct ConsItem {
        QString name, hsn, unit;
        MilliQty qty = 0;
        Paise taxable = 0;
        int rateBp = 0;
    };
    QVector<ConsItem> consolidated;
    if (v.items.size() > 250) {
        QHash<QString, int> idxByKey;
        for (const InventoryEntry& ie : v.items) {
            const StockItem sit = b.stockItemById.value(ie.itemId);
            const Unit u = b.unitById.value(sit.unitId);
            const QString unitSym = u.symbol.isEmpty() ? QStringLiteral("NOS") : u.symbol.toUpper();
            const QString key = sit.hsn + "|" + unitSym + "|" + QString::number(sit.gstRateBp);
            if (idxByKey.contains(key)) {
                ConsItem& ci = consolidated[idxByKey.value(key)];
                ci.qty += ie.qtyMilli;
                ci.taxable += ie.amount;
            } else {
                idxByKey.insert(key, consolidated.size());
                consolidated.push_back({sit.name, sit.hsn, unitSym, ie.qtyMilli, ie.amount, sit.gstRateBp});
            }
        }
    } else {
        for (const InventoryEntry& ie : v.items) {
            const StockItem sit = b.stockItemById.value(ie.itemId);
            const Unit u = b.unitById.value(sit.unitId);
            consolidated.push_back({sit.name, sit.hsn, u.symbol.isEmpty() ? QStringLiteral("NOS") : u.symbol.toUpper(),
                                    ie.qtyMilli, ie.amount, sit.gstRateBp});
        }
    }

    QJsonArray itemList;
    int sl = 1;
    QString mainHsn;
    Paise maxTaxable = -1;
    for (const ConsItem& ci : consolidated) {
        if (ci.taxable > maxTaxable) { maxTaxable = ci.taxable; mainHsn = ci.hsn; }
        const double ratePct = v.isReverseCharge ? 0.0 : (double(ci.rateBp) / 100.0);
        itemList.append(QJsonObject{
            {"itemNo", sl++},
            {"productName", sanitizeAscii(ci.name, 100)},
            {"productDesc", sanitizeAscii(ci.name, 100)},
            {"hsnCode", ci.hsn.toInt()},
            {"quantity", toQtyDouble(ci.qty)},
            {"qtyUnit", ci.unit.left(3)},
            {"taxableAmount", toRupees(ci.taxable)},
            {"cgstRate", p.inter ? 0.0 : ratePct / 2.0},
            {"sgstRate", p.inter ? 0.0 : ratePct / 2.0},
            {"igstRate", p.inter ? ratePct : 0.0},
            {"cessRate", 0.0},
            {"cessNonadvol", 0.0}
        });
    }

    const int sPin = (v.fromPincode.toInt() > 0) ? v.fromPincode.toInt()
                   : (seller.pincode.toInt() > 0 ? seller.pincode.toInt() : defaultPinForState(sCode));
    const int bPin = (v.toPincode.toInt() > 0) ? v.toPincode.toInt() : defaultPinForState(bCode);
    const int fromPin = outward ? sPin : bPin;
    const int toPin   = outward ? bPin : sPin;
    const int effDist = (v.distanceKm == 0 && fromPin == toPin) ? 1 : qBound(0, v.distanceKm, 3999);
    const Paise otherValue = p.roundOff + p.otherCharges - p.discount;
    const Paise cg = v.isReverseCharge ? 0 : p.cgst;
    const Paise sg = v.isReverseCharge ? 0 : p.sgst;
    const Paise ig = v.isReverseCharge ? 0 : p.igst;

    QJsonObject bill{
        {"supplyType", outward ? "O" : "I"},
        {"subSupplyType", v.subSupplyType > 0 ? v.subSupplyType : 1},
        {"docType", docType},
        {"docNo", docNo.left(16)},
        {"docDate", v.date.toString("dd/MM/yyyy")},
        {"fromGstin", outward ? seller.gstin.trimmed().toUpper() : (p.party.gstin.isEmpty() ? QStringLiteral("URP") : p.party.gstin.trimmed().toUpper())},
        {"fromTrdName", sanitizeAscii(outward ? companyName : p.party.name, 100)},
        {"fromStateCode", (outward ? sCode : bCode).toInt()},
        {"fromPincode", fromPin},
        {"toGstin", outward ? (p.party.gstin.isEmpty() ? QStringLiteral("URP") : p.party.gstin.trimmed().toUpper()) : seller.gstin.trimmed().toUpper()},
        {"toTrdName", sanitizeAscii(outward ? p.party.name : companyName, 100)},
        {"toStateCode", (outward ? bCode : sCode).toInt()},
        {"toPincode", toPin},
        {"transactionType", 1},
        {"totalValue", toRupees(p.taxable)},
        {"cgstValue", toRupees(cg)}, {"sgstValue", toRupees(sg)}, {"igstValue", toRupees(ig)},
        {"cessValue", 0.0},
        {offlineFormat ? QStringLiteral("OthValue") : QStringLiteral("otherValue"), toRupees(otherValue)},
        {"totInvValue", toRupees(p.total)},
        {"mainHsnCode", mainHsn.toInt()},
        {"transMode", (v.transMode.toInt() > 0) ? v.transMode.toInt() : 1},
        {"transDistance", effDist},
        {"transporterId", v.transporterId.trimmed().toUpper()},
        {"transporterName", sanitizeAscii(v.transporter, 100)},
        {"transDocNo", v.transDocNo.trimmed()},
        {"transDocDate", v.transDocDate.isValid() ? v.transDocDate.toString("dd/MM/yyyy") : QString()},
        {"vehicleNo", v.vehicleNo.trimmed().toUpper()},
        {"vehicleType", v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType},
        {"itemList", itemList}
    };
    if (offlineFormat) {
        return QJsonDocument(QJsonObject{{"version", "1.0.0621"}, {"billLists", QJsonArray{bill}}}).toJson(QJsonDocument::Indented);
    }
    return QJsonDocument(bill).toJson(QJsonDocument::Indented);
}

QByteArray exportCancelIrnJson(const Voucher& v, int reasonCode, const QString& remark) {
    QJsonObject obj{
        {"Irn", v.irn.trimmed()},
        {"CnlRsn", QString::number(qBound(1, reasonCode, 4))},
        {"CnlRem", sanitizeAscii(remark.isEmpty() ? QStringLiteral("Cancelled via ZBooks") : remark, 100)}
    };
    return QJsonDocument(obj).toJson(QJsonDocument::Indented);
}

QByteArray exportEwbByIrnJson(const Voucher& v) {
    QJsonObject obj{
        {"Irn", v.irn.trimmed()},
        {"Distance", qBound(0, v.distanceKm, 3999)},
        {"TransMode", v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode},
        {"TransId", v.transporterId.trimmed().toUpper()},
        {"TransName", sanitizeAscii(v.transporter, 100)},
        {"TransDocDt", v.transDocDate.isValid() ? v.transDocDate.toString("dd/MM/yyyy") : QString()},
        {"TransDocNo", v.transDocNo.trimmed()},
        {"VehNo", v.vehicleNo.trimmed().toUpper()},
        {"VehType", v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType}
    };
    return QJsonDocument(obj).toJson(QJsonDocument::Indented);
}

QByteArray exportUpdateVehicleJson(const Voucher& v, const QString& newVehNo, int reasonCode,
                                   const QString& reasonRem, const QString& fromPlace,
                                   const QString& fromStateCode) {
    QJsonObject obj{
        {"ewbNo", v.ewbNo.trimmed().toLongLong()},
        {"vehicleNo", newVehNo.trimmed().toUpper()},
        {"fromPlace", sanitizeAscii(fromPlace, 50)},
        {"fromState", fromStateCode.toInt()},
        {"reasonCode", QString::number(qBound(1, reasonCode, 4))},
        {"reasonRem", sanitizeAscii(reasonRem.isEmpty() ? QStringLiteral("Vehicle updated") : reasonRem, 50)},
        {"transDocNo", v.transDocNo.trimmed()},
        {"transDocDate", v.transDocDate.isValid() ? v.transDocDate.toString("dd/MM/yyyy") : QString()},
        {"transMode", v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode},
        {"vehicleType", v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType}
    };
    return QJsonDocument(obj).toJson(QJsonDocument::Indented);
}

QByteArray exportExtendEwbJson(const Voucher& v, int remainingDistanceKm, int reasonCode,
                               const QString& reasonRem, const QString& consignmentStatus,
                               const QString& transitType) {
    QJsonObject obj{
        {"ewbNo", v.ewbNo.trimmed().toLongLong()},
        {"vehicleNo", v.vehicleNo.trimmed().toUpper()},
        {"fromPlace", sanitizeAscii(v.placeOfSupply, 50)},
        {"fromState", v.placeOfSupply.left(2).toInt()},
        {"remainingDistance", qMax(1, remainingDistanceKm)},
        {"transDocNo", v.transDocNo.trimmed()},
        {"transDocDate", v.transDocDate.isValid() ? v.transDocDate.toString("dd/MM/yyyy") : QString()},
        {"transMode", v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode},
        {"extnRsnCode", reasonCode},
        {"extnRemarks", sanitizeAscii(reasonRem.isEmpty() ? QStringLiteral("In transit delay") : reasonRem, 50)},
        {"fromPincode", v.fromPincode.toInt()},
        {"consignmentStatus", consignmentStatus},
        {"transitType", transitType}
    };
    return QJsonDocument(obj).toJson(QJsonDocument::Indented);
}

QByteArray exportCancelEwbJson(const Voucher& v, int reasonCode, const QString& remark) {
    QJsonObject obj{
        {"ewbNo", v.ewbNo.trimmed().toLongLong()},
        {"cancelRsnCode", qBound(1, reasonCode, 4)},
        {"cancelRmrk", sanitizeAscii(remark.isEmpty() ? QStringLiteral("Cancelled via ZBooks") : remark, 50)}
    };
    return QJsonDocument(obj).toJson(QJsonDocument::Indented);
}

} // namespace core
