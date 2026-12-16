#include "ui/ExtendedReports.h"
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include "core/ExtendedCoreReports.h"
#include "core/FinancialYear.h"
#include "core/GstExport.h"
#include "core/Money.h"
#include "core/Reports.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"
#include "ui/GstOnlineDialog.h"
#include "ui/InvoicePrint.h"
#include "ui/ReportScreens.h"
#include "ui/VoucherScreen.h"

// ================================================================ Stock Summary
StockSummaryScreen::StockSummaryScreen(storage::CompanySession* s, const QString& groupId, QWidget* parent)
    : ReportScreen(s, parent), m_group(groupId) {}

QString StockSummaryScreen::title() const {
    if (m_group.isEmpty()) return tr("Stock Summary");
    core::StockGroup sg;
    return m_session->stockGroups().find(m_group, &sg) ? tr("Stock Summary - %1").arg(sg.name) : tr("Stock Summary");
}

void StockSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::stockSummary(b, m_group);
    setHeaders({tr("Particulars"), tr("Opening Qty"), tr("Opening Val"),
                tr("Inwards Qty"), tr("Inwards Val"),
                tr("Outwards Qty"), tr("Outwards Val"),
                tr("Closing Qty"), tr("Rate"), tr("Closing Value")}, {0});
    m_table->setRowCount(rows.size() + 1);

    core::Paise openV = 0, inV = 0, outV = 0, closeV = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        auto qStr = [&](core::MilliQty q) {
            return (r.isGroup || q == 0) ? QString() : core::formatQty(q, r.decimals, r.unitSymbol);
        };
        put(i, 0, r.text, r.bold, false, r.target);
        put(i, 1, qStr(r.openQty), r.bold, true, r.target);
        put(i, 2, amountText(r.openVal), r.bold, true, r.target);
        put(i, 3, qStr(r.inQty), r.bold, true, r.target);
        put(i, 4, amountText(r.inVal), r.bold, true, r.target);
        put(i, 5, qStr(r.outQty), r.bold, true, r.target);
        put(i, 6, amountText(r.outVal), r.bold, true, r.target);
        put(i, 7, qStr(r.closeQty), r.bold, true, r.target);
        put(i, 8, (r.isGroup || r.closeRate == 0) ? QString() : core::formatRupees(r.closeRate), r.bold, true, r.target);
        put(i, 9, amountText(r.closeVal), r.bold, true, r.target);
        openV += r.openVal; inV += r.inVal; outV += r.outVal; closeV += r.closeVal;
    }
    const int t = rows.size();
    put(t, 0, tr("Grand Total"), true);
    put(t, 2, core::formatRupees(openV), true, true);
    put(t, 4, core::formatRupees(inV), true, true);
    put(t, 6, core::formatRupees(outV), true, true);
    put(t, 9, core::formatRupees(closeV), true, true);
}

void StockSummaryScreen::drill(const QString& target) {
    if (target.startsWith("stkgrp:"))    emit openScreen(new StockSummaryScreen(m_session, target.mid(7)));
    else if (target.startsWith("item:")) emit openScreen(new StockItemVouchersScreen(m_session, target.mid(5)));
}

// ================================================================ Stock Item Vouchers
StockItemVouchersScreen::StockItemVouchersScreen(storage::CompanySession* s, const QString& itemId, QWidget* parent)
    : ReportScreen(s, parent), m_itemId(itemId) {}

QString StockItemVouchersScreen::title() const {
    core::StockItem it;
    return m_session->stockItems().find(m_itemId, &it) ? tr("Stock Vouchers - %1").arg(it.name) : tr("Stock Vouchers");
}

void StockItemVouchersScreen::reload() {
    const core::Books b = loadBooks();
    const core::StockTotals st = b.stockTotals.value(m_itemId);
    const auto lines = core::stockItemAccount(b, m_itemId);
    m_vouchers.clear();
    for (const core::Voucher& v : b.periodVouchers) m_vouchers.insert(v.id, v);

    setHeaders({tr("Date"), tr("Particulars"), tr("Vch Type"), tr("Vch No."),
                tr("In Qty"), tr("In Value"), tr("Out Qty"), tr("Out Value"),
                tr("Closing Qty"), tr("Closing Value")}, {1});
    m_table->setRowCount(lines.size() + 2);

    auto qFmt = [&](core::MilliQty q) { return q == 0 ? QString() : core::formatQty(q, st.decimals, st.unitSymbol); };

    put(0, 1, tr("Opening Balance"), true);
    put(0, 8, qFmt(st.openQty), true, true);
    put(0, 9, amountText(st.openVal), true, true);

    for (int i = 0; i < lines.size(); ++i) {
        const auto& l = lines[i];
        const QString tgt = "voucher:" + l.voucherId;
        put(i + 1, 0, l.date.toString("d-MMM-yy"), false, false, tgt);
        put(i + 1, 1, l.particulars, false, false, tgt);
        put(i + 1, 2, l.vchType, false, false, tgt);
        put(i + 1, 3, QString::number(l.number), false, true, tgt);
        put(i + 1, 4, qFmt(l.inQty), false, true, tgt);
        put(i + 1, 5, amountText(l.inVal), false, true, tgt);
        put(i + 1, 6, qFmt(l.outQty), false, true, tgt);
        put(i + 1, 7, amountText(l.outVal), false, true, tgt);
        put(i + 1, 8, core::formatQty(l.closeQty, st.decimals, st.unitSymbol), false, true, tgt);
        put(i + 1, 9, core::formatRupees(l.closeVal), false, true, tgt);
    }

    const int tot = lines.size() + 1;
    put(tot, 1, tr("Closing Balance"), true);
    put(tot, 4, qFmt(st.inQty), true, true);
    put(tot, 5, amountText(st.inVal), true, true);
    put(tot, 6, qFmt(st.outQty), true, true);
    put(tot, 7, amountText(st.outVal), true, true);
    put(tot, 8, core::formatQty(st.closeQty(), st.decimals, st.unitSymbol), true, true);
    put(tot, 9, core::formatRupees(st.closeVal()), true, true);
}

void StockItemVouchersScreen::drill(const QString& target) {
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

// ================================================================ GSTR-1
void Gstr1Screen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::gstr1Report(b);
    m_vouchers.clear();
    for (const core::Voucher& v : b.periodVouchers) m_vouchers.insert(v.id, v);

    setHeaders({tr("Table"), tr("Date"), tr("Particulars (Party)"), tr("GSTIN"), tr("Vch Type"), tr("Vch No."),
                tr("Taxable"), tr("IGST"), tr("CGST"), tr("SGST"), tr("Invoice Value")}, {2});
    m_table->setRowCount(rows.size() + 1);

    core::Paise taxb = 0, ig = 0, cg = 0, sg = 0, tot = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        const QString tgt = "voucher:" + r.voucherId;
        const int sign = (r.vchType == "CreditNote") ? -1 : 1;
        put(i, 0, r.section, false, false, tgt);
        put(i, 1, r.date.toString("d-MMM-yy"), false, false, tgt);
        put(i, 2, r.partyName, false, false, tgt);
        put(i, 3, r.partyGstin, false, false, tgt);
        put(i, 4, r.vchType, false, false, tgt);
        put(i, 5, QString::number(r.number), false, true, tgt);
        put(i, 6, core::formatRupees(sign * r.taxable), false, true, tgt);
        put(i, 7, core::formatRupees(sign * r.igst), false, true, tgt);
        put(i, 8, core::formatRupees(sign * r.cgst), false, true, tgt);
        put(i, 9, core::formatRupees(sign * r.sgst), false, true, tgt);
        put(i, 10, core::formatRupees(sign * r.invoiceTotal), false, true, tgt);
        taxb += sign * r.taxable; ig += sign * r.igst; cg += sign * r.cgst; sg += sign * r.sgst; tot += sign * r.invoiceTotal;
    }
    const int t = rows.size();
    put(t, 2, tr("Net Outward Total"), true);
    put(t, 6, core::formatRupees(taxb), true, true);
    put(t, 7, core::formatRupees(ig), true, true);
    put(t, 8, core::formatRupees(cg), true, true);
    put(t, 9, core::formatRupees(sg), true, true);
    put(t, 10, core::formatRupees(tot), true, true);
}

