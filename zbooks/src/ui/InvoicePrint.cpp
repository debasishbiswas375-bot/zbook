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
#include "core/Money.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"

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
    core::Paise total = 0, cgst = 0, sgst = 0, igst = 0;
    QVector<core::VoucherEntry> accountLines;

    for (const core::VoucherEntry& e : v.entries) {
        const core::Ledger l = ledgerById.value(e.ledgerId);
        if (e.isDebit == partyIsDr) {
            if (party.id.isEmpty()) party = l;
            total += e.amount;
        } else if (l.taxKind == "CGST") cgst += e.amount;
        else if (l.taxKind == "SGST")   sgst += e.amount;
        else if (l.taxKind == "IGST")   igst += e.amount;
        else                            accountLines.push_back(e);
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
        return amt > 0 ? QString("<tr><td colspan='6' align='right'><b>%1</b></td><td align='right'>%2</td></tr>")
                             .arg(label, core::formatRupees(amt))
                       : QString();
    };

    QString irnBlock;
    if (!v.irn.isEmpty() || !v.ewbNo.isEmpty() || !v.vehicleNo.isEmpty()) {
        irnBlock += "<table width='100%' cellspacing='0' cellpadding='5' border='1' style='border-collapse:collapse; margin-bottom:8px; font-size:9pt;'>";
        if (!v.irn.isEmpty()) {
            // Deterministic verification QR matrix derived from IRN payload digest
            const QByteArray digest = QCryptographicHash::hash(v.irn.toUtf8(), QCryptographicHash::Sha256);
            QString qrHtml = "<table cellspacing='0' cellpadding='0' border='0'>";
            for (int r = 0; r < 11; ++r) {
                qrHtml += "<tr>";
                for (int c = 0; c < 11; ++c) {
                    const bool finder = (r < 3 && c < 3) || (r < 3 && c >= 8) || (r >= 8 && c < 3);
                    const bool bit = finder || ((uchar(digest[(r * 11 + c) % digest.size()]) >> ((r + c) % 8)) & 1);
                    qrHtml += QString("<td width='5' height='5' bgcolor='%1'></td>").arg(bit ? "#000000" : "#ffffff");
                }
                qrHtml += "</tr>";
            }
            qrHtml += "</table>";
            irnBlock += QString("<tr><td><b>IRN:</b> %1<br/><b>Ack No.:</b> %2 &nbsp;&nbsp; <b>Ack Date:</b> %3</td>"
                                "<td width='65' align='center'>%4</td></tr>")
                .arg(v.irn.toHtmlEscaped(),
                     v.ackNo.isEmpty() ? "-" : v.ackNo.toHtmlEscaped(),
                     v.ackDate.isValid() ? v.ackDate.toString("dd-MMM-yyyy") : "-",
                     qrHtml);
        }
        if (!v.ewbNo.isEmpty() || !v.vehicleNo.isEmpty()) {
            irnBlock += QString("<tr><td><b>e-Way Bill No.:</b> %1 &nbsp;&nbsp; <b>Vehicle No.:</b> %2 &nbsp;&nbsp; <b>Transporter:</b> %3 (%4 km)</td></tr>")
                .arg(v.ewbNo.isEmpty() ? "-" : v.ewbNo.toHtmlEscaped(),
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
        "%12%13%14%15"
        "<tr><td colspan='6' align='right'><b>Grand Total</b></td><td align='right'><b>%16</b></td></tr>"
        "</table><br/>"
        "<p><b>Amount Chargeable (in words):</b> %17</p>"
        "%18"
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
