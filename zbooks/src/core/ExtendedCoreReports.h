#pragma once
#include <QByteArray>
#include <QDate>
#include <QString>
#include <QVector>
#include "core/Books.h"

namespace core {

// ---- GSTR-2A / GSTR-2B Reconciliation ----
struct Gstr2MatchRow {
    QString status;          // "Matched", "Mismatch", "Only in Books", "Only in 2A/2B"
    QString supplierGstin;
    QString supplierName;
    QString invNo;
    QDate   invDate;
    QString voucherId;       // empty if Only in 2A/2B
    Paise   booksTaxable = 0, booksTax = 0;
    Paise   portalTaxable = 0, portalTax = 0;
    Paise   taxDiff() const { return booksTax - portalTax; }
};
QVector<Gstr2MatchRow> reconcileGstr2Json(const Books& b, const QByteArray& rawJson, QString* errorOut = nullptr);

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
