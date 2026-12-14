#include "core/TallyImport.h"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QUuid>
#include <QXmlStreamReader>
#include "core/FinancialYear.h"
#include "core/Money.h"
#include "core/Tax.h"
#include "core/VoucherRules.h"
#include "storage/CompanySession.h"

namespace core {

namespace {

QByteArray sanitizeTallyXml(const QByteArray& raw) {
    QByteArray out = raw;
    out.replace("&#4;", "");
    out.replace("&#04;", "");
    const bool isUtf16 = (out.size() >= 2 &&
                          ((uchar(out[0]) == 0xFF && uchar(out[1]) == 0xFE) ||
                           (uchar(out[0]) == 0xFE && uchar(out[1]) == 0xFF)));
    if (!isUtf16) out.replace('\x04', "");
    return out;
}

QString cleanTallyText(QString s) {
    s.remove(QChar(0x04));
    return s.trimmed();
}

// Tally XML sign convention: negative = Debit, positive = Credit.
bool parseTallySignedPaise(const QString& text, Paise* absPaise, bool* isDebit) {
    QString t = text.trimmed();
    if (t.isEmpty()) return false;
    t.remove(',').remove(' ');
    bool neg = false;
    if (t.startsWith('-')) { neg = true; t.remove(0, 1); }
    else if (t.startsWith('+')) { t.remove(0, 1); }
    bool explicitSide = false, drFlag = neg;
    if (t.endsWith("Dr", Qt::CaseInsensitive)) { explicitSide = true; drFlag = true; t.chop(2); }
    else if (t.endsWith("Cr", Qt::CaseInsensitive)) { explicitSide = true; drFlag = false; t.chop(2); }
    Paise p = 0;
    if (!parseRupees(t.trimmed(), &p)) return false;
    *absPaise = p;
    *isDebit = explicitSide ? drFlag : neg;
    return true;
}

bool parseTallyQty(const QString& text, MilliQty* qtyMilli, QString* unitSym) {
    QString t = cleanTallyText(text);
    if (t.isEmpty()) return false;
    if (t.startsWith('-')) t.remove(0, 1);
    t = t.trimmed();
    static const QRegularExpression re("^([0-9][0-9,]*\\.?[0-9]*)\\s*(.*)$");
    const auto m = re.match(t);
    if (!m.hasMatch()) return false;
    if (!parseQty(m.captured(1), qtyMilli)) return false;
    if (unitSym) *unitSym = m.captured(2).trimmed();
    return true;
}

bool parseTallyRate(const QString& text, Paise* rate) {
    QString t = cleanTallyText(text);
    if (t.isEmpty()) return false;
    const int slash = t.indexOf('/');
    if (slash >= 0) t = t.left(slash);
    t.remove('-');
    return parseRupees(t.trimmed(), rate);
}

QDate parseTallyDate(const QString& text) {
    const QString t = cleanTallyText(text);
    if (t.size() == 8 && t.toInt() > 0) return QDate::fromString(t, "yyyyMMdd");
    QDate d = QDate::fromString(t, "d-MMM-yyyy");
    if (d.isValid()) return d;
    d = QDate::fromString(t, "d-MMM-yy");
    if (d.isValid()) return d.addYears(d.year() < 1950 ? 100 : 0);
    return QDate::fromString(t, Qt::ISODate);
}

QString mapTallyVoucherType(const QString& t) {
    const QString u = t.trimmed().toLower();
    if (u == "contra") return QStringLiteral("Contra");
    if (u == "payment") return QStringLiteral("Payment");
    if (u == "receipt") return QStringLiteral("Receipt");
    if (u == "journal") return QStringLiteral("Journal");
    if (u == "sales" || u == "tax invoice") return QStringLiteral("Sales");
    if (u == "purchase") return QStringLiteral("Purchase");
    if (u == "credit note" || u == "creditnote") return QStringLiteral("CreditNote");
    if (u == "debit note" || u == "debitnote") return QStringLiteral("DebitNote");
    return {};
}

QString mapTallyGroupId(const QString& parentName, const QHash<QString, QString>& groupIdByName) {
    const QString clean = cleanTallyText(parentName);
    if (clean.isEmpty() || clean.compare("Primary", Qt::CaseInsensitive) == 0) {
        return QStringLiteral("grp.suspense");
    }
    const QString direct = groupIdByName.value(clean.toLower());
    if (!direct.isEmpty()) return direct;

    const QString lc = clean.toLower();
    if (lc.contains("debtor")) return QStringLiteral("grp.debtors");
    if (lc.contains("creditor")) return QStringLiteral("grp.creditors");
    if (lc.contains("bank od") || lc.contains("occ")) return QStringLiteral("grp.bankod");
    if (lc.contains("bank")) return QStringLiteral("grp.bank");
    if (lc.contains("cash")) return QStringLiteral("grp.cash");
    if (lc.contains("sales")) return QStringLiteral("grp.sales");
    if (lc.contains("purchase")) return QStringLiteral("grp.purchase");
    if (lc.contains("duties") || lc.contains("tax")) return QStringLiteral("grp.taxes");
    if (lc.contains("capital")) return QStringLiteral("grp.capital");
    if (lc.contains("fixed asset")) return QStringLiteral("grp.fixedassets");
    if (lc.contains("direct exp")) return QStringLiteral("grp.directexp");
    if (lc.contains("direct inc")) return QStringLiteral("grp.directinc");
    if (lc.contains("indirect inc")) return QStringLiteral("grp.indirectinc");
    if (lc.contains("indirect exp")) return QStringLiteral("grp.indirectexp");
    if (lc.contains("stock")) return QStringLiteral("grp.stock");
    if (lc.contains("current asset")) return QStringLiteral("grp.curassets");
    if (lc.contains("current liab")) return QStringLiteral("grp.curliab");
    if (lc.contains("loan")) return QStringLiteral("grp.loans");
    return QStringLiteral("grp.suspense");
}

struct ParsedLedger {
    QString name, parent, gstin, pan, taxDutyHead;
    Paise openingAbs = 0;
    bool openingIsDebit = true;
    int gstRateBp = 0;
};

struct ParsedUnit { QString symbol, formalName; int decimals = 2; };
struct ParsedStockGroup { QString name, parent; };
struct ParsedStockItem {
    QString name, parent, unitSymbol, hsn;
    int gstRateBp = 0;
    MilliQty openingQtyMilli = 0;
    Paise openingRate = 0;
};
struct ParsedVoucherEntry {
    QString ledgerName;
    Paise amount = 0;
    bool isDebit = true;
    QVector<QPair<QString, QPair<QString, Paise>>> bills;
};
struct ParsedVoucherItem {
    QString itemName;
    MilliQty qtyMilli = 0;
    Paise rate = 0;
    Paise amount = 0;
    bool isInward = false;
};
struct ParsedVoucher {
    QString type, narration, refNo;
    QDate date;
    qint64 number = 0;
    QVector<ParsedVoucherEntry> entries;
    QVector<ParsedVoucherItem> items;
};

QString readTextAndSkip(QXmlStreamReader& xml) {
    return cleanTallyText(xml.readElementText(QXmlStreamReader::SkipChildElements));
}

} // namespace

TallyImportResult importTallyXml(storage::CompanySession& session, const QByteArray& rawXml) {
    TallyImportResult res;
    QXmlStreamReader xml(sanitizeTallyXml(rawXml));

    QHash<QString, QString> tallyCustomGroupParent;
    QVector<ParsedLedger> ledgers;
    QVector<ParsedUnit> units;
    QVector<ParsedStockGroup> stockGroups;
    QVector<ParsedStockItem> stockItems;
    QVector<ParsedVoucher> vouchers;

    auto readGroup = [&](const QString& attrName) {
        QString name = attrName, parent;
        while (xml.readNextStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "NAME" && name.isEmpty()) name = readTextAndSkip(xml);
            else if (tag == "PARENT") parent = readTextAndSkip(xml);
            else xml.skipCurrentElement();
        }
        if (!name.isEmpty()) tallyCustomGroupParent.insert(name.toLower(), parent);
    };

