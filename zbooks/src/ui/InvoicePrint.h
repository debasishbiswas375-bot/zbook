#pragma once
#include "core/Models.h"

namespace storage { class CompanySession; }
class QWidget;

// Generates an Indian GST Tax Invoice / Credit Note / Debit Note PDF (with IRN/EWB & QR verification block).
void printTaxInvoicePdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v);

// Generates a NIC-style e-Way Bill Slip / Detailed PDF with QR, barcode, Part-A & Part-B transport details.
void printEwayBillPdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v);

// Generates a Cheque Printing PDF layout from a Payment or Contra voucher.
void printChequePdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v);