void Gstr1Screen::drill(const QString& target) {
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

QList<ButtonSpec> Gstr1Screen::extraButtons() {
    return {
        ButtonSpec{"F5", tr("Export JSON"),  QKeySequence("F5"), [this] { exportJson(); }},
        ButtonSpec{"F6", tr("Upload Online"), QKeySequence("F6"), [this] {
            GstOnlineDialog dlg(m_session, GstOnlineDialog::Target::Gstr1, QString(), this);
            dlg.exec();
        }},
    };
}

void Gstr1Screen::exportJson() {
    const core::Books b = loadBooks();
    const core::CompanyProfile prof = m_session->profile();
    const QString fp = m_session->periodFrom.toString("MMyyyy");
    const QString def = QString("GSTR1_%1_%2.json").arg(prof.gstin.isEmpty() ? QStringLiteral("UNREG") : prof.gstin, fp);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export GSTR-1 JSON for GST Portal"), def, tr("JSON (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, title(), tr("Cannot write file.")); return; }
    f.write(core::exportGstr1Json(b, prof.gstin, fp));
    QMessageBox::information(this, title(),
        tr("GSTR-1 JSON saved to:\n%1\n\nUpload this file on gst.gov.in -> Returns -> Prepare Offline -> Upload JSON.").arg(path));
}

// ================================================================ GSTR-3B
void Gstr3bScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::gstr3bReport(b);
    setHeaders({tr("Table"), tr("Nature of Supplies"), tr("Taxable Value"), tr("IGST"), tr("CGST"), tr("SGST")}, {1});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.tableRef, r.bold);
        put(i, 1, r.description, r.bold);
        put(i, 2, r.tableRef == "6.1" ? QString() : core::formatRupees(r.taxable), r.bold, true);
        put(i, 3, core::formatRupees(r.igst), r.bold, true);
        put(i, 4, core::formatRupees(r.cgst), r.bold, true);
        put(i, 5, core::formatRupees(r.sgst), r.bold, true);
    }
}

QList<ButtonSpec> Gstr3bScreen::extraButtons() {
    return {
        ButtonSpec{"F5", tr("Export JSON"),  QKeySequence("F5"), [this] { exportJson(); }},
        ButtonSpec{"F6", tr("Upload Online"), QKeySequence("F6"), [this] {
            GstOnlineDialog dlg(m_session, GstOnlineDialog::Target::Gstr3b, QString(), this);
            dlg.exec();
        }},
    };
}

void Gstr3bScreen::exportJson() {
    const core::Books b = loadBooks();
    const core::CompanyProfile prof = m_session->profile();
    const QString fp = m_session->periodFrom.toString("MMyyyy");
    const QString def = QString("GSTR3B_%1_%2.json").arg(prof.gstin.isEmpty() ? QStringLiteral("UNREG") : prof.gstin, fp);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export GSTR-3B JSON"), def, tr("JSON (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, title(), tr("Cannot write file.")); return; }
    f.write(core::exportGstr3bJson(b, prof.gstin, fp));
    QMessageBox::information(this, title(), tr("GSTR-3B JSON saved to:\n%1").arg(path));
}

// ================================================================ e-Invoice & e-Way Bill Register
void EInvoiceWayBillScreen::reload() {
    const core::Books b = loadBooks();
    m_vouchers.clear();
    QVector<core::Voucher> invs;
    for (const core::Voucher& v : b.periodVouchers) {
        if (v.type == "Sales" || v.type == "CreditNote" || v.type == "DebitNote") {
            m_vouchers.insert(v.id, v);
            invs.push_back(v);
        }
    }

    setHeaders({tr("Date"), tr("Party"), tr("Vch Type"), tr("Vch No."),
                tr("Invoice Total"), tr("IRN Status"), tr("e-Way Bill No."), tr("Valid Upto"),
                tr("Mode / Vehicle"), tr("Pre-flight")}, {1});
    m_table->setRowCount(invs.size());
    const core::CompanyProfile prof = m_session->profile();
    for (int i = 0; i < invs.size(); ++i) {
        const core::Voucher& v = invs[i];
        const QString tgt = "voucher:" + v.id;
        const bool pDr = (v.type == "Sales" || v.type == "DebitNote");
        QString partyName;
        core::Paise total = 0;
        for (const core::VoucherEntry& e : v.entries) {
            const core::Ledger l = b.ledgerById.value(e.ledgerId);
            const bool isPartyGrp = (l.groupId == "grp.debtors" || l.groupId == "grp.creditors" ||
                                     l.groupId == "grp.cash" || l.groupId == "grp.bank");
            if (e.isDebit == pDr && isPartyGrp) {
                if (partyName.isEmpty()) partyName = l.name;
                total += e.amount;
            }
        }
        const QString irnDisp = v.einvStatus == "Cancelled"
            ? tr("Cancelled")
            : (v.irn.isEmpty() ? tr("Pending") : tr("IRN: %1...").arg(v.irn.left(10)));
        const QString ewbDisp = v.ewbNo.isEmpty() ? tr("-") : QString("%1 (%2)").arg(v.ewbNo, v.ewbStatus.isEmpty() ? QStringLiteral("Gen") : v.ewbStatus);
        const QString mStr = (v.transMode == "2") ? "Rail" : (v.transMode == "3") ? "Air" : (v.transMode == "4") ? "Ship" : "Road";
        const QString vehDisp = v.vehicleNo.isEmpty() ? mStr : QString("%1 | %2").arg(mStr, v.vehicleNo);
        const QStringList valErrs = core::validateEInvoice(b, m_session->manifest().companyName, prof, v);
        put(i, 0, v.date.toString("d-MMM-yy"), false, false, tgt);
        put(i, 1, partyName, false, false, tgt);
        put(i, 2, v.type, false, false, tgt);
        put(i, 3, QString::number(v.number), false, true, tgt);
        put(i, 4, core::formatRupees(total), false, true, tgt);
        put(i, 5, irnDisp, false, false, tgt);
        put(i, 6, ewbDisp, false, false, tgt);
        put(i, 7, v.ewbValidUpto.isValid() ? v.ewbValidUpto.toString("d-MMM-yy") : tr("-"), false, false, tgt);
        put(i, 8, vehDisp, false, false, tgt);
        put(i, 9, valErrs.isEmpty() ? tr("Ready") : tr("%1 issues").arg(valErrs.size()), false, false, tgt);
    }
}

void EInvoiceWayBillScreen::drill(const QString& target) {
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

QList<ButtonSpec> EInvoiceWayBillScreen::extraButtons() {
    return {
        ButtonSpec{"F5", tr("e-Inv JSON"),  QKeySequence("F5"), [this] { exportSelectedJson(false); }},
        ButtonSpec{"F6", tr("EWB JSON"),    QKeySequence("F6"), [this] { exportSelectedJson(true); }},
        ButtonSpec{"F7", tr("Online / API"),QKeySequence("F7"), [this] {
            QString vid;
            if (QTableWidgetItem* cur = m_table->currentItem()) {
                const QString tgt = cur->data(Qt::UserRole).toString();
                if (tgt.startsWith("voucher:")) vid = tgt.mid(8);
            }
            GstOnlineDialog dlg(m_session, GstOnlineDialog::Target::EInvoice, vid, this);
            connect(&dlg, &GstOnlineDialog::voucherUpdated, this, [this] { reload(); });
            dlg.exec();
        }},
        ButtonSpec{"F8", tr("Print EWB PDF"), QKeySequence("F8"), [this] { printSelectedEwb(); }},
        ButtonSpec{"F9", tr("Validate"),      QKeySequence("F9"), [this] { validateSelected(); }},
    };
}

void EInvoiceWayBillScreen::printSelectedEwb() {
    QTableWidgetItem* cur = m_table->currentItem();
    if (!cur) { QMessageBox::information(this, title(), tr("Select an invoice row first.")); return; }
    const QString tgt = cur->data(Qt::UserRole).toString();
    if (!tgt.startsWith("voucher:")) return;
    const core::Voucher v = m_vouchers.value(tgt.mid(8));
    if (!v.id.isEmpty()) printEwayBillPdf(this, m_session, v);
}

void EInvoiceWayBillScreen::validateSelected() {
    QTableWidgetItem* cur = m_table->currentItem();
    if (!cur) { QMessageBox::information(this, title(), tr("Select an invoice row first.")); return; }
    const QString tgt = cur->data(Qt::UserRole).toString();
    if (!tgt.startsWith("voucher:")) return;
    const core::Voucher v = m_vouchers.value(tgt.mid(8));
    if (v.id.isEmpty()) return;
    const core::Books b = loadBooks();
    QStringList errs = core::validateEInvoice(b, m_session->manifest().companyName, m_session->profile(), v);
    QStringList ewbErrs = core::validateEwayBill(b, m_session->manifest().companyName, m_session->profile(), v);
    if (errs.isEmpty() && ewbErrs.isEmpty()) {
        QMessageBox::information(this, title(), tr("All NIC e-Invoice (v1.1) & e-Way Bill validations passed!"));
    } else {
        QMessageBox::warning(this, title(),
            tr("e-Invoice:\n%1\n\ne-Way Bill:\n%2")
                .arg(errs.isEmpty() ? tr("Ready") : ("• " + errs.join("\n• ")),
                     ewbErrs.isEmpty() ? tr("Ready") : ("• " + ewbErrs.join("\n• "))));
    }
}

void EInvoiceWayBillScreen::exportSelectedJson(bool ewb) {
    QTableWidgetItem* cur = m_table->currentItem();
    if (!cur) { QMessageBox::information(this, title(), tr("Select an invoice row first.")); return; }
    const QString tgt = cur->data(Qt::UserRole).toString();
    if (!tgt.startsWith("voucher:")) return;
    const core::Voucher v = m_vouchers.value(tgt.mid(8));
    if (v.id.isEmpty()) return;

    const core::Books b = loadBooks();
    const QString def = QString("%1_%2_%3.json").arg(ewb ? "EWB" : "eInvoice", v.type).arg(v.number);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export JSON for Portal Upload"), def, tr("JSON (*.json)"));
    if (path.isEmpty()) return;

    const QByteArray json = ewb
        ? core::exportEwayBillJson(b, m_session->manifest().companyName, m_session->profile(), v)
        : core::exportEInvoiceJson(b, m_session->manifest().companyName, m_session->profile(), v);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, title(), tr("Cannot write file.")); return; }
    f.write(json);
    QMessageBox::information(this, title(),
        tr("Saved %1 JSON to:\n%2\n\nUpload on NIC %3 portal (bulk JSON upload).")
            .arg(ewb ? "e-Way Bill" : "e-Invoice", path, ewb ? "ewaybillgst.gov.in" : "einvoice1.gst.gov.in"));
}

