#pragma once
#include <QByteArray>
#include <QDate>
#include <QString>
#include <QVector>
#include "core/Books.h"

namespace core {

// ---- GSTR-2A / GSTR-2B / IMS Purchase Reconciliation (ported from india-compliance) ----
struct RecoState {
    QHash<QString, QString> manualLinks; // voucherId -> portalKey
    QHash<QString, QString> docActions;  // docKey (voucherId or portalKey) -> "Accepted" / "Pending" / "Ignored" / "Rejected"
};
RecoState parseRecoState(const QString& jsonText);
QString   serializeRecoState(const RecoState& state);

struct Gstr2MatchRow {
    QString status;          // "Matched", "Suggested Match", "Mismatch", "Manual Match", "Only in Books", "Only in 2A/2B"
    QString matchReason;     // "Exact", "Fuzzy Bill No", "Rounding <= 1.00", "PAN Match", "Manual Link", etc.
    QString category;        // "B2B", "B2BA", "CDNR", "CDNRA", "ISD", "IMPG", "IMPGSEZ", "B2BCN", "B2BDN"
    QString action;          // "Pending", "Accepted", "Ignored", "Rejected"
    QString portalKey;       // deterministic key for manual linking & actions
    QString supplierGstin;
    QString supplierName;
    QString invNo;
    QDate   invDate;
    QDate   portalDate;
    QString voucherId;       // empty if Only in 2A/2B
    QString pos;
    bool    booksRcm = false, portalRcm = false;
    QString gstr1Filed;      // "Y" / "N" / ""
    QString itcAvailable;    // "Y" / "N" / "T" (+ reason)
    QString itcEligibility;  // "Eligible", "Ineligible 17(5)", "PoS Restricted", "Post Sec 16(4)"
    QString itcClaimPeriod;  // "MMYYYY" or "Deferred"
    QString portalIrn;
    Paise   booksTaxable = 0, booksTax = 0, booksIgst = 0, booksCgst = 0, booksSgst = 0;
    Paise   portalTaxable = 0, portalTax = 0, portalIgst = 0, portalCgst = 0, portalSgst = 0;
    Paise   taxableDiff() const { return booksTaxable - portalTaxable; }
    Paise   taxDiff() const { return booksTax - portalTax; }
};
QVector<Gstr2MatchRow> reconcileGstr2Json(const Books& b, const QByteArray& rawJson, QString* errorOut = nullptr);
QVector<Gstr2MatchRow> reconcileGstr2Detailed(const Books& b, const CompanyProfile& profile, const QByteArray& rawJson,
                                              const RecoState& state, QString* errorOut = nullptr);
QByteArray exportImsActionJson(const QVector<Gstr2MatchRow>& rows, const QString& companyGstin);

// ---- GSTR-9 Annual Return Summary ----
struct Gstr9Row { QString tableNo, description; Paise taxable = 0, igst = 0, cgst = 0, sgst = 0; bool bold = false; };
QVector<Gstr9Row> gstr9Summary(const Books& b);

// ---- Multi-Godown & Batch / Expiry ----
struct GodownStockRow {
    QString godownId, godownName, itemId, itemName, unitSymbol;
    int     decimals = 2;
    MilliQty inQty = 0, outQty = 0, balanceQty = 0;
};
QVector<GodownStockRow> godownSummary(const Books& b);

struct BatchRow {
    QString  itemId, itemName, batchNo, unitSymbol, status;
    QDate    expiryDate;
    int      decimals = 2;
    MilliQty inQty = 0, outQty = 0, balanceQty = 0;
};
QVector<BatchRow> batchSummary(const Books& b);

// ---- Pending Sales / Purchase Orders ----
struct OrderRow {
    QString voucherId, vchType, refNo, itemName, unitSymbol;
    qint64  number = 0;
    QDate   date;
    int     decimals = 2;
    MilliQty qtyMilli = 0;
    Paise   rate = 0, amount = 0;
};
QVector<OrderRow> orderBook(const Books& b, bool salesOrders);

// ---- Cost Centre Breakup ----
struct CostSummaryRow { QString costCentreId, name, category; Paise debit = 0, credit = 0; Paise net() const { return debit - credit; } };
QVector<CostSummaryRow> costCentreSummary(const Books& b);

// ---- Ratio Analysis ----
struct RatioRow { QString name, formula, value; };
QVector<RatioRow> ratioAnalysis(const Books& b);

// ---- Interest Calculation ----
struct InterestLine {
    QDate   fromDate, toDate;
    int     days = 0;
    Paise   balance = 0;     // signed Dr+
    Paise   interest = 0;    // signed Dr+
};
QVector<InterestLine> interestCalculation(const Books& b, const QString& ledgerId, int annualRateBp);

} // namespace core
