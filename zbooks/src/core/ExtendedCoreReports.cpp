#include "core/ExtendedCoreReports.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include "core/FinancialYear.h"
#include "core/GstExport.h"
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

// Ported from india-compliance BaseUtil.get_cleaner_bill_no():
// Strips FY tokens (2025-26, 2025-2026, 25-26, 2025/26), punctuation, spaces, and leading zeros.
QString cleanBillNo(QString s) {
    s = s.trimmed().toUpper();
    static const QRegularExpression fyRe(QStringLiteral("(?:20\\d{2}[-/]20\\d{2}|20\\d{2}[-/]\\d{2}|\\d{2}[-/]\\d{2})"));
    s.remove(fyRe);
    static const QRegularExpression sepRe(QStringLiteral("[\\s\\-/\\\\_.,:]+"));
    const QStringList parts = s.split(sepRe, Qt::SkipEmptyParts);
    QString out;
    for (QString p : parts) {
        while (p.size() > 1 && p.startsWith('0')) p.remove(0, 1);
        out += p;
    }
    return out;
}

int levenshteinDist(const QString& a, const QString& b) {
    const int n = a.size(), m = b.size();
    if (n == 0) return m;
    if (m == 0) return n;
    QVector<int> prev(m + 1), cur(m + 1);
    for (int j = 0; j <= m; ++j) prev[j] = j;
    for (int i = 1; i <= n; ++i) {
        cur[0] = i;
        for (int j = 1; j <= m; ++j) {
            const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            cur[j] = qMin(qMin(cur[j - 1] + 1, prev[j] + 1), prev[j - 1] + cost);
        }
        prev.swap(cur);
    }
    return prev[m];
}

// Returns true when clean bill nos match via inclusion or >= 90% similarity within +/- 10 days & same FY
bool fuzzyBillMatch(const QString& aRaw, const QString& bRaw, const QDate& da, const QDate& db) {
    if (da.isValid() && db.isValid()) {
        if (fyStartYear(da) != fyStartYear(db)) return false;
        if (qAbs(da.daysTo(db)) > 10) return false;
    }
    const QString a = cleanBillNo(aRaw);
    const QString b = cleanBillNo(bRaw);
    if (a.isEmpty() || b.isEmpty()) return false;
    if (a == b) return true;
    if (a.size() >= 3 && b.size() >= 3 && (a.contains(b) || b.contains(a))) return true;
    const int mx = qMax(a.size(), b.size());
    const int dist = levenshteinDist(a, b);
    return (mx > 0) && ((mx - dist) * 100 >= mx * 90);
}

QDate parseGstDate(const QString& s) {
    QDate d = QDate::fromString(s.trimmed(), "dd-MM-yyyy");
    if (d.isValid()) return d;
    d = QDate::fromString(s.trimmed(), "dd/MM/yyyy");
    if (d.isValid()) return d;
    return QDate::fromString(s.trimmed(), Qt::ISODate);
}

QString ledgerGstKind2(const Ledger& l) {
    if (!l.taxKind.isEmpty()) return l.taxKind;
    QString c = l.name;
    c.remove(' ');
    if (c.contains("CGST", Qt::CaseInsensitive)) return QStringLiteral("CGST");
    if (c.contains("SGST", Qt::CaseInsensitive)) return QStringLiteral("SGST");
    if (c.contains("IGST", Qt::CaseInsensitive)) return QStringLiteral("IGST");
    if (c.contains("TDS", Qt::CaseInsensitive))  return QStringLiteral("TDS");
    return {};
}

bool ledgerRoundOff2(const Ledger& l) {
    QString c = l.name;
    c.remove(' ');
    return c.contains("round", Qt::CaseInsensitive);
}

struct PortalInv {
    QString category, portalKey, gstin, name, invNo, pos, cfs, itcAvl, rsn, irn, imsAct;
    QDate date;
    bool rcm = false;
    Paise taxable = 0, igst = 0, cgst = 0, sgst = 0, cess = 0;
    bool matched = false;
    Paise tax() const { return igst + cgst + sgst + cess; }
};

struct BooksInv {
    Voucher v;
    Ledger party;
    QString invNo, pos;
    bool rcm = false;
    Paise taxable = 0, igst = 0, cgst = 0, sgst = 0;
    bool matched = false;
    Paise tax() const { return igst + cgst + sgst; }
};
} // namespace