// ================================================================ HSN Summary
void HsnSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::hsnSummary(b);
    setHeaders({tr("HSN / SAC"), tr("Description"), tr("UQC"), tr("Total Qty"),
                tr("Taxable Value"), tr("IGST"), tr("CGST"), tr("SGST"), tr("Total Tax")}, {1});
    m_table->setRowCount(rows.size() + 1);
    core::Paise taxb = 0, ig = 0, cg = 0, sg = 0, tot = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.hsn);
        put(i, 1, r.description);
        put(i, 2, r.uqc);
        put(i, 3, core::formatQty(r.totalQty, r.decimals), false, true);
        put(i, 4, core::formatRupees(r.taxable), false, true);
        put(i, 5, core::formatRupees(r.igst), false, true);
        put(i, 6, core::formatRupees(r.cgst), false, true);
        put(i, 7, core::formatRupees(r.sgst), false, true);
        put(i, 8, core::formatRupees(r.totalTax()), false, true);
        taxb += r.taxable; ig += r.igst; cg += r.cgst; sg += r.sgst; tot += r.totalTax();
    }
    const int t = rows.size();
    put(t, 1, tr("Total"), true);
    put(t, 4, core::formatRupees(taxb), true, true);
    put(t, 5, core::formatRupees(ig), true, true);
    put(t, 6, core::formatRupees(cg), true, true);
    put(t, 7, core::formatRupees(sg), true, true);
    put(t, 8, core::formatRupees(tot), true, true);
}

// ================================================================ Outstandings
OutstandingScreen::OutstandingScreen(storage::CompanySession* s, bool receivables, QWidget* parent)
    : ReportScreen(s, parent), m_receivables(receivables) {}

QList<ButtonSpec> OutstandingScreen::extraButtons() {
    return {
        ButtonSpec{"F4", m_receivables ? tr("Payables") : tr("Receivables"), QKeySequence("F4"), [this] {
            m_receivables = !m_receivables;
            emit chromeChanged();
            reload();
        }},
    };
}

void OutstandingScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::outstandingBills(b, m_receivables);
    setHeaders({tr("Date"), tr("Ref. No."), tr("Party's Name"), tr("Opening Amount"), tr("Pending Amount"), tr("Age (Days)")}, {2});
    m_table->setRowCount(rows.size() + 1);
    core::Paise openTot = 0, pendTot = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        const QString tgt = "ledger:" + r.partyId;
        put(i, 0, r.billDate.toString("d-MMM-yy"), false, false, tgt);
        put(i, 1, r.refName, false, false, tgt);
        put(i, 2, r.partyName, false, false, tgt);
        put(i, 3, core::formatRupees(r.openingAmount), false, true, tgt);
        put(i, 4, core::formatRupees(r.pendingAmount), false, true, tgt);
        put(i, 5, QString::number(qMax(0, r.ageDays)), false, true, tgt);
        openTot += r.openingAmount;
        pendTot += r.pendingAmount;
    }
    const int t = rows.size();
    put(t, 2, tr("Total Pending"), true);
    put(t, 3, core::formatRupees(openTot), true, true);
    put(t, 4, core::formatRupees(pendTot), true, true);
}

void OutstandingScreen::drill(const QString& target) {
    if (target.startsWith("ledger:")) emit openScreen(new LedgerAccountScreen(m_session, target.mid(7)));
}

// ================================================================ Cash Flow & Funds Flow
FlowStatementScreen::FlowStatementScreen(storage::CompanySession* s, bool fundsFlowMode, QWidget* parent)
    : ReportScreen(s, parent), m_fundsFlow(fundsFlowMode) {}

void FlowStatementScreen::reload() {
    const core::Books b = loadBooks();
    const core::TwoSided ts = m_fundsFlow ? core::fundsFlow(b) : core::cashFlow(b);
    setHeaders({m_fundsFlow ? tr("Sources of Funds") : tr("Inflow"), tr("Amount"),
                m_fundsFlow ? tr("Application of Funds") : tr("Outflow"), tr("Amount")}, {0, 2});
    const int n = qMax(ts.left.size(), ts.right.size());
    m_table->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        if (i < ts.left.size() && !ts.left[i].blank) {
            const auto& r = ts.left[i];
            put(i, 0, r.text, r.bold, false, r.target);
            put(i, 1, core::formatRupees(r.amount), r.bold, true, r.target);
        }
        if (i < ts.right.size() && !ts.right[i].blank) {
            const auto& r = ts.right[i];
            put(i, 2, r.text, r.bold, false, r.target);
            put(i, 3, core::formatRupees(r.amount), r.bold, true, r.target);
        }
    }
}

void FlowStatementScreen::drill(const QString& target) {
    if (target.startsWith("group:")) emit openScreen(new TrialBalanceScreen(m_session, target.mid(6)));
}

// ================================================================ Bank Reconciliation
BankReconScreen::BankReconScreen(storage::CompanySession* s, QWidget* parent) : Screen(parent), m_session(s) {
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);

    auto* top = new QWidget;
    top->setObjectName("reportSubtitle");
    auto* th = new QHBoxLayout(top);
    th->setContentsMargins(14, 6, 14, 6);
    th->addWidget(new QLabel(tr("Bank Account:")));
    m_bankCombo = new QComboBox;
    m_bankCombo->setMinimumWidth(240);
    th->addWidget(m_bankCombo);
    th->addSpacing(20);
    m_subtitle = new QLabel;
    th->addWidget(m_subtitle, 1);
    l->addWidget(top);

    m_table = new QTableWidget;
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setShowGrid(true);
    m_table->verticalHeader()->hide();
    l->addWidget(m_table, 1);

    m_summary = new QLabel;
    m_summary->setObjectName("reportSubtitle");
    m_summary->setContentsMargins(14, 8, 14, 8);
    l->addWidget(m_summary);

    connect(m_bankCombo, &QComboBox::currentIndexChanged, this, [this](int) { reload(); });
}

QList<ButtonSpec> BankReconScreen::buttons() {
    return {
        ButtonSpec{"Ctrl+A", tr("Save BRS"), QKeySequence("Ctrl+A"), [this] { saveBankDates(); }},
        ButtonSpec{"F2",     tr("Period"),   QKeySequence("F2"),     [this] { changePeriod(); }},
        ButtonSpec{"Esc",    tr("Quit"),     QKeySequence(),         [this] { emit closeRequested(); }},
    };
}

void BankReconScreen::onShown() {
    loadBanks();
    reload();
    m_table->setFocus();
}