    auto readLedger = [&](const QString& attrName) {
        ParsedLedger l;
        l.name = attrName;
        while (xml.readNextStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "NAME" && l.name.isEmpty()) l.name = readTextAndSkip(xml);
            else if (tag == "PARENT") l.parent = readTextAndSkip(xml);
            else if (tag == "OPENINGBALANCE") parseTallySignedPaise(readTextAndSkip(xml), &l.openingAbs, &l.openingIsDebit);
            else if (tag == "PARTYGSTIN" || tag == "GSTIN") l.gstin = readTextAndSkip(xml).toUpper();
            else if (tag == "INCOMETAXNUMBER") l.pan = readTextAndSkip(xml).toUpper();
            else if (tag == "GSTDUTYHEAD") l.taxDutyHead = readTextAndSkip(xml);
            else if (tag == "RATEOFTAXCALCULATION") {
                int bp = 0;
                if (parseRatePercent(readTextAndSkip(xml), &bp)) l.gstRateBp = bp;
            } else if (tag == "GSTDETAILS.LIST") {
                int igstBp = 0, halfBp = 0;
                while (xml.readNextStartElement()) {
                    const QString gt = xml.name().toString().toUpper();
                    if (gt == "STATEWISEDETAILS.LIST") {
                        while (xml.readNextStartElement()) {
                            if (xml.name().toString().toUpper() == "RATEDETAILS.LIST") {
                                QString duty; int rateBp = 0;
                                while (xml.readNextStartElement()) {
                                    const QString rt = xml.name().toString().toUpper();
                                    if (rt == "GSTRATEDUTYHEAD") duty = readTextAndSkip(xml);
                                    else if (rt == "GSTRATE") parseRatePercent(readTextAndSkip(xml), &rateBp);
                                    else xml.skipCurrentElement();
                                }
                                if (rateBp > 0) {
                                    if (duty.contains("Integrated", Qt::CaseInsensitive) || duty.contains("IGST", Qt::CaseInsensitive))
                                        igstBp = rateBp;
                                    else if (duty.contains("Central", Qt::CaseInsensitive) || duty.contains("State", Qt::CaseInsensitive))
                                        halfBp = rateBp;
                                }
                            } else xml.skipCurrentElement();
                        }
                    } else xml.skipCurrentElement();
                }
                if (l.gstRateBp == 0) {
                    if (igstBp > 0) l.gstRateBp = igstBp;
                    else if (halfBp > 0) l.gstRateBp = halfBp * 2;
                }
            } else xml.skipCurrentElement();
        }
        if (!l.name.isEmpty()) ledgers.push_back(l);
    };

    auto readUnit = [&](const QString& attrName) {
        ParsedUnit u;
        u.symbol = attrName;
        while (xml.readNextStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "NAME" && u.symbol.isEmpty()) u.symbol = readTextAndSkip(xml);
            else if (tag == "ORIGINALNAME" || tag == "FORMALNAME") u.formalName = readTextAndSkip(xml);
            else if (tag == "DECIMALPLACES") u.decimals = qBound(0, readTextAndSkip(xml).toInt(), 3);
            else xml.skipCurrentElement();
        }
        if (!u.symbol.isEmpty()) units.push_back(u);
    };

    auto readStockGroup = [&](const QString& attrName) {
        ParsedStockGroup sg{attrName, {}};
        while (xml.readNextStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "NAME" && sg.name.isEmpty()) sg.name = readTextAndSkip(xml);
            else if (tag == "PARENT") sg.parent = readTextAndSkip(xml);
            else xml.skipCurrentElement();
        }
        if (!sg.name.isEmpty()) stockGroups.push_back(sg);
    };

    auto readStockItem = [&](const QString& attrName) {
        ParsedStockItem it;
        it.name = attrName;
        while (xml.readNextStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "NAME" && it.name.isEmpty()) it.name = readTextAndSkip(xml);
            else if (tag == "PARENT") it.parent = readTextAndSkip(xml);
            else if (tag == "BASEUNITS") it.unitSymbol = readTextAndSkip(xml);
            else if (tag == "HSNCODE") it.hsn = readTextAndSkip(xml);
            else if (tag == "OPENINGBALANCE") parseTallyQty(readTextAndSkip(xml), &it.openingQtyMilli, nullptr);
            else if (tag == "OPENINGRATE") parseTallyRate(readTextAndSkip(xml), &it.openingRate);
            else if (tag == "GSTDETAILS.LIST") {
                int igstBp = 0, halfBp = 0;
                while (xml.readNextStartElement()) {
                    const QString gt = xml.name().toString().toUpper();
                    if (gt == "HSNCODE" && it.hsn.isEmpty()) it.hsn = readTextAndSkip(xml);
                    else if (gt == "STATEWISEDETAILS.LIST") {
                        while (xml.readNextStartElement()) {
                            if (xml.name().toString().toUpper() == "RATEDETAILS.LIST") {
                                QString duty; int rateBp = 0;
                                while (xml.readNextStartElement()) {
                                    const QString rt = xml.name().toString().toUpper();
                                    if (rt == "GSTRATEDUTYHEAD") duty = readTextAndSkip(xml);
                                    else if (rt == "GSTRATE") parseRatePercent(readTextAndSkip(xml), &rateBp);
                                    else xml.skipCurrentElement();
                                }
                                if (rateBp > 0) {
                                    if (duty.contains("Integrated", Qt::CaseInsensitive) || duty.contains("IGST", Qt::CaseInsensitive))
                                        igstBp = rateBp;
                                    else if (duty.contains("Central", Qt::CaseInsensitive) || duty.contains("State", Qt::CaseInsensitive) ||
                                             duty.contains("CGST", Qt::CaseInsensitive) || duty.contains("SGST", Qt::CaseInsensitive))
                                        halfBp = rateBp;
                                }
                            } else xml.skipCurrentElement();
                        }
                    } else xml.skipCurrentElement();
                }
                if (igstBp > 0) it.gstRateBp = igstBp;
                else if (halfBp > 0) it.gstRateBp = halfBp * 2;
            } else xml.skipCurrentElement();
        }
        if (!it.name.isEmpty()) stockItems.push_back(it);
    };

    auto readVoucher = [&](const QString& attrType) {
        ParsedVoucher pv;
        pv.type = mapTallyVoucherType(attrType);
        while (xml.readNextStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "DATE") pv.date = parseTallyDate(readTextAndSkip(xml));
            else if (tag == "VOUCHERTYPENAME" && pv.type.isEmpty()) pv.type = mapTallyVoucherType(readTextAndSkip(xml));
            else if (tag == "VOUCHERNUMBER") pv.number = readTextAndSkip(xml).toLongLong();
            else if (tag == "NARRATION") pv.narration = readTextAndSkip(xml);
            else if (tag == "REFERENCE") pv.refNo = readTextAndSkip(xml);
            else if (tag == "ALLLEDGERENTRIES.LIST" || tag == "LEDGERENTRIES.LIST") {
                ParsedVoucherEntry pe;
                bool hasDeemed = false, deemedPos = false, hasAmount = false, negAmt = false;
                while (xml.readNextStartElement()) {
                    const QString lt = xml.name().toString().toUpper();
                    if (lt == "LEDGERNAME") pe.ledgerName = readTextAndSkip(xml);
                    else if (lt == "ISDEEMEDPOSITIVE") {
                        hasDeemed = true;
                        deemedPos = readTextAndSkip(xml).compare("Yes", Qt::CaseInsensitive) == 0;
                    } else if (lt == "AMOUNT") {
                        hasAmount = parseTallySignedPaise(readTextAndSkip(xml), &pe.amount, &negAmt);
                    } else if (lt == "BILLALLOCATIONS.LIST") {
                        QString bType = QStringLiteral("New Ref"), bName;
                        Paise bAmt = 0; bool bDr = false;
                        while (xml.readNextStartElement()) {
                            const QString bt = xml.name().toString().toUpper();
                            if (bt == "BILLTYPE") bType = readTextAndSkip(xml);
                            else if (bt == "NAME") bName = readTextAndSkip(xml);
                            else if (bt == "AMOUNT") parseTallySignedPaise(readTextAndSkip(xml), &bAmt, &bDr);
                            else xml.skipCurrentElement();
                        }
                        if (!bName.isEmpty() && bAmt > 0) pe.bills.push_back({bType, {bName, bAmt}});
                    } else xml.skipCurrentElement();
                }
                pe.isDebit = hasDeemed ? deemedPos : negAmt;
                if (!pe.ledgerName.isEmpty() && hasAmount && pe.amount > 0) pv.entries.push_back(pe);
            } else if (tag == "ALLINVENTORYENTRIES.LIST" || tag == "INVENTORYENTRIES.LIST") {
                ParsedVoucherItem pi;
                bool deemedPos = false, negAmt = false;
                while (xml.readNextStartElement()) {
                    const QString it = xml.name().toString().toUpper();
                    if (it == "STOCKITEMNAME") pi.itemName = readTextAndSkip(xml);
                    else if (it == "ISDEEMEDPOSITIVE") deemedPos = readTextAndSkip(xml).compare("Yes", Qt::CaseInsensitive) == 0;
                    else if (it == "BILLEDQTY" || (it == "ACTUALQTY" && pi.qtyMilli == 0)) {
                        parseTallyQty(readTextAndSkip(xml), &pi.qtyMilli, nullptr);
                    } else if (it == "RATE") parseTallyRate(readTextAndSkip(xml), &pi.rate);
                    else if (it == "AMOUNT") parseTallySignedPaise(readTextAndSkip(xml), &pi.amount, &negAmt);
                    else xml.skipCurrentElement();
                }
                pi.isInward = deemedPos || negAmt;
                if (!pi.itemName.isEmpty() && pi.qtyMilli > 0 && pi.amount > 0) pv.items.push_back(pi);
            } else xml.skipCurrentElement();
        }
        if (!pv.type.isEmpty() && pv.date.isValid() && !pv.entries.isEmpty()) vouchers.push_back(pv);
    };

    QString pendingDspName;
    while (xml.readNextStartElement()) {
        const QString rootTag = xml.name().toString().toUpper();
        if (rootTag == "ENVELOPE" || rootTag == "BODY" || rootTag == "IMPORTDATA" ||
            rootTag == "REQUESTDATA" || rootTag == "DATA" || rootTag == "COLLECTION") {
            continue;
        }
        if (rootTag == "TALLYMESSAGE") {
            while (xml.readNextStartElement()) {
                const QString mtag = xml.name().toString().toUpper();
                const QString attrName = cleanTallyText(xml.attributes().value("NAME").toString());
                if (mtag == "GROUP")           readGroup(attrName);
                else if (mtag == "LEDGER")     readLedger(attrName);
                else if (mtag == "UNIT")       readUnit(attrName);
                else if (mtag == "STOCKGROUP") readStockGroup(attrName);
                else if (mtag == "STOCKITEM")  readStockItem(attrName);
                else if (mtag == "VOUCHER")    readVoucher(cleanTallyText(xml.attributes().value("VCHTYPE").toString()));
                else xml.skipCurrentElement();
            }
        } else if (rootTag == "GROUP")      readGroup(cleanTallyText(xml.attributes().value("NAME").toString()));
        else if (rootTag == "LEDGER")       readLedger(cleanTallyText(xml.attributes().value("NAME").toString()));
        else if (rootTag == "UNIT")         readUnit(cleanTallyText(xml.attributes().value("NAME").toString()));
        else if (rootTag == "STOCKGROUP")   readStockGroup(cleanTallyText(xml.attributes().value("NAME").toString()));
        else if (rootTag == "STOCKITEM")    readStockItem(cleanTallyText(xml.attributes().value("NAME").toString()));
        else if (rootTag == "VOUCHER")      readVoucher(cleanTallyText(xml.attributes().value("VCHTYPE").toString()));
        else if (rootTag == "DSPACCNAME") {
            while (xml.readNextStartElement()) {
                if (xml.name().toString().toUpper() == "DSPDISPNAME") pendingDspName = readTextAndSkip(xml);
                else xml.skipCurrentElement();
            }
        } else if (rootTag == "DSPSTKINFO" && !pendingDspName.isEmpty()) {
            ParsedStockItem it;
            it.name = pendingDspName;
            pendingDspName.clear();
            while (xml.readNextStartElement()) {
                if (xml.name().toString().toUpper() == "DSPSTKCL") {
                    while (xml.readNextStartElement()) {
                        const QString ct = xml.name().toString().toUpper();
                        if (ct == "DSPCLQTY") parseTallyQty(readTextAndSkip(xml), &it.openingQtyMilli, &it.unitSymbol);
                        else if (ct == "DSPCLRATE") parseTallyRate(readTextAndSkip(xml), &it.openingRate);
                        else xml.skipCurrentElement();
                    }
                } else xml.skipCurrentElement();
            }
            if (!it.name.isEmpty()) stockItems.push_back(it);
        } else {
            xml.skipCurrentElement();
        }
    }

    if (xml.hasError()) res.warnings << QObject::tr("XML parse warning: %1").arg(xml.errorString());

    QHash<QString, QString> groupIdByName;
    for (const Group& g : session.groups().list()) groupIdByName.insert(g.name.toLower(), g.id);

    auto resolveGroupId = [&](QString name) -> QString {
        for (int guard = 0; guard < 16 && !name.isEmpty(); ++guard) {
            const QString direct = groupIdByName.value(name.toLower());
            if (!direct.isEmpty()) return direct;
            const auto it = tallyCustomGroupParent.constFind(name.toLower());
            if (it == tallyCustomGroupParent.constEnd()) break;
            name = it.value();
        }
        return mapTallyGroupId(name, groupIdByName);
    };

    QHash<QString, Unit> unitBySym;
    for (const Unit& u : session.units().list()) unitBySym.insert(u.symbol.toLower(), u);

    auto ensureUnit = [&](const QString& sym, const QString& formal, int dec) -> QString {
        const QString clean = sym.trimmed().isEmpty() ? QStringLiteral("Nos") : sym.trimmed();
        if (unitBySym.contains(clean.toLower())) return unitBySym.value(clean.toLower()).id;
        Unit u{QString(), clean, formal, qBound(0, dec, 3)};
        QString err;
        if (session.units().save(u, &err)) {
            ++res.unitsImported;
            for (const Unit& nu : session.units().list()) unitBySym.insert(nu.symbol.toLower(), nu);
            return unitBySym.value(clean.toLower()).id;
        }
        return QStringLiteral("unit.nos");
    };

    for (const ParsedUnit& pu : units) ensureUnit(pu.symbol, pu.formalName, pu.decimals);

    QHash<QString, QString> stkGrpByName;
    for (const StockGroup& sg : session.stockGroups().list()) stkGrpByName.insert(sg.name.toLower(), sg.id);
    for (const ParsedStockGroup& psg : stockGroups) {
        if (stkGrpByName.contains(psg.name.toLower())) continue;
        const QString parentId = stkGrpByName.value(psg.parent.toLower(), QStringLiteral("stkgrp.primary"));
        QString err;
        if (session.stockGroups().save({QString(), psg.name, parentId}, &err)) {
            ++res.stockGroupsImported;
            for (const StockGroup& sg : session.stockGroups().list()) stkGrpByName.insert(sg.name.toLower(), sg.id);
        }
    }

    QHash<QString, StockItem> itemByName;
    for (const StockItem& it : session.stockItems().list()) itemByName.insert(it.name.toLower(), it);

    for (const ParsedStockItem& pit : stockItems) {
        if (itemByName.contains(pit.name.toLower())) {
            StockItem existing = itemByName.value(pit.name.toLower());
            bool changed = false;
            if (existing.gstRateBp == 0 && pit.gstRateBp > 0) { existing.gstRateBp = pit.gstRateBp; changed = true; }
            if (existing.hsn.isEmpty() && !pit.hsn.isEmpty()) { existing.hsn = pit.hsn; changed = true; }
            if (changed) { QString uerr; session.stockItems().save(existing, &uerr); }
            continue;
        }
        const QString unitId = ensureUnit(pit.unitSymbol, pit.unitSymbol, 2);
        const QString grpId = stkGrpByName.value(pit.parent.toLower(), QStringLiteral("stkgrp.primary"));
        StockItem it{QString(), pit.name, grpId, unitId, pit.hsn, pit.gstRateBp, pit.openingQtyMilli, pit.openingRate};
        QString err;
        if (session.stockItems().save(it, &err)) ++res.stockItemsImported;
        else res.warnings << QObject::tr("Stock item \"%1\" skipped: %2").arg(pit.name, err);
    }
    itemByName.clear();
    for (const StockItem& it : session.stockItems().list()) itemByName.insert(it.name.toLower(), it);

    QHash<QString, Ledger> ledgerByName;
    for (const Ledger& l : session.ledgers().list()) ledgerByName.insert(l.name.toLower(), l);

    for (const ParsedLedger& pl : ledgers) {
        if (ledgerByName.contains(pl.name.toLower())) {
            Ledger existing = ledgerByName.value(pl.name.toLower());
            bool changed = false;
            if (existing.gstRateBp == 0 && pl.gstRateBp > 0) { existing.gstRateBp = pl.gstRateBp; changed = true; }
            if (existing.groupId == "grp.taxes" && existing.taxKind.isEmpty()) {
                const QString dh = pl.taxDutyHead.toLower();
                QString cn = pl.name; cn.remove(' ');
                if (dh.contains("central") || cn.contains("CGST", Qt::CaseInsensitive)) existing.taxKind = "CGST";
                else if (dh.contains("state") || cn.contains("SGST", Qt::CaseInsensitive)) existing.taxKind = "SGST";
                else if (dh.contains("integrated") || cn.contains("IGST", Qt::CaseInsensitive)) existing.taxKind = "IGST";
                if (!existing.taxKind.isEmpty()) {
                    if (existing.taxDir.isEmpty()) existing.taxDir = pl.name.contains("Input", Qt::CaseInsensitive) ? "Input" : "Output";
                    changed = true;
                }
            }
            if (changed) { QString uerr; session.ledgers().save(existing, &uerr); }
            continue;
        }
        Ledger l;
        l.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        l.name = pl.name;
        l.groupId = resolveGroupId(pl.parent);
        l.openingBalance = pl.openingAbs;
        l.openingIsDebit = pl.openingIsDebit;
        if (isValidGstin(pl.gstin)) l.gstin = pl.gstin;
        if (isValidPan(pl.pan))     l.pan = pl.pan;
        l.gstRateBp = pl.gstRateBp;
        if (l.groupId == "grp.taxes") {
            const QString dh = pl.taxDutyHead.toLower();
            QString compactName = pl.name;
            compactName.remove(' ');
            if (dh.contains("central") || compactName.contains("CGST", Qt::CaseInsensitive)) l.taxKind = "CGST";
            else if (dh.contains("state") || compactName.contains("SGST", Qt::CaseInsensitive)) l.taxKind = "SGST";
            else if (dh.contains("integrated") || compactName.contains("IGST", Qt::CaseInsensitive)) l.taxKind = "IGST";
            else if (dh.contains("tds") || compactName.contains("TDS", Qt::CaseInsensitive)) l.taxKind = "TDS";
            if (pl.name.contains("Input", Qt::CaseInsensitive)) l.taxDir = "Input";
            else if (!l.taxKind.isEmpty() && l.taxKind != "TDS") l.taxDir = "Output";
        }
        QString err;
        if (session.ledgers().save(l, &err)) {
            ++res.ledgersImported;
            ledgerByName.insert(l.name.toLower(), l);
        } else {
            res.warnings << QObject::tr("Ledger \"%1\" skipped: %2").arg(pl.name, err);
        }
    }

    for (const ParsedVoucher& pv : vouchers) {
        Voucher v;
        v.type = pv.type;
        v.date = pv.date;
        v.number = pv.number > 0 ? pv.number : 0;
        v.narration = pv.narration;
        v.refNo = pv.refNo;

        for (const ParsedVoucherEntry& pe : pv.entries) {
            if (!ledgerByName.contains(pe.ledgerName.toLower())) {
                Ledger autoL;
                autoL.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                autoL.name = pe.ledgerName;
                autoL.groupId = ledgerAllowed(v.type, pe.isDebit, "grp.suspense")
                    ? QStringLiteral("grp.suspense")
                    : (pe.isDebit ? QStringLiteral("grp.debtors") : QStringLiteral("grp.creditors"));
                QString lerr;
                if (session.ledgers().save(autoL, &lerr)) ledgerByName.insert(autoL.name.toLower(), autoL);
            }
            const Ledger led = ledgerByName.value(pe.ledgerName.toLower());
            if (led.id.isEmpty()) continue;
            if (led.taxKind == "IGST") v.supplyType = QStringLiteral("Inter");
            v.entries.push_back({led.id, pe.amount, pe.isDebit});
            for (const auto& ba : pe.bills) {
                v.bills.push_back({led.id, ba.first, ba.second.first, ba.second.second, pe.isDebit});
            }
        }
        if (v.supplyType.isEmpty() && (v.type == "Sales" || v.type == "Purchase" || v.type == "CreditNote" || v.type == "DebitNote")) {
            v.supplyType = QStringLiteral("Intra");
        }
        for (const ParsedVoucherItem& pi : pv.items) {
            if (!itemByName.contains(pi.itemName.toLower())) {
                StockItem autoIt{QString(), pi.itemName, QStringLiteral("stkgrp.primary"), QStringLiteral("unit.nos"), {}, 0, 0, 0};
                QString ierr;
                if (session.stockItems().save(autoIt, &ierr)) {
                    for (const StockItem& si : session.stockItems().list()) itemByName.insert(si.name.toLower(), si);
                }
            }
            const StockItem sit = itemByName.value(pi.itemName.toLower());
            if (!sit.id.isEmpty()) v.items.push_back({sit.id, pi.qtyMilli, pi.rate, pi.amount, pi.isInward});
        }

        QString verr;
        if (session.vouchers().save(v, &verr)) {
            ++res.vouchersImported;
        } else {
            ++res.vouchersSkipped;
            res.warnings << QObject::tr("%1 (%2) skipped: %3").arg(pv.type, pv.date.toString("dd-MMM-yy"), verr);
        }
    }

    return res;
}

