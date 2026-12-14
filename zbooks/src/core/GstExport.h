#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>
#include "core/Books.h"

namespace core {

QString gstStateName(const QString& twoDigitCode);
QString gstStateCodeFromGstin(const QString& gstin);
bool    isValidPincodeForState(const QString& pincode, const QString& stateCode);
QString nicErrorDescription(const QString& code);

// Exports GSTN Offline-Tool / Portal-compatible GSTR-1 JSON.
QByteArray exportGstr1Json(const Books& b, const QString& sellerGstin, const QString& fpMMYYYY);

// Exports GSTN GSTR-3B JSON summary (with Table 4A/4B/4D/5 breakdown).
QByteArray exportGstr3bJson(const Books& b, const QString& sellerGstin, const QString& fpMMYYYY);

// Validations ported from india-compliance (returns empty list when ready for NIC IRP / EWB portal).
QStringList validateEInvoice(const Books& b, const QString& companyName,
                             const CompanyProfile& seller, const Voucher& v);
QStringList validateEwayBill(const Books& b, const QString& companyName,
                             const CompanyProfile& seller, const Voucher& v);

// Exports NIC e-Invoice (Schema v1.1) JSON for one Sales / CreditNote / DebitNote voucher.
QByteArray exportEInvoiceJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v);

// Exports NIC e-Way Bill (v1.0.0621 bulk JSON when offlineFormat=true, or API bill object when false).
QByteArray exportEwayBillJson(const Books& b, const QString& companyName,
                              const CompanyProfile& seller, const Voucher& v,
                              bool offlineFormat = true);

// NIC e-Invoice & e-Way Bill lifecycle payloads (Cancel, EWB by IRN, Update Vehicle Part-B, Extend Validity).
QByteArray exportCancelIrnJson(const Voucher& v, int reasonCode = 2, const QString& remark = QString());
QByteArray exportEwbByIrnJson(const Voucher& v);
QByteArray exportUpdateVehicleJson(const Voucher& v, const QString& newVehNo, int reasonCode = 4,
                                   const QString& reasonRem = QString(), const QString& fromPlace = QString(),
                                   const QString& fromStateCode = QString());
QByteArray exportExtendEwbJson(const Voucher& v, int remainingDistanceKm, int reasonCode = 99,
                               const QString& reasonRem = QString(),
                               const QString& consignmentStatus = QStringLiteral("M"),
                               const QString& transitType = QStringLiteral("R"));
QByteArray exportCancelEwbJson(const Voucher& v, int reasonCode = 2, const QString& remark = QString());

} // namespace core