void BankReconScreen::loadBanks() {
    const QString prevId = m_bankCombo->currentData().toString();
    m_bankCombo->blockSignals(true);
    m_bankCombo->clear();
    m_banks.clear();
    for (const core::Ledger& l : m_session->ledgers().list()) {
        if (l.groupId == "grp.bank" || l.groupId == "grp.bankod") {
            m_banks.push_back(l);
            m_bankCombo->addItem(l.name, l.id);
        }
    }
    const int idx = m_bankCombo->findData(prevId);
    if (idx >= 0) m_bankCombo->setCurrentIndex(idx);
    m_bankCombo->blockSignals(false);
}

void BankReconScreen::reload() {
    if (!m_session->periodFrom.isValid() || !m_session->periodTo.isValid()) {
        const int y = core::fyStartYear(QDate::currentDate());
        m_session->periodFrom = QDate(y, 4, 1);
        m_session->periodTo = QDate(y + 1, 3, 31);
    }
    m_subtitle->setText(QString("%1   |   %2  to  %3   (Type Bank Date as dd-MM-yyyy, then press Ctrl+A to save)")
        .arg(m_session->manifest().companyName,
             m_session->periodFrom.toString("d-MMM-yyyy"),
             m_session->periodTo.toString("d-MMM-yyyy")));

    m_table->clear();
    m_table->setRowCount(0);
    m_voucherIds.clear();
    m_voucherDates.clear();

    const QString bankId = m_bankCombo->currentData().toString();
    if (bankId.isEmpty()) {
        m_table->setColumnCount(1);
        m_table->setHorizontalHeaderLabels({tr("No Bank Accounts found (Create a ledger under Bank Accounts)")});
        m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_summary->setText(tr("Create a ledger under Bank Accounts or Bank OD A/c first."));
        return;
    }

    const core::Books b = core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(),
                                          m_session->periodFrom, m_session->periodTo);
    const core::BrsReport rep = core::bankReconciliation(b, bankId);

    m_table->setColumnCount(7);
    m_table->setHorizontalHeaderLabels({tr("Date"), tr("Particulars"), tr("Vch Type"), tr("Vch No."),
                                        tr("Debit"), tr("Credit"), tr("Bank Date (dd-MM-yyyy)")});
    auto* h = m_table->horizontalHeader();
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int c : {0, 2, 3, 4, 5, 6}) h->setSectionResizeMode(c, QHeaderView::ResizeToContents);

    m_table->setRowCount(rep.lines.size());
    for (int i = 0; i < rep.lines.size(); ++i) {
        const auto& ln = rep.lines[i];
        m_voucherIds.push_back(ln.voucherId);
        m_voucherDates.push_back(ln.date);

        auto roItem = [&](const QString& txt, bool right = false) {
            auto* it = new QTableWidgetItem(txt);
            it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            if (right) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            return it;
        };
        m_table->setItem(i, 0, roItem(ln.date.toString("dd-MM-yyyy")));
        m_table->setItem(i, 1, roItem(ln.particulars));
        m_table->setItem(i, 2, roItem(ln.vchType));
        m_table->setItem(i, 3, roItem(QString::number(ln.number), true));
        m_table->setItem(i, 4, roItem(ln.debit ? core::formatRupees(ln.debit) : QString(), true));
        m_table->setItem(i, 5, roItem(ln.credit ? core::formatRupees(ln.credit) : QString(), true));

        auto* bd = new QTableWidgetItem(ln.bankDate.isValid() ? ln.bankDate.toString("dd-MM-yyyy") : QString());
        bd->setFlags(bd->flags() | Qt::ItemIsEditable);
        m_table->setItem(i, 6, bd);
    }

    m_summary->setText(tr("Balance as per Company Books: %1     |     Amounts not reflected in Bank: +%2 Cr / -%3 Dr     |     Balance as per Bank: %4")
        .arg(core::formatBalance(rep.balanceAsPerBooks),
             core::formatRupees(rep.unclearedPayments),
             core::formatRupees(rep.unclearedDeposits),
             core::formatBalance(rep.balanceAsPerBank())));
}

void BankReconScreen::saveBankDates() {
    if (m_voucherIds.isEmpty()) return;
    for (int i = 0; i < m_table->rowCount(); ++i) {
        const QString txt = m_table->item(i, 6) ? m_table->item(i, 6)->text().trimmed() : QString();
        QDate bd;
        if (!txt.isEmpty() && !core::parseVoucherDate(txt, m_voucherDates[i], &bd)) {
            QMessageBox::warning(this, title(), tr("Row %1: invalid bank date \"%2\".").arg(i + 1).arg(txt));
            m_table->setCurrentCell(i, 6);
            return;
        }
        QString err;
        if (!m_session->vouchers().updateBankDate(m_voucherIds[i], m_voucherDates[i], bd, &err)) {
            QMessageBox::warning(this, title(), err);
            return;
        }
    }
    reload();
    QMessageBox::information(this, title(), tr("Bank reconciliation dates saved."));
}

void BankReconScreen::changePeriod() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Change Period"));
    auto* form = new QFormLayout(&dlg);
    auto* from = new QLineEdit(m_session->periodFrom.toString("dd-MM-yyyy"));
    auto* to   = new QLineEdit(m_session->periodTo.toString("dd-MM-yyyy"));
    form->addRow(tr("From"), from);
    form->addRow(tr("To"), to);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    QDate f, t;
    if (!core::parseVoucherDate(from->text(), m_session->periodFrom, &f) ||
        !core::parseVoucherDate(to->text(), m_session->periodTo, &t) || f > t) {
        QMessageBox::warning(this, title(), tr("Enter valid From and To dates (From <= To)."));
        return;
    }
    m_session->periodFrom = f;
    m_session->periodTo = t;
    reload();
}

// ================================================================ GSTR-2A / 2B / IMS Reconciliation
Gstr2ReconcileScreen::Gstr2ReconcileScreen(storage::CompanySession* s, QWidget* parent) : ReportScreen(s, parent) {
    if (m_session) {
        m_lastJson = m_session->setting(QStringLiteral("gstr2_cached_json")).toUtf8();
        m_state = core::parseRecoState(m_session->setting(QStringLiteral("gstr2_reco_state")));
    }
}

QString Gstr2ReconcileScreen::title() const {
    static const char* kViews[] = {"Document View", "Supplier View", "Match Summary"};
    static const char* kFilters[] = {"All", "Mismatch & Missing", "Suggested Match", "Matched", "Only in Books", "Only in 2A/2B"};
    QString extra = QString("%1 | Filter: %2").arg(tr(kViews[m_viewMode % 3]), tr(kFilters[m_filterMode % 6]));
    if (!m_filterGstin.isEmpty()) extra += QString(" | GSTIN: %1").arg(m_filterGstin);
    return tr("GSTR-2A / 2B & IMS Reconciliation  [%1]").arg(extra);
}

void Gstr2ReconcileScreen::saveState() {
    if (m_session) {
        m_session->setSetting(QStringLiteral("gstr2_reco_state"), core::serializeRecoState(m_state));
    }
}