QStringList parseTallyCompanyListXml(const QByteArray& rawXml) {
    QStringList out;
    QXmlStreamReader xml(sanitizeTallyXml(rawXml));
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString().toUpper();
            if (tag == "COMPANY") {
                const QString attr = cleanTallyText(xml.attributes().value("NAME").toString());
                if (!attr.isEmpty() && !out.contains(attr)) out << attr;
            } else if (tag == "NAME" && xml.attributes().isEmpty()) {
                const QString t = cleanTallyText(xml.readElementText(QXmlStreamReader::SkipChildElements));
                if (!t.isEmpty() && !out.contains(t)) out << t;
            }
        }
    }
    return out;
}

QString readTallyCompanyName(const QString& companyDirPath) {
    QByteArray raw;
    for (const char* fname : {"CmpSave.1800", "Company.1800"}) {
        QFile f(QDir(companyDirPath).filePath(QString::fromLatin1(fname)));
        if (f.open(QIODevice::ReadOnly)) {
            raw = f.read(8192);
            if (!raw.isEmpty()) break;
        }
    }
    if (raw.size() < 8) return {};

    static const QRegularExpression uuidRe("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$");
    auto extractRuns = [&](int offset) {
        QStringList runs;
        QString cur;
        for (int i = offset; i + 1 < raw.size(); i += 2) {
            const ushort ch = ushort(uchar(raw[i])) | (ushort(uchar(raw[i + 1])) << 8);
            if (ch >= 0x20 && ch <= 0x7E) {
                cur.append(QChar(ch));
            } else {
                if (cur.size() >= 2) {
                    if (cur.size() >= 3 && cur[0].unicode() == cur.size() * 2) cur.remove(0, 1);
                    if (!uuidRe.match(cur).hasMatch() && !cur.startsWith("TallyPrime")) runs << cur;
                }
                cur.clear();
            }
        }
        return runs;
    };

    for (int off : {0, 1}) {
        const QStringList runs = extractRuns(off);
        for (int i = 0; i + 1 < runs.size(); ++i) {
            if (runs[i] == runs[i + 1] && runs[i].size() >= 2) return runs[i];
        }
    }
    return {};
}