RecoState parseRecoState(const QString& jsonText) {
    RecoState st;
    if (jsonText.trimmed().isEmpty()) return st;
    const QJsonObject obj = QJsonDocument::fromJson(jsonText.toUtf8()).object();
    const QJsonObject links = obj.value("links").toObject();
    for (auto it = links.constBegin(); it != links.constEnd(); ++it)
        st.manualLinks.insert(it.key(), it.value().toString());
    const QJsonObject acts = obj.value("actions").toObject();
    for (auto it = acts.constBegin(); it != acts.constEnd(); ++it)
        st.docActions.insert(it.key(), it.value().toString());
    return st;
}

QString serializeRecoState(const RecoState& state) {
    QJsonObject links, acts;
    for (auto it = state.manualLinks.constBegin(); it != state.manualLinks.constEnd(); ++it)
        links.insert(it.key(), it.value());
    for (auto it = state.docActions.constBegin(); it != state.docActions.constEnd(); ++it)
        acts.insert(it.key(), it.value());
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"links", links}, {"actions", acts}}).toJson(QJsonDocument::Compact));
}

QVector<Gstr2MatchRow> reconcileGstr2Json(const Books& b, const QByteArray& rawJson, QString* errorOut) {
    return reconcileGstr2Detailed(b, CompanyProfile{}, rawJson, RecoState{}, errorOut);
}