void Gstr2ReconcileScreen::reload() {
    const core::Books b = loadBooks();
    m_vouchers.clear();
    for (const core::Voucher& v : b.periodVouchers) m_vouchers.insert(v.id, v);

    QString err;
    const QByteArray payload = m_lastJson.isEmpty() ? QByteArrayLiteral("{}") : m_lastJson;
    m_rows = core::reconcileGstr2Detailed(b, m_session->profile(), payload, m_state, &err);

    if (m_viewMode == 2) {
        // Match Summary View
        struct StatAgg { int count = 0; core::Paise bTx = 0, bTax = 0, pTx = 0, pTax = 0; };
        const QStringList order = {"Matched", "Suggested Match", "Manual Match", "Mismatch", "Only in Books", "Only in 2A/2B"};
        QHash<QString, StatAgg> agg;
        for (const auto& r : m_rows) {
            StatAgg& s = agg[r.status];
            s.count++; s.bTx += r.booksTaxable; s.bTax += r.booksTax; s.pTx += r.portalTaxable; s.pTax += r.portalTax;
        }
        setHeaders({tr("Match Status"), tr("Invoices"), tr("Books Taxable"), tr("Books Tax"),
                    tr("2A/2B Taxable"), tr("2A/2B Tax"), tr("Tax Diff")}, {0});
        m_table->setRowCount(order.size() + 1);
        int totC = 0; core::Paise tbTx = 0, tbT = 0, tpTx = 0, tpT = 0;
        for (int i = 0; i < order.size(); ++i) {
            const QString& st = order[i];
            const StatAgg s = agg.value(st);
            const QString tgt = "status:" + st;
            put(i, 0, st, true, false, tgt);
            put(i, 1, QString::number(s.count), false, true, tgt);
            put(i, 2, core::formatRupees(s.bTx), false, true, tgt);
            put(i, 3, core::formatRupees(s.bTax), false, true, tgt);
            put(i, 4, core::formatRupees(s.pTx), false, true, tgt);
            put(i, 5, core::formatRupees(s.pTax), false, true, tgt);
            put(i, 6, core::formatRupees(s.bTax - s.pTax), (s.bTax != s.pTax), true, tgt);
            totC += s.count; tbTx += s.bTx; tbT += s.bTax; tpTx += s.pTx; tpT += s.pTax;
        }
        const int t = order.size();
        put(t, 0, tr("Total"), true);
        put(t, 1, QString::number(totC), true, true);
        put(t, 2, core::formatRupees(tbTx), true, true);
        put(t, 3, core::formatRupees(tbT), true, true);
        put(t, 4, core::formatRupees(tpTx), true, true);
        put(t, 5, core::formatRupees(tpT), true, true);
        put(t, 6, core::formatRupees(tbT - tpT), true, true);
        return;
    }

    if (m_viewMode == 1) {
        // Supplier View
        struct SupAgg { QString name, cfs; int docs = 0, issues = 0; core::Paise bTax = 0, pTax = 0; };
        QHash<QString, SupAgg> byGstin;
        QStringList keys;
        for (const auto& r : m_rows) {
            const QString k = r.supplierGstin.isEmpty() ? r.supplierName : r.supplierGstin;
            if (!byGstin.contains(k)) keys << k;
            SupAgg& sa = byGstin[k];
            if (sa.name.isEmpty()) sa.name = r.supplierName;
            if (!r.gstr1Filed.isEmpty()) sa.cfs = r.gstr1Filed;
            sa.docs++;
            if (r.status != "Matched" && r.status != "Manual Match") sa.issues++;
            sa.bTax += r.booksTax;
            sa.pTax += r.portalTax;
        }
        setHeaders({tr("Supplier GSTIN"), tr("Supplier Name"), tr("GSTR-1 Filed"), tr("Docs"),
                    tr("Action / Mismatch"), tr("Books Tax"), tr("2A/2B Tax"), tr("Tax Diff")}, {1});
        m_table->setRowCount(keys.size());
        for (int i = 0; i < keys.size(); ++i) {
            const QString& k = keys[i];
            const SupAgg& sa = byGstin[k];
            const QString tgt = "gstin:" + k;
            put(i, 0, k, false, false, tgt);
            put(i, 1, sa.name, false, false, tgt);
            put(i, 2, sa.cfs.isEmpty() ? tr("-") : sa.cfs, false, false, tgt);
            put(i, 3, QString::number(sa.docs), false, true, tgt);
            put(i, 4, sa.issues == 0 ? tr("All Matched") : tr("%1 to review").arg(sa.issues), sa.issues > 0, true, tgt);
            put(i, 5, core::formatRupees(sa.bTax), false, true, tgt);
            put(i, 6, core::formatRupees(sa.pTax), false, true, tgt);
            put(i, 7, core::formatRupees(sa.bTax - sa.pTax), sa.bTax != sa.pTax, true, tgt);
        }
        return;
    }

    // Document View (default)
    m_visibleRows.clear();
    for (const auto& r : m_rows) {
        if (!m_filterGstin.isEmpty() && r.supplierGstin != m_filterGstin && r.supplierName != m_filterGstin) continue;
        if (m_filterMode == 1 && (r.status == "Matched" || r.status == "Manual Match")) continue;
        if (m_filterMode == 2 && r.status != "Suggested Match") continue;
        if (m_filterMode == 3 && r.status != "Matched") continue;
        if (m_filterMode == 4 && r.status != "Only in Books") continue;
        if (m_filterMode == 5 && r.status != "Only in 2A/2B") continue;
        m_visibleRows.push_back(r);
    }

    setHeaders({tr("Status"), tr("Match Detail"), tr("Action"), tr("Cat"), tr("Supplier GSTIN"), tr("Party Name"),
                tr("Invoice No."), tr("Date"), tr("Books Tax"), tr("2A/2B Tax"), tr("Tax Diff"),
                tr("ITC / Sec 16(4)")}, {5});
    m_table->setRowCount(m_visibleRows.size() + 1);
    core::Paise sumBTax = 0, sumPTax = 0;
    for (int i = 0; i < m_visibleRows.size(); ++i) {
        const auto& r = m_visibleRows[i];
        const QString tgt = QString("doc:%1").arg(i);
        put(i, 0, r.status, true, false, tgt);
        put(i, 1, r.matchReason, false, false, tgt);
        put(i, 2, r.action, false, false, tgt);
        put(i, 3, r.category, false, false, tgt);
        put(i, 4, r.supplierGstin, false, false, tgt);
        put(i, 5, r.supplierName, false, false, tgt);
        put(i, 6, r.invNo, false, false, tgt);
        put(i, 7, r.invDate.isValid() ? r.invDate.toString("d-MMM-yy") : QString(), false, false, tgt);
        put(i, 8, core::formatRupees(r.booksTax), false, true, tgt);
        put(i, 9, core::formatRupees(r.portalTax), false, true, tgt);
        put(i, 10, core::formatRupees(r.taxDiff()), r.taxDiff() != 0, true, tgt);
        put(i, 11, QString("%1 [%2]").arg(r.itcEligibility, r.itcClaimPeriod), false, false, tgt);
        sumBTax += r.booksTax; sumPTax += r.portalTax;
    }
    const int tot = m_visibleRows.size();
    put(tot, 5, tr("Total (%1 Documents)").arg(m_visibleRows.size()), true);
    put(tot, 8, core::formatRupees(sumBTax), true, true);
    put(tot, 9, core::formatRupees(sumPTax), true, true);
    put(tot, 10, core::formatRupees(sumBTax - sumPTax), true, true);
}

void Gstr2ReconcileScreen::drill(const QString& target) {
    if (target.startsWith("status:")) {
        const QString st = target.mid(7);
        m_viewMode = 0;
        m_filterGstin.clear();
        if (st == "Suggested Match") m_filterMode = 2;
        else if (st == "Matched") m_filterMode = 3;
        else if (st == "Only in Books") m_filterMode = 4;
        else if (st == "Only in 2A/2B") m_filterMode = 5;
        else if (st == "Mismatch") m_filterMode = 1;
        else m_filterMode = 0;
        emit chromeChanged();
        reload();
        return;
    }
    if (target.startsWith("gstin:")) {
        m_filterGstin = target.mid(6);
        m_viewMode = 0;
        m_filterMode = 0;
        emit chromeChanged();
        reload();
        return;
    }
    if (target.startsWith("doc:")) {
        const int idx = target.mid(4).toInt();
        if (idx >= 0 && idx < m_visibleRows.size()) openMatchDetailDialog(idx);
    }
}