QByteArray tallyLoadedCompaniesRequestXml() {
    return QByteArrayLiteral(
        "<ENVELOPE>"
        "<HEADER><VERSION>1</VERSION><TALLYREQUEST>Export</TALLYREQUEST><TYPE>COLLECTION</TYPE><ID>GetLoadedCompanies</ID></HEADER>"
        "<BODY><DESC>"
        "<STATICVARIABLES><SVEXPORTFORMAT>$$SysName:XML</SVEXPORTFORMAT></STATICVARIABLES>"
        "<TDL><TDLMESSAGE>"
        "<COLLECTION NAME=\"GetLoadedCompanies\"><TYPE>Company</TYPE><NATIVEMETHOD>Name</NATIVEMETHOD></COLLECTION>"
        "</TDLMESSAGE></TDL>"
        "</DESC></BODY>"
        "</ENVELOPE>");
}

QByteArray tallyMastersRequestXml(const QString& companyName, const QString& accountType) {
    return QString(
        "<ENVELOPE>"
        "<HEADER><VERSION>1</VERSION><TALLYREQUEST>Export</TALLYREQUEST><TYPE>Data</TYPE><ID>List of Accounts</ID></HEADER>"
        "<BODY><DESC><STATICVARIABLES>"
        "<SVCURRENTCOMPANY>%1</SVCURRENTCOMPANY>"
        "<SVEXPORTFORMAT>$$SysName:XML</SVEXPORTFORMAT>"
        "<ACCOUNTTYPE>%2</ACCOUNTTYPE>"
        "</STATICVARIABLES></DESC></BODY>"
        "</ENVELOPE>")
        .arg(companyName.toHtmlEscaped(), accountType.toHtmlEscaped())
        .toUtf8();
}

QByteArray tallyDayBookRequestXml(const QString& companyName, const QDate& from, const QDate& to) {
    return QString(
        "<ENVELOPE>"
        "<HEADER><VERSION>1</VERSION><TALLYREQUEST>Export</TALLYREQUEST><TYPE>Data</TYPE><ID>Day Book</ID></HEADER>"
        "<BODY><DESC><STATICVARIABLES>"
        "<SVCURRENTCOMPANY>%1</SVCURRENTCOMPANY>"
        "<SVEXPORTFORMAT>$$SysName:XML</SVEXPORTFORMAT>"
        "<SVFROMDATE>%2</SVFROMDATE>"
        "<SVTODATE>%3</SVTODATE>"
        "</STATICVARIABLES></DESC></BODY>"
        "</ENVELOPE>")
        .arg(companyName.toHtmlEscaped(), from.toString("yyyyMMdd"), to.toString("yyyyMMdd"))
        .toUtf8();
}

} // namespace core