QVector<Gstr2MatchRow> reconcileGstr2Detailed(const Books& b, const CompanyProfile& profile, const QByteArray& rawJson,
                                              const RecoState& state, QString* errorOut) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = QObject::tr("Invalid GSTR-2A / 2B / IMS JSON: %1").arg(pe.errorString());
        return {};
    }

    QVector<PortalInv> portalList;
    const QJsonObject root = doc.object();

    auto addPortalItems = [&](PortalInv& pi, const QJsonObject& inv, int sign) {
        if (inv.contains("txval")) {
            pi.taxable += sign * jsonPaise(inv.value("txval"));
            pi.igst    += sign * jsonPaise(inv.value("igst"));
            pi.cgst    += sign * jsonPaise(inv.value("cgst"));
            pi.sgst    += sign * jsonPaise(inv.value("sgst"));
            pi.cess    += sign * jsonPaise(inv.value("cess"));
        }
        const QJsonArray itms = inv.contains("itms") ? inv.value("itms").toArray() : inv.value("items").toArray();
        for (const QJsonValue& itv : itms) {
            const QJsonObject it = itv.toObject();
            const QJsonObject det = it.contains("itm_det") ? it.value("itm_det").toObject() : it;
            pi.taxable += sign * jsonPaise(det.value("txval"));
            pi.igst    += sign * (jsonPaise(det.value("iamt")) + jsonPaise(det.value("igst")));
            pi.cgst    += sign * (jsonPaise(det.value("camt")) + jsonPaise(det.value("cgst")));
            pi.sgst    += sign * (jsonPaise(det.value("samt")) + jsonPaise(det.value("sgst")));
            pi.cess    += sign * (jsonPaise(det.value("csamt")) + jsonPaise(det.value("cess")));
        }
    };

    auto parseSupplierList = [&](const QJsonArray& arr, const QString& category, bool isCreditNote) {
        const int sign = isCreditNote ? -1 : 1;
        for (const QJsonValue& supVal : arr) {
            const QJsonObject sup = supVal.toObject();
            const QString ctin = sup.value("ctin").toString().trimmed().toUpper();
            const QString trdnm = sup.value("trdnm").toString().trimmed();
            const QString supCfs = sup.value("cfs").toString().trimmed().toUpper();

            QJsonArray invs;
            if (sup.contains("inv")) invs = sup.value("inv").toArray();
            else if (sup.contains("nt")) invs = sup.value("nt").toArray();
            else if (sup.contains("doclist")) invs = sup.value("doclist").toArray();

            for (const QJsonValue& iv : invs) {
                const QJsonObject inv = iv.toObject();
                PortalInv pi;
                pi.category = category;
                pi.gstin = ctin;
                pi.name = trdnm;
                pi.invNo = inv.value(isCreditNote ? "ntnum" : "inum").toString().trimmed();
                if (pi.invNo.isEmpty()) pi.invNo = inv.value("nt_num").toString().trimmed();
                if (pi.invNo.isEmpty()) pi.invNo = inv.value("docnum").toString().trimmed();
                pi.date = parseGstDate(inv.value(isCreditNote ? "ntdt" : "idt").toString());
                if (!pi.date.isValid()) pi.date = parseGstDate(inv.value("dt").toString());
                if (!pi.date.isValid()) pi.date = parseGstDate(inv.value("docdt").toString());
                pi.pos = inv.value("pos").toString().trimmed();
                pi.rcm = inv.value("rchrg").toString().compare("Y", Qt::CaseInsensitive) == 0 ||
                         inv.value("rev").toString().compare("Y", Qt::CaseInsensitive) == 0;
                pi.cfs = inv.contains("cfs") ? inv.value("cfs").toString().trimmed().toUpper() : supCfs;
                pi.itcAvl = inv.value("itcavl").toString().trimmed();
                pi.rsn = inv.value("rsn").toString().trimmed();
                pi.irn = inv.value("irn").toString().trimmed();
                pi.imsAct = inv.value("action").toString().trimmed();
                addPortalItems(pi, inv, sign);
                pi.portalKey = QString("%1|%2|%3|%4").arg(category, ctin, normInv(pi.invNo), pi.date.toString(Qt::ISODate));
                portalList.push_back(pi);
            }
        }
    };

    auto parseImpgArray = [&](const QJsonArray& arr, const QString& category) {
        for (const QJsonValue& v : arr) {
            const QJsonObject o = v.toObject();
            PortalInv pi;
            pi.category = category;
            pi.gstin = o.value("stin").toString().trimmed().toUpper();
            pi.name = o.value("portcd").toString().trimmed();
            pi.invNo = o.value("boenum").toString().trimmed();
            pi.date = parseGstDate(o.value("boedt").toString());
            if (!pi.date.isValid()) pi.date = parseGstDate(o.value("refdt").toString());
            pi.taxable = jsonPaise(o.value("txval"));
            pi.igst = jsonPaise(o.value("iamt")) + jsonPaise(o.value("igst"));
            pi.cess = jsonPaise(o.value("csamt")) + jsonPaise(o.value("cess"));
            pi.portalKey = QString("%1|%2|%3").arg(category, pi.gstin, normInv(pi.invNo));
            portalList.push_back(pi);
        }
    };

    // Support GSTR-2B (data.docdata), GSTR-2A/IMS (data or root)
    QList<QJsonObject> buckets;
    const QJsonObject dataObj = root.value("data").toObject();
    const QJsonObject docData = dataObj.value("docdata").toObject();
    if (!docData.isEmpty()) buckets << docData;
    if (!dataObj.isEmpty()) buckets << dataObj;
    if (buckets.isEmpty()) buckets << root;

    for (const QJsonObject& src : buckets) {
        if (src.contains("b2b"))     parseSupplierList(src.value("b2b").toArray(), "B2B", false);
        if (src.contains("b2ba"))    parseSupplierList(src.value("b2ba").toArray(), "B2BA", false);
        if (src.contains("cdnr"))    parseSupplierList(src.value("cdnr").toArray(), "CDNR", true);
        if (src.contains("cdn"))     parseSupplierList(src.value("cdn").toArray(), "CDNR", true);
        if (src.contains("cdnra"))   parseSupplierList(src.value("cdnra").toArray(), "CDNRA", true);
        if (src.contains("isd"))     parseSupplierList(src.value("isd").toArray(), "ISD", false);
        if (src.contains("isda"))    parseSupplierList(src.value("isda").toArray(), "ISDA", false);
        if (src.contains("b2bcn"))   parseSupplierList(src.value("b2bcn").toArray(), "B2BCN", true);
        if (src.contains("b2bcna"))  parseSupplierList(src.value("b2bcna").toArray(), "B2BCNA", true);
        if (src.contains("b2bdn"))   parseSupplierList(src.value("b2bdn").toArray(), "B2BDN", false);
        if (src.contains("b2bdna"))  parseSupplierList(src.value("b2bdna").toArray(), "B2BDNA", false);
        if (src.contains("impg"))    parseImpgArray(src.value("impg").toArray(), "IMPG");
        if (src.contains("impgsez")) parseImpgArray(src.value("impgsez").toArray(), "IMPGSEZ");
        if (!portalList.isEmpty()) break; // stop at the primary structure layer that matched
    }

    QVector<BooksInv> booksList;
    const QString sellerState = gstStateCodeFromGstin(profile.gstin);
    for (const Voucher& v : b.periodVouchers) {
        if (v.type != "Purchase" && v.type != "DebitNote") continue;
        const int sign = (v.type == "Purchase") ? 1 : -1;
        const bool pCr = (v.type == "Purchase");
        BooksInv bi;
        bi.v = v;
        bi.rcm = v.isReverseCharge;
        for (const VoucherEntry& e : v.entries) {
            const Ledger l = b.ledgerById.value(e.ledgerId);
            const bool isPartySide = (e.isDebit != pCr);
            const bool isPartyGrp = (l.groupId == "grp.creditors" || l.groupId == "grp.debtors" ||
                                     l.groupId == "grp.cash" || l.groupId == "grp.bank");
            if (isPartySide && isPartyGrp) {
                if (bi.party.id.isEmpty()) bi.party = l;
                continue;
            }
            const Paise sAmt = isPartySide ? -sign * e.amount : sign * e.amount;
            const QString tk = ledgerGstKind2(l);
            if (tk == "IGST")      bi.igst += sAmt;
            else if (tk == "CGST") bi.cgst += sAmt;
            else if (tk == "SGST") bi.sgst += sAmt;
            else if (tk == "TDS" || ledgerRoundOff2(l)) { /* excluded from taxable comparison */ }
            else bi.taxable += sAmt;
        }
        bi.invNo = v.refNo.isEmpty() ? QString("%1 #%2").arg(v.type).arg(v.number) : v.refNo;
        bi.pos = (v.placeOfSupply.size() >= 2 && v.placeOfSupply[0].isDigit()) ? v.placeOfSupply.left(2) : sellerState;
        booksList.push_back(bi);
    }

    auto buildMatchedRow = [&](BooksInv& bi, PortalInv& pi, const QString& status, const QString& reason) -> Gstr2MatchRow {
        bi.matched = true;
        pi.matched = true;
        Gstr2MatchRow row;
        row.status = status;
        row.matchReason = reason;
        row.category = pi.category;
        row.portalKey = pi.portalKey;
        row.supplierGstin = bi.party.gstin.isEmpty() ? pi.gstin : bi.party.gstin;
        row.supplierName = bi.party.name.isEmpty() ? pi.name : bi.party.name;
        row.invNo = bi.invNo;
        row.invDate = bi.v.date;
        row.portalDate = pi.date;
        row.voucherId = bi.v.id;
        row.pos = pi.pos.isEmpty() ? bi.pos : pi.pos;
        row.booksRcm = bi.rcm;
        row.portalRcm = pi.rcm;
        row.gstr1Filed = pi.cfs;
        row.itcAvailable = pi.itcAvl.isEmpty() ? QStringLiteral("Y") : pi.itcAvl;
        if (!pi.rsn.isEmpty()) row.itcAvailable += QString(" (%1)").arg(pi.rsn);
        row.portalIrn = pi.irn;
        row.booksTaxable = bi.taxable;
        row.booksTax = bi.tax();
        row.booksIgst = bi.igst; row.booksCgst = bi.cgst; row.booksSgst = bi.sgst;
        row.portalTaxable = pi.taxable;
        row.portalTax = pi.tax();
        row.portalIgst = pi.igst; row.portalCgst = pi.cgst; row.portalSgst = pi.sgst;

        // Sec 16(4) & PoS ITC eligibility rules (india-compliance itc_claim.py)
        const int fyEnd = fyStartYear(bi.v.date) + 1;
        const QDate sec164Cutoff(fyEnd, 11, 30);
        if (!bi.v.itcEligibility.isEmpty() && bi.v.itcEligibility != "Eligible") row.itcEligibility = bi.v.itcEligibility;
        else if (pi.rsn == "C" || QDate::currentDate() > sec164Cutoff) row.itcEligibility = QStringLiteral("Post Sec 16(4)");
        else if (pi.rsn == "P" || (!sellerState.isEmpty() && !pi.pos.isEmpty() && pi.pos != sellerState && bi.igst == 0 && pi.igst == 0))
            row.itcEligibility = QStringLiteral("PoS Restricted");
        else row.itcEligibility = QStringLiteral("Eligible");

        QString act = state.docActions.value(bi.v.id);
        if (act.isEmpty()) act = state.docActions.value(pi.portalKey);
        if (act.isEmpty()) act = (status == "Matched") ? QStringLiteral("Accepted") : QStringLiteral("Pending");
        row.action = act;
        if (!bi.v.itcClaimPeriod.isEmpty()) row.itcClaimPeriod = bi.v.itcClaimPeriod;
        else if (act == "Rejected" || act == "Pending") row.itcClaimPeriod = QStringLiteral("Deferred");
        else row.itcClaimPeriod = (pi.date.isValid() ? pi.date : bi.v.date).toString("MMyyyy");
        return row;
    };

    auto sameGstin = [](const QString& a, const QString& b) {
        return a.isEmpty() || b.isEmpty() || a == b;
    };
    auto amountsWithin = [](const BooksInv& bi, const PortalInv& pi, Paise tol) {
        return qAbs(bi.taxable - pi.taxable) <= tol &&
               qAbs(bi.igst - pi.igst) <= tol &&
               qAbs(bi.cgst - pi.cgst) <= tol &&
               qAbs(bi.sgst - pi.sgst) <= tol;
    };

    QVector<Gstr2MatchRow> out;

    // Pass 0: Manual links
    for (BooksInv& bi : booksList) {
        const QString targetKey = state.manualLinks.value(bi.v.id);
        if (targetKey.isEmpty()) continue;
        for (PortalInv& pi : portalList) {
            if (!pi.matched && pi.portalKey == targetKey) {
                out.push_back(buildMatchedRow(bi, pi, QStringLiteral("Manual Match"), QStringLiteral("Manual Link")));
                break;
            }
        }
    }

    // Pass 1..7: Tiered GSTIN_RULES & PAN_RULES cascade
    auto runPass = [&](int pass) {
        for (BooksInv& bi : booksList) {
            if (bi.matched) continue;
            for (PortalInv& pi : portalList) {
                if (pi.matched) continue;
                const bool gstinOk = sameGstin(bi.party.gstin, pi.gstin);
                const bool exactBill = (normInv(bi.invNo) == normInv(pi.invNo));
                const bool fuzzyBill = exactBill || fuzzyBillMatch(bi.invNo, pi.invNo, bi.v.date, pi.date);
                const bool posOk = bi.pos.isEmpty() || pi.pos.isEmpty() || bi.pos == pi.pos;
                const bool rcmOk = (bi.rcm == pi.rcm);

                if (pass == 1 && gstinOk && exactBill && posOk && rcmOk &&
                    bi.taxable == pi.taxable && bi.tax() == pi.tax()) {
                    const bool headExact = (bi.igst == pi.igst && bi.cgst == pi.cgst && bi.sgst == pi.sgst);
                    out.push_back(buildMatchedRow(bi, pi, QStringLiteral("Matched"),
                        headExact ? QStringLiteral("Exact") : QStringLiteral("Exact Total (Tax Head Diff)")));
                    break;
                }
                if (pass == 2 && gstinOk && exactBill &&
                    (amountsWithin(bi, pi, 100) || (qAbs(bi.taxable - pi.taxable) <= 100 && qAbs(bi.tax() - pi.tax()) <= 100))) {
                    const QString rsn = (bi.taxable == pi.taxable && bi.tax() == pi.tax())
                                      ? QStringLiteral("Exact") : QStringLiteral("Rounding <= 1.00");
                    const QString st = (rsn == "Exact") ? QStringLiteral("Matched") : QStringLiteral("Suggested Match");
                    out.push_back(buildMatchedRow(bi, pi, st, rsn));
                    break;
                }
                if (pass == 3 && gstinOk && !exactBill && fuzzyBill && amountsWithin(bi, pi, 100)) {
                    out.push_back(buildMatchedRow(bi, pi, QStringLiteral("Suggested Match"), QStringLiteral("Fuzzy Bill No")));
                    break;
                }
                if (pass == 4 && gstinOk && (exactBill || fuzzyBill)) {
                    out.push_back(buildMatchedRow(bi, pi, QStringLiteral("Mismatch"),
                        exactBill ? QStringLiteral("Amount / Head Mismatch") : QStringLiteral("Fuzzy Bill + Amount Mismatch")));
                    break;
                }
                if (pass == 5 && gstinOk && posOk && rcmOk && amountsWithin(bi, pi, 100) &&
                    (!bi.v.date.isValid() || !pi.date.isValid() || qAbs(bi.v.date.daysTo(pi.date)) <= 10)) {
                    out.push_back(buildMatchedRow(bi, pi, QStringLiteral("Mismatch"), QStringLiteral("Bill No Mismatch (Amounts Match)")));
                    break;
                }
                // Pass 6: PAN-level match (gstin[2..11] == PAN across sister branches)
                if (pass == 6 && bi.party.gstin.size() == 15 && pi.gstin.size() == 15 &&
                    bi.party.gstin != pi.gstin &&
                    bi.party.gstin.mid(2, 10) == pi.gstin.mid(2, 10) &&
                    (exactBill || fuzzyBill) && qAbs(bi.tax() - pi.tax()) <= 100) {
                    out.push_back(buildMatchedRow(bi, pi, QStringLiteral("Mismatch"), QStringLiteral("PAN Match (Different State GSTIN)")));
                    break;
                }
            }
        }
    };
    for (int p = 1; p <= 6; ++p) runPass(p);

    // Unmatched Only in Books
    for (const BooksInv& bi : booksList) {
        if (bi.matched) continue;
        Gstr2MatchRow row;
        row.status = QStringLiteral("Only in Books");
        row.supplierGstin = bi.party.gstin;
        row.supplierName = bi.party.name;
        row.invNo = bi.invNo;
        row.invDate = bi.v.date;
        row.voucherId = bi.v.id;
        row.pos = bi.pos;
        row.booksRcm = bi.rcm;
        row.booksTaxable = bi.taxable;
        row.booksTax = bi.tax();
        row.booksIgst = bi.igst; row.booksCgst = bi.cgst; row.booksSgst = bi.sgst;
        row.itcEligibility = bi.v.itcEligibility;
        row.action = state.docActions.value(bi.v.id, QStringLiteral("Pending"));
        row.itcClaimPeriod = bi.v.itcClaimPeriod.isEmpty() ? QStringLiteral("Deferred") : bi.v.itcClaimPeriod;
        out.push_back(row);
    }

    // Unmatched Only in 2A/2B
    for (const PortalInv& pi : portalList) {
        if (pi.matched) continue;
        Gstr2MatchRow row;
        row.status = QStringLiteral("Only in 2A/2B");
        row.category = pi.category;
        row.portalKey = pi.portalKey;
        row.supplierGstin = pi.gstin;
        row.supplierName = pi.name.isEmpty() ? pi.gstin : pi.name;
        row.invNo = pi.invNo;
        row.invDate = pi.date;
        row.portalDate = pi.date;
        row.pos = pi.pos;
        row.portalRcm = pi.rcm;
        row.gstr1Filed = pi.cfs;
        row.itcAvailable = pi.itcAvl.isEmpty() ? QStringLiteral("Y") : pi.itcAvl;
        row.portalIrn = pi.irn;
        row.portalTaxable = pi.taxable;
        row.portalTax = pi.tax();
        row.portalIgst = pi.igst; row.portalCgst = pi.cgst; row.portalSgst = pi.sgst;
        row.itcEligibility = (pi.rsn == "C") ? QStringLiteral("Post Sec 16(4)")
                           : (pi.rsn == "P") ? QStringLiteral("PoS Restricted") : QStringLiteral("Eligible");
        row.action = state.docActions.value(pi.portalKey, QStringLiteral("Pending"));
        row.itcClaimPeriod = QStringLiteral("Deferred");
        out.push_back(row);
    }
    return out;
}