void Gstr2ReconcileScreen::openMatchDetailDialog(int rowIdx) {
    const core::Gstr2MatchRow r = m_visibleRows[rowIdx];
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Purchase Reconciliation Detail — %1 (%2)").arg(r.invNo, r.status));
    dlg.setMinimumWidth(640);
    auto* v = new QVBoxLayout(&dlg);

    auto* info = new QLabel(tr("<b>Status:</b> %1 (%2) &nbsp;|&nbsp; <b>Category:</b> %3 &nbsp;|&nbsp; <b>GSTR-1 Filed:</b> %4<br/>"
                               "<b>Action:</b> %5 &nbsp;|&nbsp; <b>ITC Eligibility:</b> %6 &nbsp;|&nbsp; <b>Claim Period:</b> %7")
        .arg(r.status.toHtmlEscaped(), r.matchReason.isEmpty() ? "-" : r.matchReason.toHtmlEscaped(),
             r.category.isEmpty() ? "-" : r.category, r.gstr1Filed.isEmpty() ? "-" : r.gstr1Filed,
             r.action, r.itcEligibility, r.itcClaimPeriod));
    v->addWidget(info);

    auto* tbl = new QTableWidget(7, 4);
    tbl->setHorizontalHeaderLabels({tr("Field"), tr("Books (Purchase Voucher)"), tr("GST Portal (2A / 2B / IMS)"), tr("Difference")});
    tbl->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tbl->verticalHeader()->setVisible(false);
    auto setR = [&](int row, const QString& fld, const QString& bVal, const QString& pVal, const QString& diff, bool warn) {
        tbl->setItem(row, 0, new QTableWidgetItem(fld));
        tbl->setItem(row, 1, new QTableWidgetItem(bVal));
        tbl->setItem(row, 2, new QTableWidgetItem(pVal));
        auto* d = new QTableWidgetItem(diff);
        if (warn) d->setForeground(QColor("#b00020"));
        tbl->setItem(row, 3, d);
    };
    setR(0, tr("Supplier GSTIN"), r.supplierGstin, r.supplierGstin, "-", false);
    setR(1, tr("Invoice No."), r.voucherId.isEmpty() ? "-" : r.invNo, r.portalKey.isEmpty() ? "-" : r.invNo, r.status == "Matched" ? "Match" : r.matchReason, r.status != "Matched");
    setR(2, tr("Invoice Date"), r.invDate.isValid() ? r.invDate.toString("d-MMM-yy") : "-", r.portalDate.isValid() ? r.portalDate.toString("d-MMM-yy") : "-", "-", false);
    setR(3, tr("Taxable Value"), core::formatRupees(r.booksTaxable), core::formatRupees(r.portalTaxable), core::formatRupees(r.taxableDiff()), r.taxableDiff() != 0);
    setR(4, tr("IGST"), core::formatRupees(r.booksIgst), core::formatRupees(r.portalIgst), core::formatRupees(r.booksIgst - r.portalIgst), r.booksIgst != r.portalIgst);
    setR(5, tr("CGST / SGST"), core::formatRupees(r.booksCgst + r.booksSgst), core::formatRupees(r.portalCgst + r.portalSgst),
         core::formatRupees((r.booksCgst + r.booksSgst) - (r.portalCgst + r.portalSgst)),
         (r.booksCgst + r.booksSgst) != (r.portalCgst + r.portalSgst));
    setR(6, tr("Total Tax"), core::formatRupees(r.booksTax), core::formatRupees(r.portalTax), core::formatRupees(r.taxDiff()), r.taxDiff() != 0);
    v->addWidget(tbl);

    auto* actRow = new QHBoxLayout;
    const QString docKey = r.voucherId.isEmpty() ? r.portalKey : r.voucherId;
    auto* accBtn = new QPushButton(tr("Accept"));
    auto* penBtn = new QPushButton(tr("Mark Pending"));
    auto* ignBtn = new QPushButton(tr("Ignore"));
    auto* rejBtn = new QPushButton(tr("Reject (IMS)"));
    actRow->addWidget(accBtn); actRow->addWidget(penBtn); actRow->addWidget(ignBtn); actRow->addWidget(rejBtn);
    actRow->addStretch(1);

    auto setAct = [&](const QString& a) {
        m_state.docActions.insert(docKey, a);
        saveState();
        dlg.accept();
        reload();
    };
    connect(accBtn, &QPushButton::clicked, &dlg, [&] { setAct(QStringLiteral("Accepted")); });
    connect(penBtn, &QPushButton::clicked, &dlg, [&] { setAct(QStringLiteral("Pending")); });
    connect(ignBtn, &QPushButton::clicked, &dlg, [&] { setAct(QStringLiteral("Ignored")); });
    connect(rejBtn, &QPushButton::clicked, &dlg, [&] { setAct(QStringLiteral("Rejected")); });

    if (!r.voucherId.isEmpty() && !r.portalKey.isEmpty()) {
        auto* copyBtn = new QPushButton(tr("Copy Portal Inv No/Date -> Books"));
        connect(copyBtn, &QPushButton::clicked, &dlg, [&] {
            core::Voucher uv = m_vouchers.value(r.voucherId);
            if (!uv.id.isEmpty()) {
                uv.refNo = r.invNo;
                if (r.portalDate.isValid()) uv.refDate = r.portalDate;
                QString err;
                if (m_session->vouchers().update(uv, uv.date, &err)) {
                    dlg.accept();
                    reload();
                } else {
                    QMessageBox::warning(&dlg, title(), err);
                }
            }
        });
        actRow->addWidget(copyBtn);
    }
    if (!r.voucherId.isEmpty() && m_state.manualLinks.contains(r.voucherId)) {
        auto* unlkBtn = new QPushButton(tr("Unlink"));
        connect(unlkBtn, &QPushButton::clicked, &dlg, [&] {
            m_state.manualLinks.remove(r.voucherId);
            saveState();
            dlg.accept();
            reload();
        });
        actRow->addWidget(unlkBtn);
    } else if (r.status == "Only in Books") {
        auto* linkBtn = new QPushButton(tr("Link to 2A/2B..."));
        connect(linkBtn, &QPushButton::clicked, &dlg, [&] {
            QStringList opts, keys;
            for (const auto& pr : m_rows) {
                if (pr.status == "Only in 2A/2B") {
                    opts << QString("%1 | %2 | %3 | Tax: %4").arg(pr.supplierGstin, pr.invNo, pr.invDate.toString("dd-MM-yy"), core::formatRupees(pr.portalTax));
                    keys << pr.portalKey;
                }
            }
            if (opts.isEmpty()) { QMessageBox::information(&dlg, title(), tr("No unlinked 2A/2B invoices available.")); return; }
            bool ok = false;
            const QString picked = QInputDialog::getItem(&dlg, tr("Manual Link"), tr("Select matching 2A/2B invoice:"), opts, 0, false, &ok);
            const int pIdx = opts.indexOf(picked);
            if (ok && pIdx >= 0) {
                m_state.manualLinks.insert(r.voucherId, keys[pIdx]);
                saveState();
                dlg.accept();
                reload();
            }
        });
        actRow->addWidget(linkBtn);
    }

    if (!r.voucherId.isEmpty()) {
        auto* openBtn = new QPushButton(tr("Open Voucher"));
        connect(openBtn, &QPushButton::clicked, &dlg, [&] {
            const core::Voucher vv = m_vouchers.value(r.voucherId);
            dlg.accept();
            if (!vv.id.isEmpty()) emit openScreen(new VoucherScreen(m_session, vv));
        });
        actRow->addWidget(openBtn);
    } else if (r.status == "Only in 2A/2B") {
        auto* crtBtn = new QPushButton(tr("Create Purchase Voucher"));
        connect(crtBtn, &QPushButton::clicked, &dlg, [&] {
            // Ensure supplier ledger exists under Sundry Creditors
            QVector<core::Ledger> leds = m_session->ledgers().list();
            QString partyId;
            for (const core::Ledger& l : leds) {
                if (!r.supplierGstin.isEmpty() && l.gstin.compare(r.supplierGstin, Qt::CaseInsensitive) == 0) { partyId = l.id; break; }
            }
            if (partyId.isEmpty()) {
                core::Ledger sup{QString(), r.supplierName.isEmpty() ? r.supplierGstin : r.supplierName,
                                 QStringLiteral("grp.creditors"), 0, false, 0, QString(), QString(), QString(), r.supplierGstin, QString()};
                QString lerr;
                if (m_session->ledgers().save(sup, &lerr)) partyId = sup.id;
            }
            dlg.accept();
            emit openScreen(new VoucherScreen(m_session, QStringLiteral("Purchase")));
        });
        actRow->addWidget(crtBtn);
    }

    auto* closeBtn = new QPushButton(tr("Close"));
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    actRow->addWidget(closeBtn);
    v->addLayout(actRow);
    dlg.exec();
}

QList<ButtonSpec> Gstr2ReconcileScreen::extraButtons() {
    return {
        ButtonSpec{"F4", tr("View Mode"),       QKeySequence("F4"), [this] { m_viewMode = (m_viewMode + 1) % 3; emit chromeChanged(); reload(); }},
        ButtonSpec{"F5", tr("Load 2A/2B JSON"), QKeySequence("F5"), [this] { loadPortalJson(); }},
        ButtonSpec{"F6", tr("Filter Status"),   QKeySequence("F6"), [this] { m_filterMode = (m_filterMode + 1) % 6; m_filterGstin.clear(); m_viewMode = 0; emit chromeChanged(); reload(); }},
        ButtonSpec{"F7", tr("Accept Suggested"),QKeySequence("F7"), [this] { acceptSuggested(); }},
        ButtonSpec{"F8", tr("Export IMS JSON"), QKeySequence("F8"), [this] { exportIms(); }},
    };
}

