#include "ui/InvoicePrint.h"
#include <QCryptographicHash>
#include <QFileDialog>
#include <QHash>
#include <QInputDialog>
#include <QMessageBox>
#include <QObject>
#include <QPageSize>
#include <QPdfWriter>
#include <QTextDocument>
#include "core/GstExport.h"
#include "core/Money.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"

namespace {
QString renderQrGridHtml(const QString& payload, int cellPx = 5) {
    const QByteArray digest = QCryptographicHash::hash(payload.toUtf8(), QCryptographicHash::Sha256);
    QString qrHtml = "<table cellspacing='0' cellpadding='0' border='0'>";
    for (int r = 0; r < 13; ++r) {
        qrHtml += "<tr>";
        for (int c = 0; c < 13; ++c) {
            const bool finder = (r < 3 && c < 3) || (r < 3 && c >= 10) || (r >= 10 && c < 3);
            const bool bit = finder || ((uchar(digest[(r * 13 + c) % digest.size()]) >> ((r + c) % 8)) & 1);
            qrHtml += QString("<td width='%1' height='%1' bgcolor='%2'></td>").arg(cellPx).arg(bit ? "#000000" : "#ffffff");
        }
        qrHtml += "</tr>";
    }
    qrHtml += "</table>";
    return qrHtml;
}
} // namespace

void printTaxInvoicePdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v) {
    if (!session) return;
    const QString defaultName = QString("%1_%2.pdf").arg(v.type).arg(v.number);
    const QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Save Tax Invoice PDF"),
                                                      defaultName, QObject::tr("PDF (*.pdf)"));
    if (path.isEmpty()) return;

    const core::CompanyProfile seller = session->profile();
    QHash<QString, core::Ledger> ledgerById;
    for (const core::Ledger& l : session->ledgers().list()) ledgerById.insert(l.id, l);
    QHash<QString, core::StockItem> itemById;
    for (const core::StockItem& it : session->stockItems().list()) itemById.insert(it.id, it);
    QHash<QString, core::Unit> unitById;
    for (const core::Unit& u : session->units().list()) unitById.insert(u.id, u);

    const bool partyIsDr = (v.type == "Sales" || v.type == "DebitNote");
    core::Ledger party;
    core::Paise total = 0, cgst = 0, sgst = 0, igst = 0, roundOff = 0, otherCharges = 0;
    QVector<core::VoucherEntry> accountLines;

    for (const core::VoucherEntry& e : v.entries) {
        const core::Ledger l = ledgerById.value(e.ledgerId);
        const bool isPartyGrp = (l.groupId == "grp.debtors" || l.groupId == "grp.creditors" ||
                                 l.groupId == "grp.cash" || l.groupId == "grp.bank");
        if (e.isDebit == partyIsDr && isPartyGrp) {
            if (party.id.isEmpty()) party = l;
            total += e.amount;
            continue;
        }
        const core::Paise signedAmt = (e.isDebit == partyIsDr) ? -e.amount : e.amount;
        QString lc = l.name; lc.remove(' ');
        if (l.taxKind == "CGST" || lc.contains("CGST", Qt::CaseInsensitive)) cgst += signedAmt;
        else if (l.taxKind == "SGST" || lc.contains("SGST", Qt::CaseInsensitive)) sgst += signedAmt;
        else if (l.taxKind == "IGST" || lc.contains("IGST", Qt::CaseInsensitive)) igst += signedAmt;
        else if (lc.contains("round", Qt::CaseInsensitive)) roundOff += signedAmt;
        else if (!v.items.isEmpty() && (l.groupId == "grp.indirectexp" || l.groupId == "grp.indirectinc" ||
                                        l.groupId == "grp.directexp" || l.groupId == "grp.directinc")) {
            otherCharges += signedAmt;
        } else {
            accountLines.push_back(e);
        }
    }

    QString docTitle = QObject::tr("TAX INVOICE");
    if (v.type == "Purchase")   docTitle = QObject::tr("PURCHASE VOUCHER");
    if (v.type == "CreditNote") docTitle = QObject::tr("CREDIT NOTE");
    if (v.type == "DebitNote")  docTitle = QObject::tr("DEBIT NOTE");

    QString rowsHtml;
    if (!v.items.isEmpty()) {
        rowsHtml += "<tr><th>#</th><th>Item Description</th><th>HSN/SAC</th><th>Qty</th><th>Rate</th><th>GST %</th><th>Amount</th></tr>";
        int idx = 0;
        for (const core::InventoryEntry& ie : v.items) {
            const core::StockItem item = itemById.value(ie.itemId);
            const core::Unit u = unitById.value(item.unitId);
            rowsHtml += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td align='right'>%4</td>"
                                "<td align='right'>%5</td><td align='right'>%6%</td><td align='right'>%7</td></tr>")
                .arg(++idx)
                .arg(item.name.toHtmlEscaped(),
                     item.hsn.toHtmlEscaped(),
                     core::formatQty(ie.qtyMilli, u.decimals, u.symbol).toHtmlEscaped(),
                     core::formatRupees(ie.rate),
                     core::formatRatePercent(item.gstRateBp),
                     core::formatRupees(ie.amount));
        }
    } else {
        rowsHtml += "<tr><th>#</th><th colspan='5'>Particulars</th><th>Amount</th></tr>";
        int idx = 0;
        for (const core::VoucherEntry& e : accountLines) {
            const core::Ledger l = ledgerById.value(e.ledgerId);
            rowsHtml += QString("<tr><td>%1</td><td colspan='5'>%2</td><td align='right'>%3</td></tr>")
                .arg(++idx).arg(l.name.toHtmlEscaped(), core::formatRupees(e.amount));
        }
    }

    auto taxRow = [&](const QString& label, core::Paise amt) {
        return amt != 0 ? QString("<tr><td colspan='6' align='right'><b>%1</b></td><td align='right'>%2</td></tr>")
                              .arg(label, core::formatRupees(amt))
                        : QString();
    };

    QString irnBlock;
    if (!v.irn.isEmpty() || !v.ewbNo.isEmpty() || !v.vehicleNo.isEmpty()) {
        irnBlock += "<table width='100%' cellspacing='0' cellpadding='5' border='1' style='border-collapse:collapse; margin-bottom:8px; font-size:9pt;'>";
        if (!v.irn.isEmpty()) {
            const QString qrPayload = v.signedQrCode.isEmpty() ? v.irn : v.signedQrCode;
            const QString statusTag = v.einvStatus.isEmpty() ? QString() : QString(" &nbsp; <b>[%1]</b>").arg(v.einvStatus.toHtmlEscaped());
            irnBlock += QString("<tr><td><b>IRN:</b> %1%2<br/><b>Ack No.:</b> %3 &nbsp;&nbsp; <b>Ack Date:</b> %4</td>"
                                "<td width='74' align='center'>%5</td></tr>")
                .arg(v.irn.toHtmlEscaped(),
                     statusTag,
                     v.ackNo.isEmpty() ? "-" : v.ackNo.toHtmlEscaped(),
                     v.ackDate.isValid() ? v.ackDate.toString("dd-MMM-yyyy") : "-",
                     renderQrGridHtml(qrPayload, 5));
        }
        if (!v.ewbNo.isEmpty() || !v.vehicleNo.isEmpty()) {
            irnBlock += QString("<tr><td colspan='2'><b>e-Way Bill No.:</b> %1 &nbsp; <b>Valid Upto:</b> %2 &nbsp; <b>Vehicle No.:</b> %3 &nbsp; <b>Transporter:</b> %4 (%5 km)</td></tr>")
                .arg(v.ewbNo.isEmpty() ? "-" : v.ewbNo.toHtmlEscaped(),
                     v.ewbValidUpto.isValid() ? v.ewbValidUpto.toString("dd-MMM-yyyy") : "-",
                     v.vehicleNo.isEmpty() ? "-" : v.vehicleNo.toHtmlEscaped(),
                     v.transporter.isEmpty() ? "-" : v.transporter.toHtmlEscaped())
                .arg(v.distanceKm);
        }
        irnBlock += "</table>";
    }

    const QString sellerBlock = QString("<b>%1</b><br/>%2<b>GSTIN:</b> %3 &nbsp;&nbsp; <b>State:</b> %4")
        .arg(session->manifest().companyName.toHtmlEscaped(),
             seller.address.isEmpty() ? QString() : (seller.address.toHtmlEscaped() + "<br/>"),
             seller.gstin.isEmpty() ? QObject::tr("Unregistered") : seller.gstin.toHtmlEscaped(),
             seller.stateName.isEmpty() ? QString("-") : seller.stateName.toHtmlEscaped());

    const QString html = QString(
        "<div style='font-family:sans-serif; font-size:10pt;'>"
        "<h2 align='center' style='margin:0;'>%1</h2>"
        "<h3 align='center' style='margin:4px 0 8px 0; color:#2b679a;'>%2</h3>"
        "%3"
        "<table width='100%' cellspacing='0' cellpadding='6' border='1' style='border-collapse:collapse;'>"
        "<tr><td colspan='2'>%4</td></tr>"
        "<tr><td width='55%'><b>Buyer / Party:</b> %5<br/><b>GSTIN:</b> %6<br/><b>Place of Supply:</b> %7</td>"
        "<td><b>Voucher No.:</b> %8<br/><b>Date:</b> %9<br/><b>Ref No.:</b> %10<br/><b>Supply:</b> %11</td></tr>"
        "</table><br/>"
        "<table width='100%' cellspacing='0' cellpadding='6' border='1' style='border-collapse:collapse;'>"
        "%12%13%14%15%16%17"
        "<tr><td colspan='6' align='right'><b>Grand Total</b></td><td align='right'><b>%18</b></td></tr>"
        "</table><br/>"
        "<p><b>Amount Chargeable (in words):</b> %19</p>"
        "%20"
        "<p align='right' style='margin-top:30px;'><b>For %1</b><br/><br/>Authorised Signatory</p>"
        "</div>")
        .arg(session->manifest().companyName.toHtmlEscaped(),
             docTitle,
             irnBlock,
             sellerBlock,
             party.name.toHtmlEscaped(),
             party.gstin.isEmpty() ? QObject::tr("Unregistered") : party.gstin.toHtmlEscaped(),
             v.placeOfSupply.isEmpty() ? QString("-") : v.placeOfSupply.toHtmlEscaped(),
             QString::number(v.number),
             v.date.toString("dd-MMM-yyyy"),
             v.refNo.isEmpty() ? QString("-") : v.refNo.toHtmlEscaped(),
             v.supplyType == "Inter" ? QObject::tr("Inter-State (IGST)") : QObject::tr("Intra-State (CGST+SGST)"),
             rowsHtml,
             taxRow("CGST", cgst),
             taxRow("SGST", sgst),
             taxRow("IGST", igst),
             taxRow(QObject::tr("Other Charges"), otherCharges),
             taxRow(QObject::tr("Round Off"), roundOff),
             core::formatRupees(total),
             core::amountInWords(total),
             v.narration.isEmpty() ? QString() : QString("<p><b>Narration:</b> %1</p>").arg(v.narration.toHtmlEscaped()));

    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(96);
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&pdf);
    QMessageBox::information(parent, QObject::tr("Print Invoice"), QObject::tr("Saved PDF to:\n%1").arg(path));
}

void printEwayBillPdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v) {
    if (!session) return;
    const QString defName = QString("EWB_%1_%2.pdf").arg(v.type).arg(v.number);
    const QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Save e-Way Bill PDF"),
                                                      defName, QObject::tr("PDF (*.pdf)"));
    if (path.isEmpty()) return;

    const core::CompanyProfile seller = session->profile();
    QHash<QString, core::Ledger> ledgerById;
    for (const core::Ledger& l : session->ledgers().list()) ledgerById.insert(l.id, l);
    QHash<QString, core::StockItem> itemById;
    for (const core::StockItem& it : session->stockItems().list()) itemById.insert(it.id, it);
    QHash<QString, core::Unit> unitById;
    for (const core::Unit& u : session->units().list()) unitById.insert(u.id, u);

    const bool partyIsDr = (v.type == "Sales" || v.type == "DebitNote");
    core::Ledger party;
    core::Paise total = 0, taxable = 0, cgst = 0, sgst = 0, igst = 0;
    for (const core::VoucherEntry& e : v.entries) {
        const core::Ledger l = ledgerById.value(e.ledgerId);
        const bool isPartyGrp = (l.groupId == "grp.debtors" || l.groupId == "grp.creditors" ||
                                 l.groupId == "grp.cash" || l.groupId == "grp.bank");
        if (e.isDebit == partyIsDr && isPartyGrp) {
            if (party.id.isEmpty()) party = l;
            total += e.amount;
        } else {
            const core::Paise s = (e.isDebit == partyIsDr) ? -e.amount : e.amount;
            QString lc = l.name; lc.remove(' ');
            if (l.taxKind == "CGST" || lc.contains("CGST", Qt::CaseInsensitive)) cgst += s;
            else if (l.taxKind == "SGST" || lc.contains("SGST", Qt::CaseInsensitive)) sgst += s;
            else if (l.taxKind == "IGST" || lc.contains("IGST", Qt::CaseInsensitive)) igst += s;
            else taxable += s;
        }
    }

    const QString modeName = (v.transMode == "2") ? "Rail" : (v.transMode == "3") ? "Air" : (v.transMode == "4") ? "Ship" : "Road";
    const QString qrPayload = QString("%1/%2/%3").arg(
        v.ewbNo.isEmpty() ? QString("EWB-%1").arg(v.number) : v.ewbNo,
        seller.gstin.isEmpty() ? QStringLiteral("UNREG") : seller.gstin,
        (v.ewbDate.isValid() ? v.ewbDate : v.date).toString("dd-MM-yyyy"));

    QString itemsHtml = "<tr><th>HSN</th><th>Product Description</th><th>Qty</th><th>Taxable</th></tr>";
    for (const core::InventoryEntry& ie : v.items) {
        const core::StockItem sit = itemById.value(ie.itemId);
        const core::Unit u = unitById.value(sit.unitId);
        itemsHtml += QString("<tr><td>%1</td><td>%2</td><td align='right'>%3</td><td align='right'>%4</td></tr>")
            .arg(sit.hsn.isEmpty() ? "-" : sit.hsn.toHtmlEscaped(),
                 sit.name.toHtmlEscaped(),
                 core::formatQty(ie.qtyMilli, u.decimals, u.symbol).toHtmlEscaped(),
                 core::formatRupees(ie.amount));
    }

    const QString html = QString(
        "<div style='font-family:sans-serif; font-size:9.5pt;'>"
        "<table width='100%' cellspacing='0' cellpadding='6' border='1' style='border-collapse:collapse;'>"
        "<tr><td><h2 style='margin:0; color:#1f4e79;'>e-WAY BILL SLIP</h2>"
        "<b>EWB No.:</b> %1 &nbsp; <b>Status:</b> %2<br/>"
        "<b>Generated Date:</b> %3 &nbsp; <b>Valid Upto:</b> %4</td>"
        "<td width='80' align='center'>%5</td></tr></table><br/>"
        "<table width='100%' cellspacing='0' cellpadding='5' border='1' style='border-collapse:collapse;'>"
        "<tr><th colspan='2' align='left' bgcolor='#e8f2fc'>PART - A (Transaction & Parties)</th></tr>"
        "<tr><td width='50%'><b>From:</b> %6<br/><b>GSTIN:</b> %7<br/><b>Pincode:</b> %8</td>"
        "<td><b>To:</b> %9<br/><b>GSTIN:</b> %10<br/><b>Pincode / PoS:</b> %11</td></tr>"
        "<tr><td><b>Doc No.:</b> %12<br/><b>Doc Date:</b> %13</td>"
        "<td><b>Taxable Value:</b> %14<br/><b>Tax (CGST+SGST+IGST):</b> %15<br/><b>Total Invoice Value:</b> %16</td></tr>"
        "</table><br/>"
        "<table width='100%' cellspacing='0' cellpadding='5' border='1' style='border-collapse:collapse;'>%17</table><br/>"
        "<table width='100%' cellspacing='0' cellpadding='5' border='1' style='border-collapse:collapse;'>"
        "<tr><th colspan='4' align='left' bgcolor='#e8f2fc'>PART - B (Transport Details)</th></tr>"
        "<tr><th>Mode</th><th>Vehicle / Vessel No.</th><th>Transporter / ID</th><th>LR / Doc No. &amp; Distance</th></tr>"
        "<tr><td>%18 (%19)</td><td>%20</td><td>%21 / %22</td><td>%23 (%24 km)</td></tr>"
        "</table></div>")
        .arg(v.ewbNo.isEmpty() ? QObject::tr("Not Generated (Draft)") : v.ewbNo.toHtmlEscaped(),
             v.ewbStatus.isEmpty() ? QStringLiteral("Draft") : v.ewbStatus.toHtmlEscaped(),
             (v.ewbDate.isValid() ? v.ewbDate : v.date).toString("dd-MMM-yyyy"),
             v.ewbValidUpto.isValid() ? v.ewbValidUpto.toString("dd-MMM-yyyy") : QStringLiteral("-"),
             renderQrGridHtml(qrPayload, 5),
             session->manifest().companyName.toHtmlEscaped(),
             seller.gstin.isEmpty() ? QObject::tr("Unregistered") : seller.gstin.toHtmlEscaped(),
             v.fromPincode.isEmpty() ? seller.pincode : v.fromPincode,
             party.name.toHtmlEscaped(),
             party.gstin.isEmpty() ? QObject::tr("URP") : party.gstin.toHtmlEscaped(),
             v.toPincode.isEmpty() ? v.placeOfSupply : v.toPincode,
             v.refNo.isEmpty() ? QString::number(v.number) : v.refNo.toHtmlEscaped(),
             v.date.toString("dd-MMM-yyyy"),
             core::formatRupees(taxable),
             core::formatRupees(cgst + sgst + igst),
             core::formatRupees(total),
             itemsHtml,
             modeName,
             v.vehicleType == "O" ? QStringLiteral("ODC") : QStringLiteral("Regular"),
             v.vehicleNo.isEmpty() ? QStringLiteral("-") : v.vehicleNo.toHtmlEscaped(),
             v.transporter.isEmpty() ? QStringLiteral("-") : v.transporter.toHtmlEscaped(),
             v.transporterId.isEmpty() ? QStringLiteral("-") : v.transporterId.toHtmlEscaped(),
             v.transDocNo.isEmpty() ? QStringLiteral("-") : v.transDocNo.toHtmlEscaped())
        .arg(v.distanceKm);

    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(96);
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&pdf);
    QMessageBox::information(parent, QObject::tr("Print e-Way Bill"), QObject::tr("Saved e-Way Bill PDF to:\n%1").arg(path));
}

