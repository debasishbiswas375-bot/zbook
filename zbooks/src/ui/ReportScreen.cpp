#include "ui/ReportScreen.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPageSize>
#include <QPdfWriter>
#include <QTableWidget>
#include <QTextDocument>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "core/Money.h"
#include "storage/CompanySession.h"

ReportScreen::ReportScreen(storage::CompanySession* session, QWidget* parent) : Screen(parent), m_session(session) {
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    m_subtitle = new QLabel;
    m_subtitle->setObjectName("reportSubtitle");
    m_subtitle->setAlignment(Qt::AlignCenter);
    l->addWidget(m_subtitle);

    m_table = new QTableWidget;
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->hide();
    l->addWidget(m_table, 1);
    m_table->viewport()->installEventFilter(this);

    connect(m_table, &QTableWidget::itemActivated, this, [this](QTableWidgetItem* it) {
        const QString t = it->data(Qt::UserRole).toString();
        if (!t.isEmpty()) drill(t);
    });
}

QList<ButtonSpec> ReportScreen::buttons() {
    QList<ButtonSpec> b = extraButtons();
    b.push_back(ButtonSpec{"F2", tr("Period"), QKeySequence("F2"), [this] { choosePeriod(); }});
    b.push_back(ButtonSpec{"Alt+E", tr("Export"), QKeySequence(), [this] { exportReport(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    b.push_back(ButtonSpec{"F12", tr("Configure"), QKeySequence("F12"), [this] { openConfigure(); }, true, true, false, true});
    return b;
}

void ReportScreen::onShown() {
    reload();
    applyReportConfig();
    fitSpacerRow();
    m_table->setFocus();
    if (m_table->rowCount() > 0 && !m_table->currentItem()) m_table->setCurrentCell(0, 0);
}

core::Books ReportScreen::loadBooks() {
    if (!m_session->periodFrom.isValid() || !m_session->periodTo.isValid()) {
        const int y = core::fyStartYear(QDate::currentDate());
        m_session->periodFrom = QDate(y, 4, 1);
        m_session->periodTo = QDate(y + 1, 3, 31);
    }
    m_subtitle->setText(QString("%1\n%2  to  %3")
        .arg(m_session->manifest().companyName, m_session->periodFrom.toString("d-MMM-yy"), m_session->periodTo.toString("d-MMM-yy")));
    return core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(),
                             m_session->periodFrom, m_session->periodTo,
                             &m_session->stockGroups(), &m_session->units(), &m_session->stockItems(),
                             &m_session->godowns(), &m_session->costCentres());
}

void ReportScreen::setHeaders(const QStringList& labels, const QVector<int>& stretchColumns) {
    m_spacerRow = -1;
    m_table->clear();
    m_table->setRowCount(0);
    m_table->setColumnCount(labels.size());
    m_table->setHorizontalHeaderLabels(labels);
    auto* h = m_table->horizontalHeader();
    h->setHighlightSections(false);
    for (int c = 0; c < labels.size(); ++c)
        h->setSectionResizeMode(c, stretchColumns.contains(c) ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
}

QTableWidgetItem* ReportScreen::put(int row, int col, const QString& text, bool bold, bool right, const QString& target) {
    auto* it = new QTableWidgetItem(text);
    if (bold) { QFont f = it->font(); f.setBold(true); it->setFont(f); }
    if (right) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (!target.isEmpty()) it->setData(Qt::UserRole, target);
    m_table->setItem(row, col, it);
    return it;
}

QString ReportScreen::amountText(core::Paise p) const { return p == 0 ? QString() : core::formatRupees(p); }

// ---------------------------------------------------------------- period (F2)
void ReportScreen::choosePeriod() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Change Period"));
    auto* form = new QFormLayout(&dlg);
    auto* from = new QLineEdit(m_session->periodFrom.toString("dd-MM-yyyy"));
    auto* to = new QLineEdit(m_session->periodTo.toString("dd-MM-yyyy"));
    form->addRow(tr("From"), from);
    form->addRow(tr("To"), to);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    from->selectAll();
    while (dlg.exec() == QDialog::Accepted) {
        QDate a, b;
        if (!core::parseVoucherDate(from->text(), m_session->periodFrom, &a) ||
            !core::parseVoucherDate(to->text(), m_session->periodTo, &b)) {
            QMessageBox::warning(this, tr("Change Period"), tr("Enter valid dates, e.g. 01-04-2026."));
            continue;
        }
        if (a > b) { QMessageBox::warning(this, tr("Change Period"), tr("The start date must not be after the end date.")); continue; }
        m_session->periodFrom = a;
        m_session->periodTo = b;
        reload();
        applyReportConfig();
        fitSpacerRow();
        m_table->setFocus();
        return;
    }
}

// ---------------------------------------------------------------- export (Alt+E)
void ReportScreen::exportReport() {
    QString filter;
    QString path = QFileDialog::getSaveFileName(this, tr("Export report"), title() + ".pdf",
                                                tr("PDF (*.pdf);;CSV for Excel (*.csv)"), &filter);
    if (path.isEmpty()) return;
    const bool wantCsv = path.endsWith(".csv", Qt::CaseInsensitive) ||
                         (!path.endsWith(".pdf", Qt::CaseInsensitive) && filter.startsWith("CSV"));
    if (wantCsv && !path.endsWith(".csv", Qt::CaseInsensitive)) path += ".csv";
    if (!wantCsv && !path.endsWith(".pdf", Qt::CaseInsensitive)) path += ".pdf";

    const int cols = m_table->columnCount(), rows = m_table->rowCount();
    auto cell = [&](int r, int c) { auto* it = m_table->item(r, c); return it ? it->text() : QString(); };
    const QString heading = title() + " - " + m_session->manifest().companyName;
    const QString period = m_session->periodFrom.toString("d-MMM-yyyy") + " to " + m_session->periodTo.toString("d-MMM-yyyy");

    if (wantCsv) {
        auto esc = [](QString s) { s.replace('"', "\"\""); return "\"" + s + "\""; };
        QByteArray out("\xEF\xBB\xBF");                       // UTF-8 BOM so Excel reads it correctly
        out += (esc(heading) + "\n" + esc(period) + "\n\n").toUtf8();
        QStringList head;
        for (int c = 0; c < cols; ++c) head << esc(m_table->horizontalHeaderItem(c)->text());
        out += (head.join(",") + "\n").toUtf8();
        for (int r = 0; r < rows; ++r) {
            QStringList line;
            for (int c = 0; c < cols; ++c) line << esc(cell(r, c));
            out += (line.join(",") + "\n").toUtf8();
        }
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size()) {
            QMessageBox::warning(this, tr("Export"), tr("Could not write the file."));
            return;
        }
    } else {
        QString html = "<h2>" + heading.toHtmlEscaped() + "</h2><p>" + period.toHtmlEscaped() +
                       "</p><table border='1' cellspacing='0' cellpadding='4' width='100%'><tr>";
        for (int c = 0; c < cols; ++c) html += "<th bgcolor='#dfe9ee'>" + m_table->horizontalHeaderItem(c)->text().toHtmlEscaped() + "</th>";
        html += "</tr>";
        for (int r = 0; r < rows; ++r) {
            html += "<tr>";
            for (int c = 0; c < cols; ++c) {
                auto* it = m_table->item(r, c);
                const bool bold = it && it->font().bold();
                const bool right = it && (it->textAlignment() & Qt::AlignRight);
                QString t = cell(r, c).toHtmlEscaped();
                if (t.isEmpty()) t = "&nbsp;";
                if (bold) t = "<b>" + t + "</b>";
                html += QString("<td align='%1'>%2</td>").arg(right ? "right" : "left", t);
            }
            html += "</tr>";
        }
        html += "</table>";
        QTextDocument doc;
        doc.setHtml(html);
        QPdfWriter pdf(path);
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
        doc.print(&pdf);
    }
    QMessageBox::information(this, tr("Export"), tr("Saved: %1").arg(path));
}

void ReportScreen::openConfigure() {
    core::CompanyProfile prof = m_session->profile();
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Configuration (F12)"));
    dlg.setMinimumWidth(420);
    auto* form = new QFormLayout(&dlg);
    auto mkYN = [](bool v) {
        auto* cb = new QComboBox;
        cb->addItems({QObject::tr("Yes"), QObject::tr("No")});
        cb->setCurrentIndex(v ? 0 : 1);
        return cb;
    };
    auto* cOpen  = mkYN(prof.repShowOpening);
    auto* cTxns  = mkYN(prof.repShowTxns);
    auto* cClose = mkYN(prof.repShowClosing);
    auto* cZero  = mkYN(prof.repShowZero);
    auto* scale  = new QComboBox;
    scale->addItems({tr("Default (Actuals)"), tr("Thousands"), tr("Lakhs")});
    scale->setCurrentIndex(qBound(0, prof.repScale, 2));

    form->addRow(tr("Show Opening Balances"),            cOpen);
    form->addRow(tr("Show Transactions (Debit / Credit)"), cTxns);
    form->addRow(tr("Show Closing Balances"),            cClose);
    form->addRow(tr("Include Zero Balance Rows"),        cZero);
    form->addRow(tr("Scale Factor for Values"),          scale);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    prof.repShowOpening = (cOpen->currentIndex() == 0);
    prof.repShowTxns    = (cTxns->currentIndex() == 0);
    prof.repShowClosing = (cClose->currentIndex() == 0);
    prof.repShowZero    = (cZero->currentIndex() == 0);
    prof.repScale       = scale->currentIndex();
    QString err;
    m_session->saveProfile(prof, &err);
    reload();
    applyReportConfig();
    fitSpacerRow();
}

void ReportScreen::applyReportConfig() {
    const core::CompanyProfile prof = m_session->profile();
    for (int c = 0; c < m_table->columnCount(); ++c) {
        auto* hi = m_table->horizontalHeaderItem(c);
        if (!hi) continue;
        const QString h = hi->text().toLower();
        bool hideCol = false;
        if (!prof.repShowOpening && h.contains("opening")) hideCol = true;
        if (!prof.repShowTxns    && (h == "debit" || h == "credit" || h.contains("inwards") || h.contains("outwards"))) hideCol = true;
        if (!prof.repShowClosing && h.contains("closing")) hideCol = true;
        m_table->setColumnHidden(c, hideCol);
    }
    if (!prof.repShowZero && m_table->rowCount() > 1) {
        for (int r = 0; r < m_table->rowCount(); ++r) {
            bool anyNum = false;
            for (int c = 1; c < m_table->columnCount(); ++c) {
                if (m_table->isColumnHidden(c)) continue;
                auto* it = m_table->item(r, c);
                if (it && !it->text().trimmed().isEmpty() && it->text().trimmed() != "0.00") { anyNum = true; break; }
            }
            auto* first = m_table->item(r, 0);
            const bool keep = anyNum || (first && (first->font().bold() || first->data(Qt::UserRole).toString().startsWith("month:")));
            m_table->setRowHidden(r, !keep && r != m_spacerRow);
        }
    } else {
        for (int r = 0; r < m_table->rowCount(); ++r) m_table->setRowHidden(r, false);
    }
}

void ReportScreen::setSpacerRow(int row) {
    m_spacerRow = row;
    for (int c = 0; c < m_table->columnCount(); ++c) {
        auto* it = new QTableWidgetItem;
        it->setFlags(Qt::NoItemFlags);
        m_table->setItem(row, c, it);
    }
}

void ReportScreen::fitSpacerRow() {
    if (m_spacerRow < 0 || m_spacerRow >= m_table->rowCount()) return;
    int used = 0;
    for (int r = 0; r < m_table->rowCount(); ++r)
        if (r != m_spacerRow && !m_table->isRowHidden(r)) used += m_table->rowHeight(r);
    // A height of 0 is clamped by Qt to the minimum section size, which is fine when the report is already long.
    m_table->setRowHeight(m_spacerRow, qMax(0, m_table->viewport()->height() - used));
}

bool ReportScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_table->viewport() && ev->type() == QEvent::Resize) fitSpacerRow();
    return Screen::eventFilter(obj, ev);
}