void Gstr2ReconcileScreen::loadPortalJson() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Select GSTR-2A / GSTR-2B / IMS JSON from GST Portal"),
                                                      QString(), tr("JSON (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, title(), tr("Cannot read file.")); return; }
    m_lastJson = f.readAll();
    if (m_session) m_session->setSetting(QStringLiteral("gstr2_cached_json"), QString::fromUtf8(m_lastJson));
    m_filterGstin.clear();
    m_viewMode = 0;
    reload();
}

void Gstr2ReconcileScreen::acceptSuggested() {
    int count = 0;
    for (const auto& r : m_rows) {
        if ((r.status == "Matched" || r.status == "Suggested Match") && r.action != "Accepted") {
            const QString k = r.voucherId.isEmpty() ? r.portalKey : r.voucherId;
            if (!k.isEmpty()) { m_state.docActions.insert(k, QStringLiteral("Accepted")); ++count; }
        }
    }
    saveState();
    reload();
    QMessageBox::information(this, title(), tr("Marked %1 Matched / Suggested Match invoices as Accepted.").arg(count));
}

void Gstr2ReconcileScreen::exportIms() {
    const QByteArray json = core::exportImsActionJson(m_rows, m_session->profile().gstin);
    const QString path = QFileDialog::getSaveFileName(this, tr("Save IMS Action JSON"), QStringLiteral("IMS_Actions.json"), tr("JSON (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, title(), tr("Cannot write file.")); return; }
    f.write(json);
    QMessageBox::information(this, title(), tr("Saved IMS Actions JSON to:\n%1").arg(path));
}

// ================================================================ GSTR-9 Annual Summary
void Gstr9Screen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::gstr9Summary(b);
    setHeaders({tr("Table"), tr("Particulars"), tr("Taxable Value"), tr("IGST"), tr("CGST"), tr("SGST")}, {1});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.tableNo, r.bold);
        put(i, 1, r.description, r.bold);
        put(i, 2, r.tableNo == "9" ? QString() : core::formatRupees(r.taxable), r.bold, true);
        put(i, 3, core::formatRupees(r.igst), r.bold, true);
        put(i, 4, core::formatRupees(r.cgst), r.bold, true);
        put(i, 5, core::formatRupees(r.sgst), r.bold, true);
    }
}

// ================================================================ Godown Summary
void GodownSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::godownSummary(b);
    setHeaders({tr("Godown / Location"), tr("Stock Item"), tr("Inwards"), tr("Outwards"), tr("Closing Balance")}, {1});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.godownName, true);
        put(i, 1, r.itemName);
        put(i, 2, core::formatQty(r.inQty, r.decimals, r.unitSymbol), false, true);
        put(i, 3, core::formatQty(r.outQty, r.decimals, r.unitSymbol), false, true);
        put(i, 4, core::formatQty(r.balanceQty, r.decimals, r.unitSymbol), true, true);
    }
}

// ================================================================ Batch & Expiry Report
void BatchSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::batchSummary(b);
    setHeaders({tr("Stock Item"), tr("Batch No."), tr("Expiry Date"), tr("Status"), tr("In Qty"), tr("Out Qty"), tr("Balance Qty")}, {0});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.itemName);
        put(i, 1, r.batchNo);
        put(i, 2, r.expiryDate.isValid() ? r.expiryDate.toString("dd-MMM-yyyy") : tr("-"));
        put(i, 3, r.status, r.status == "Expired");
        put(i, 4, core::formatQty(r.inQty, r.decimals, r.unitSymbol), false, true);
        put(i, 5, core::formatQty(r.outQty, r.decimals, r.unitSymbol), false, true);
        put(i, 6, core::formatQty(r.balanceQty, r.decimals, r.unitSymbol), true, true);
    }
}

// ================================================================ Order Book
void OrderBookScreen::reload() {
    const core::Books b = loadBooks();
    m_vouchers.clear();
    for (const core::Voucher& v : b.periodVouchers) m_vouchers.insert(v.id, v);
    const auto rows = core::orderBook(b, m_sales);
    setHeaders({tr("Date"), tr("Order No."), tr("Ref No."), tr("Stock Item"), tr("Qty"), tr("Rate"), tr("Amount")}, {3});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        const QString tgt = "voucher:" + r.voucherId;
        put(i, 0, r.date.toString("d-MMM-yy"), false, false, tgt);
        put(i, 1, QString::number(r.number), false, true, tgt);
        put(i, 2, r.refNo, false, false, tgt);
        put(i, 3, r.itemName, false, false, tgt);
        put(i, 4, core::formatQty(r.qtyMilli, r.decimals, r.unitSymbol), false, true, tgt);
        put(i, 5, core::formatRupees(r.rate), false, true, tgt);
        put(i, 6, core::formatRupees(r.amount), false, true, tgt);
    }
}

void OrderBookScreen::drill(const QString& target) {
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

QList<ButtonSpec> OrderBookScreen::extraButtons() {
    return {ButtonSpec{"F4", m_sales ? tr("Purchase Orders") : tr("Sales Orders"), QKeySequence("F4"), [this] {
        m_sales = !m_sales;
        emit chromeChanged();
        reload();
    }}};
}

// ================================================================ Cost Centre Summary
void CostCentreSummaryScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::costCentreSummary(b);
    setHeaders({tr("Cost Centre"), tr("Category"), tr("Debit"), tr("Credit"), tr("Net")}, {0});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        put(i, 0, r.name, true);
        put(i, 1, r.category);
        put(i, 2, core::formatRupees(r.debit), false, true);
        put(i, 3, core::formatRupees(r.credit), false, true);
        put(i, 4, core::formatBalance(r.net()), true, true);
    }
}

// ================================================================ Ratio Analysis
void RatioAnalysisScreen::reload() {
    const core::Books b = loadBooks();
    const auto rows = core::ratioAnalysis(b);
    setHeaders({tr("Principal Ratio"), tr("Formula"), tr("Value")}, {1});
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        put(i, 0, rows[i].name, true);
        put(i, 1, rows[i].formula);
        put(i, 2, rows[i].value, true, true);
    }
}

// ================================================================ Interest Calculation
void InterestScreen::reload() {
    const core::Books b = loadBooks();
    if (m_ledgerId.isEmpty() && !b.ledgers.isEmpty()) m_ledgerId = b.ledgers[0].id;
    const auto lines = core::interestCalculation(b, m_ledgerId, m_rateBp);
    const QString lname = b.ledgerById.value(m_ledgerId).name;

    setHeaders({tr("From"), tr("To"), tr("Days"), tr("Balance (%1)").arg(lname), tr("Interest @ %1% p.a.").arg(core::formatRatePercent(m_rateBp))}, {3});
    m_table->setRowCount(lines.size() + 1);
    core::Paise totInt = 0;
    for (int i = 0; i < lines.size(); ++i) {
        const auto& ln = lines[i];
        put(i, 0, ln.fromDate.toString("d-MMM-yy"));
        put(i, 1, ln.toDate.toString("d-MMM-yy"));
        put(i, 2, QString::number(ln.days), false, true);
        put(i, 3, core::formatBalance(ln.balance), false, true);
        put(i, 4, core::formatBalance(ln.interest), false, true);
        totInt += ln.interest;
    }
    const int t = lines.size();
    put(t, 3, tr("Net Interest Payable / (Receivable)"), true, true);
    put(t, 4, core::formatBalance(totInt), true, true);
}

QList<ButtonSpec> InterestScreen::extraButtons() {
    return {ButtonSpec{"F4", tr("Ledger / Rate"), QKeySequence("F4"), [this] { chooseLedgerAndRate(); }}};
}

void InterestScreen::chooseLedgerAndRate() {
    const auto ledgers = m_session->ledgers().list();
    if (ledgers.isEmpty()) return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Interest Parameters"));
    auto* form = new QFormLayout(&dlg);
    auto* cb = new QComboBox;
    for (const core::Ledger& l : ledgers) cb->addItem(l.name, l.id);
    const int cur = cb->findData(m_ledgerId);
    if (cur >= 0) cb->setCurrentIndex(cur);
    auto* rt = new QLineEdit(core::formatRatePercent(m_rateBp));
    form->addRow(tr("Ledger"), cb);
    form->addRow(tr("Interest Rate % p.a."), rt);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    int bp = 0;
    if (!core::parseRatePercent(rt->text(), &bp)) { QMessageBox::warning(this, title(), tr("Invalid rate.")); return; }
    m_ledgerId = cb->currentData().toString();
    m_rateBp = bp;
    reload();
}