QByteArray exportImsActionJson(const QVector<Gstr2MatchRow>& rows, const QString& companyGstin) {
    QJsonArray b2b, cdnr;
    for (const Gstr2MatchRow& r : rows) {
        if (r.portalKey.isEmpty()) continue;
        QString actFlag = QStringLiteral("N"); // No Action
        if (r.action == "Accepted") actFlag = QStringLiteral("A");
        else if (r.action == "Rejected") actFlag = QStringLiteral("R");
        else if (r.action == "Pending") actFlag = QStringLiteral("P");

        QJsonObject entry{
            {"stin", r.supplierGstin},
            {"inum", r.invNo},
            {"idt", r.portalDate.isValid() ? r.portalDate.toString("dd-MM-yyyy") : r.invDate.toString("dd-MM-yyyy")},
            {"action", actFlag},
            {"pos", r.pos},
            {"iamt", double(r.portalIgst) / 100.0},
            {"camt", double(r.portalCgst) / 100.0},
            {"samt", double(r.portalSgst) / 100.0}
        };
        if (r.category.startsWith("CDN") || r.category == "B2BCN" || r.category == "B2BCNA") cdnr.append(entry);
        else b2b.append(entry);
    }
    return QJsonDocument(QJsonObject{
        {"gstin", companyGstin.trimmed().toUpper()},
        {"invdata", QJsonObject{{"b2b", b2b}, {"cdnr", cdnr}}}
    }).toJson(QJsonDocument::Indented);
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