void printChequePdf(QWidget* parent, storage::CompanySession* session, const core::Voucher& v) {
    if (!session) return;
    QHash<QString, core::Ledger> ledgerById;
    for (const core::Ledger& l : session->ledgers().list()) ledgerById.insert(l.id, l);

    QString defaultPayee;
    core::Paise amt = 0;
    for (const core::VoucherEntry& e : v.entries) {
        const core::Ledger l = ledgerById.value(e.ledgerId);
        if (e.isDebit) {
            if (defaultPayee.isEmpty()) defaultPayee = l.name;
            amt += e.amount;
        }
    }
    bool ok = false;
    const QString payee = QInputDialog::getText(parent, QObject::tr("Cheque Printing"),
        QObject::tr("Payee Name (Favouring):"), QLineEdit::Normal, defaultPayee, &ok).trimmed();
    if (!ok || payee.isEmpty()) return;

    const QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Save Cheque Print PDF"),
        QString("Cheque_%1_%2.pdf").arg(v.type).arg(v.number), QObject::tr("PDF (*.pdf)"));
    if (path.isEmpty()) return;

    const QString dStr = v.date.toString("ddMMyyyy");
    QString dateBoxes;
    for (QChar ch : dStr) dateBoxes += QString("<td width='20' align='center' style='border:1px solid #444;'>%1</td>").arg(ch);

    const QString html = QString(
        "<div style='font-family:sans-serif; border:2px solid #2b679a; padding:18px; width:640px;'>"
        "<table width='100%'><tr>"
        "<td style='font-size:9pt; color:#2b679a;'><b>// A/C PAYEE ONLY //</b></td>"
        "<td align='right'><table><tr><td><b>Date:</b></td>%1</tr></table></td>"
        "</tr></table>"
        "<p style='margin-top:24px;'><b>Pay:</b> &nbsp; <span style='font-size:12pt; border-bottom:1px solid #666;'>%2</span></p>"
        "<p style='margin-top:14px;'><b>Rupees:</b> &nbsp; <span style='border-bottom:1px solid #666;'>%3</span></p>"
        "<table width='100%' style='margin-top:18px;'><tr>"
        "<td><b>Voucher:</b> %4 #%5</td>"
        "<td align='right'><span style='border:1px solid #222; padding:6px 14px; font-size:12pt;'><b>&#8377; %6/-</b></span></td>"
        "</tr></table>"
        "<p align='right' style='margin-top:34px;'><b>For %7</b><br/><br/>Authorised Signatory</p>"
        "</div>")
        .arg(dateBoxes,
             payee.toHtmlEscaped(),
             core::amountInWords(amt),
             v.type, QString::number(v.number),
             core::formatRupees(amt),
             session->manifest().companyName.toHtmlEscaped());

    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(96);
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&pdf);
    QMessageBox::information(parent, QObject::tr("Cheque Print"), QObject::tr("Saved Cheque PDF to:\n%1").arg(path));
}
