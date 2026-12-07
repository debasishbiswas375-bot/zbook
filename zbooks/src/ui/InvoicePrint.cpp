#include "ui/InvoicePrint.h"
#include <QFileDialog>
#include <QHash>
#include <QMessageBox>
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

    const QString html = QString(
        "<div style='font-family:sans-serif; font-size:10pt;'>"
        "<h2 align='center' style='margin:0;'>%1</h2>"
        "<h3 align='center' style='margin:4px 0 12px 0; color:#234e70;'>%2</h3>"
        "<table width='100%' cellspacing='0' cellpadding='6' border='1' style='border-collapse:collapse;'>"
        "<tr><td width='55%'><b>Party:</b> %3<br/><b>GSTIN:</b> %4<br/><b>Ref No.:</b> %5</td>"
        "<td><b>Voucher No.:</b> %6<br/><b>Date:</b> %7<br/><b>Supply:</b> %8</td></tr>"
        "</table><br/>"
        "<table width='100%' cellspacing='0' cellpadding='6' border='1' style='border-collapse:collapse;'>"
        "%9%10%11%12"
        "<tr><td colspan='6' align='right'><b>Grand Total</b></td><td align='right'><b>%13</b></td></tr>"
        "</table><br/>"
        "<p><b>Amount Chargeable (in words):</b> %14</p>"
        "%15"
        "<p align='right' style='margin-top:36px;'><b>For %1</b><br/><br/>Authorised Signatory</p>"
        "</div>")
        .arg(session->manifest().companyName.toHtmlEscaped(),
             docTitle,
             party.name.toHtmlEscaped(),
             party.gstin.isEmpty() ? QObject::tr("Unregistered") : party.gstin.toHtmlEscaped(),
             v.refNo.isEmpty() ? QString("-") : v.refNo.toHtmlEscaped(),
             QString::number(v.number),
             v.date.toString("dd-MMM-yyyy"),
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
