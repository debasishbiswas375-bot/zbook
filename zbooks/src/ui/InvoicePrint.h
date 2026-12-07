#pragma once
#include "core/Models.h"

namespace storage { class CompanySession; }
class QWidget;

// Generates an Indian GST Tax Invoice / Credit Note / Debit Note PDF using QPdfWriter.
void printTaxInvoicePdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v);