// ================================================================ Voucher Register (Sales / Purchase / Journal / etc.)
VoucherRegisterScreen::VoucherRegisterScreen(storage::CompanySession* s, const QString& vchType, QWidget* parent,
                                             const QDate& monthStart)
    : ReportScreen(s, parent), m_vchType(vchType), m_monthStart(monthStart) {}

QString VoucherRegisterScreen::title() const {
    if (m_monthStart.isValid()) return tr("%1 Register - %2").arg(m_vchType == "CreditNote" ? tr("Credit Note")
        : m_vchType == "DebitNote" ? tr("Debit Note") : m_vchType, m_monthStart.toString("MMMM yyyy"));
    if (m_vchType == "Sales")      return tr("Sales Register");
    if (m_vchType == "Purchase")   return tr("Purchase Register");
    if (m_vchType == "Journal")    return tr("Journal Register");
    if (m_vchType == "Payment")    return tr("Payment Register (Cheque Print)");
    if (m_vchType == "Receipt")    return tr("Receipt Register");
    if (m_vchType == "Contra")     return tr("Contra Register");
    if (m_vchType == "CreditNote") return tr("Credit Note Register");
    if (m_vchType == "DebitNote")  return tr("Debit Note Register");
    return tr("%1 Register").arg(m_vchType);
}

void VoucherRegisterScreen::reload() {
    const core::Books b = loadBooks();
    m_vouchers.clear();
    QVector<core::Voucher> rows;
    for (const core::Voucher& v : b.periodVouchers) {
        if (v.type == m_vchType && (!m_monthStart.isValid() ||
            (v.date.year() == m_monthStart.year() && v.date.month() == m_monthStart.month()))) {
            m_vouchers.insert(v.id, v);
            rows.push_back(v);
        }
    }

    const bool isGstType = (m_vchType == "Sales" || m_vchType == "Purchase" ||
                            m_vchType == "CreditNote" || m_vchType == "DebitNote");
    if (!m_monthStart.isValid()) { reloadMonthly(b, rows, isGstType); return; }
    if (isGstType) {
        setHeaders({tr("Date"), tr("Particulars (Party)"), tr("Vch Type"), tr("Vch No."),
                    tr("Ref / Inv No."), tr("Taxable Value"), tr("Tax (GST)"), tr("Invoice Total")}, {1});
    } else {
        setHeaders({tr("Date"), tr("Particulars"), tr("Vch Type"), tr("Vch No."),
                    tr("Ref / Narration"), tr("Debit Amount"), tr("Credit Amount")}, {1});
    }
    m_table->setRowCount(rows.size() + 1);

    core::Paise totA = 0, totB = 0, totC = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const core::Voucher& v = rows[i];
        const QString tgt = "voucher:" + v.id;
        QString part;
        if (isGstType) {
            const bool partyDr = (v.type == "Sales" || v.type == "DebitNote");
            core::Paise taxable = 0, tax = 0, total = 0;
            for (const core::VoucherEntry& e : v.entries) {
                const core::Ledger l = b.ledgerById.value(e.ledgerId);
                if (e.isDebit == partyDr) {
                    if (part.isEmpty()) part = l.name;
                    total += e.amount;
                } else if (!l.taxKind.isEmpty() && l.taxKind != "TDS") {
                    tax += e.amount;
                } else {
                    taxable += e.amount;
                }
            }
            put(i, 0, v.date.toString("d-MMM-yy"), false, false, tgt);
            put(i, 1, part, false, false, tgt);
            put(i, 2, v.type, false, false, tgt);
            put(i, 3, QString::number(v.number), false, true, tgt);
            put(i, 4, v.refNo, false, false, tgt);
            put(i, 5, core::formatRupees(taxable), false, true, tgt);
            put(i, 6, core::formatRupees(tax), false, true, tgt);
            put(i, 7, core::formatRupees(total), false, true, tgt);
            totA += taxable; totB += tax; totC += total;
        } else {
            core::Paise dr = 0, cr = 0;
            for (const core::VoucherEntry& e : v.entries) {
                if (part.isEmpty()) part = b.ledgerById.value(e.ledgerId).name;
                if (e.isDebit) dr += e.amount;
                else           cr += e.amount;
            }
            put(i, 0, v.date.toString("d-MMM-yy"), false, false, tgt);
            put(i, 1, part, false, false, tgt);
            put(i, 2, v.type, false, false, tgt);
            put(i, 3, QString::number(v.number), false, true, tgt);
            put(i, 4, v.refNo.isEmpty() ? v.narration : v.refNo, false, false, tgt);
            put(i, 5, core::formatRupees(dr), false, true, tgt);
            put(i, 6, core::formatRupees(cr), false, true, tgt);
            totA += dr; totB += cr;
        }
    }
    const int t = rows.size();
    put(t, 1, tr("Total (%1 Vouchers)").arg(rows.size()), true);
    if (isGstType) {
        put(t, 5, core::formatRupees(totA), true, true);
        put(t, 6, core::formatRupees(totB), true, true);
        put(t, 7, core::formatRupees(totC), true, true);
    } else {
        put(t, 5, core::formatRupees(totA), true, true);
        put(t, 6, core::formatRupees(totB), true, true);
    }
}

// Tally opens a register as a month-wise summary; Enter on a month lists that month's vouchers.
void VoucherRegisterScreen::reloadMonthly(const core::Books& b, const QVector<core::Voucher>& rows, bool isGstType) {
    if (isGstType)
        setHeaders({tr("Particulars"), tr("Vouchers"), tr("Taxable Value"), tr("Tax (GST)"), tr("Invoice Total")}, {0});
    else
        setHeaders({tr("Particulars"), tr("Vouchers"), tr("Debit"), tr("Credit")}, {0});

    QDate m(m_session->periodFrom.year(), m_session->periodFrom.month(), 1);
    const QDate last(m_session->periodTo.year(), m_session->periodTo.month(), 1);
    QVector<QDate> months;
    for (; m <= last; m = m.addMonths(1)) months.push_back(m);
    m_table->setRowCount(months.size() + 2);                 // + filler + Grand Total

    core::Paise gA = 0, gB = 0, gC = 0; int gN = 0;
    for (int i = 0; i < months.size(); ++i) {
        core::Paise a = 0, bb = 0, c = 0; int n = 0;
        for (const core::Voucher& v : rows) {
            if (v.date.year() != months[i].year() || v.date.month() != months[i].month()) continue;
            ++n;
            if (isGstType) {
                const bool partyDr = (v.type == "Sales" || v.type == "DebitNote");
                for (const core::VoucherEntry& e : v.entries) {
                    const core::Ledger l = b.ledgerById.value(e.ledgerId);
                    if (e.isDebit == partyDr) c += e.amount;
                    else if (!l.taxKind.isEmpty() && l.taxKind != "TDS") bb += e.amount;
                    else a += e.amount;
                }
            } else {
                for (const core::VoucherEntry& e : v.entries) (e.isDebit ? a : bb) += e.amount;
            }
        }
        const QString tgt = "month:" + months[i].toString(Qt::ISODate);
        put(i, 0, months[i].toString("MMMM yyyy"), false, false, tgt);
        put(i, 1, n ? QString::number(n) : QString(), false, true, tgt);
        put(i, 2, amountText(a), false, true, tgt);
        put(i, 3, amountText(bb), false, true, tgt);
        if (isGstType) put(i, 4, amountText(c), false, true, tgt);
        gA += a; gB += bb; gC += c; gN += n;
    }
    const int t = months.size() + 1;
    put(t, 0, tr("Grand Total"), true);
    put(t, 1, QString::number(gN), true, true);
    put(t, 2, amountText(gA), true, true);
    put(t, 3, amountText(gB), true, true);
    if (isGstType) put(t, 4, amountText(gC), true, true);
    setSpacerRow(months.size());
}

void VoucherRegisterScreen::drill(const QString& target) {
    if (target.startsWith("month:")) {
        emit openScreen(new VoucherRegisterScreen(m_session, m_vchType, nullptr, QDate::fromString(target.mid(6), Qt::ISODate)));
        return;
    }
    if (!target.startsWith("voucher:")) return;
    const auto it = m_vouchers.constFind(target.mid(8));
    if (it != m_vouchers.constEnd()) emit openScreen(new VoucherScreen(m_session, *it));
}

QList<ButtonSpec> VoucherRegisterScreen::extraButtons() {
    return {
        ButtonSpec{"Alt+C", tr("Create Voucher"), QKeySequence("Alt+C"),
                   [this] { emit openScreen(new VoucherScreen(m_session, m_vchType)); }},
    };
}
