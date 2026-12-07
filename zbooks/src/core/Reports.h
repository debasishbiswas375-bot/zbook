#pragma once
#include <QString>
#include <QVector>
#include "core/Books.h"

namespace core {

struct ReportRow {
    QString text;
    Paise amount = 0;
    QString target;          // "group:<id>", "ledger:<id>", "stock:summary", etc.
    bool bold = false;
    bool blank = false;      // padding row so both sides line up
};

// Tally-style two-sided statement (left = Dr side / Liabilities, right = Cr side / Assets).
struct TwoSided {
    QVector<ReportRow> left, right;
    Paise leftTotal = 0, rightTotal = 0;
};

struct TbRow {
    QString text;
    QString target;
    bool isGroup = false;
    bool bold = false;
    LedgerTotals t;          // signed
};

struct LedgerLine {
    QDate date;
    QString particulars;
    QString type;
    qint64 number = 0;
    QString voucherId;
    Paise debit = 0, credit = 0;
    Paise balance = 0;       // signed running balance after this line
};

// Gross profit / net profit for the period are returned through the out-parameters (profit positive).
TwoSided profitAndLoss(const Books& b, Paise* grossProfit = nullptr, Paise* netProfit = nullptr);
TwoSided balanceSheet(const Books& b);
QVector<TbRow> trialBalance(const Books& b, const QString& parentGroupId);
QVector<LedgerLine> ledgerAccount(const Books& b, const QString& ledgerId);

// ---- GST Reports ----
struct GstLine { Paise taxable = 0, cgst = 0, sgst = 0, igst = 0; Paise tax() const { return cgst + sgst + igst; } };
struct GstSummary {
    GstLine outward;   // Sales less Credit Notes
    GstLine inward;    // Purchase less Debit Notes
    GstLine net() const { GstLine n; n.cgst = outward.cgst - inward.cgst; n.sgst = outward.sgst - inward.sgst; n.igst = outward.igst - inward.igst; return n; }
};
GstSummary gstSummary(const Books& b);

struct Gstr1Row {
    QString section;         // "B2B", "B2C", "CDNR" (Credit/Debit Note)
    QString voucherId;
    QDate   date;
    QString vchType;
    qint64  number = 0;
    QString partyName;
    QString partyGstin;
    Paise   taxable = 0, cgst = 0, sgst = 0, igst = 0, invoiceTotal = 0;
};
QVector<Gstr1Row> gstr1Report(const Books& b);

struct Gstr3bRow { QString tableRef, description; Paise taxable = 0, igst = 0, cgst = 0, sgst = 0; bool bold = false; };
QVector<Gstr3bRow> gstr3bReport(const Books& b);

struct HsnRow {
    QString hsn, description, uqc;
    int     decimals = 0;
    MilliQty totalQty = 0;
    Paise   taxable = 0, cgst = 0, sgst = 0, igst = 0;
    Paise   totalTax() const { return cgst + sgst + igst; }
};
QVector<HsnRow> hsnSummary(const Books& b);

// ---- TDS Report ----
struct TdsRow { QString ledgerId, name, section; int rateBp = 0; Paise deducted = 0, paid = 0, payable = 0; };
QVector<TdsRow> tdsSummary(const Books& b);

// ---- Inventory Reports ----
struct StockSummaryRow {
    QString text;
    QString target;          // "stkgrp:<id>" or "item:<id>"
    bool    isGroup = false;
    bool    bold = false;
    QString unitSymbol;
    int     decimals = 2;
    MilliQty openQty = 0, inQty = 0, outQty = 0, closeQty = 0;
    Paise   openVal = 0, inVal = 0, outVal = 0, closeVal = 0, closeRate = 0;
};
QVector<StockSummaryRow> stockSummary(const Books& b, const QString& parentStockGroupId = QString());

struct StockVoucherLine {
    QDate    date;
    QString  particulars;
    QString  vchType;
    qint64   number = 0;
    QString  voucherId;
    MilliQty inQty = 0, outQty = 0, closeQty = 0;
    Paise    inVal = 0, outVal = 0, closeVal = 0;
};
QVector<StockVoucherLine> stockItemAccount(const Books& b, const QString& itemId);

// ---- Bill-by-Bill Outstandings ----
struct BillRow {
    QDate   billDate;
    QString refName;
    QString partyId;
    QString partyName;
    Paise   openingAmount = 0;
    Paise   pendingAmount = 0; // positive = Receivable (Dr) for Debtors, Payable (Cr) for Creditors
    int     ageDays = 0;
};
QVector<BillRow> outstandingBills(const Books& b, bool receivables);

// ---- Bank Reconciliation (BRS) ----
struct BrsLine {
    QString voucherId;
    QDate   date;
    QString particulars;
    QString vchType;
    qint64  number = 0;
    Paise   debit = 0, credit = 0;
    QDate   bankDate;        // invalid = not yet cleared
};
struct BrsReport {
    QVector<BrsLine> lines;
    Paise balanceAsPerBooks = 0;       // signed Dr+
    Paise unclearedDeposits = 0;       // Dr not in bank
    Paise unclearedPayments = 0;       // Cr not in bank
    Paise balanceAsPerBank() const { return balanceAsPerBooks - unclearedDeposits + unclearedPayments; }
};
BrsReport bankReconciliation(const Books& b, const QString& bankLedgerId);

// ---- Cash Flow & Funds Flow ----
TwoSided cashFlow(const Books& b);
TwoSided fundsFlow(const Books& b);

} // namespace core
