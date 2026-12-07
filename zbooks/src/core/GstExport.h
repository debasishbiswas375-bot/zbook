#pragma once
#include <QByteArray>
#include <QString>
#include "core/Books.h"

namespace core {

QString gstStateName(const QString& twoDigitCode);
QString gstStateCodeFromGstin(const QString& gstin);

// Exports GSTN Offline-Tool / Portal-compatible GSTR-1 JSON.
QByteArray exportGstr1Json(const Books& b, const QString& sellerGstin, const QString& fpMMYYYY);

// Exports GSTN GSTR-3B JSON summary.
QByteArray exportGstr3bJson(const Books& b, const QString& sellerGstin, const QString& fpMMYYYY);

// Exports NIC e-Invoice (Schema v1.1) JSON for one Sales / CreditNote / DebitNote voucher.
QByteArray exportEInvoiceJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v);

// Exports NIC e-Way Bill (v1.0.08) JSON for one invoice voucher.
QByteArray exportEwayBillJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v);

} // namespace core
