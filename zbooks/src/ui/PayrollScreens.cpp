#include "ui/PayrollScreens.h"
#include <QDate>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPageSize>
#include <QPdfWriter>
#include <QPushButton>
#include <QTableWidget>
#include <QTextDocument>
#include <QVBoxLayout>
#include "core/Money.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"
#include "ui/EnterAsTab.h"
#include "ui/VoucherScreen.h"

namespace {
core::Paise calcProfTax(core::Paise grossMonthly) {
    // Standard Indian slab approximation (WB/MH style)
    if (grossMonthly <= 1000000) return 0;
    if (grossMonthly <= 1500000) return 11000;
    if (grossMonthly <= 2500000) return 13000;
    if (grossMonthly <= 4000000) return 15000;
    return 20000;
}
} // namespace

// ================================================================ EmployeeScreen
EmployeeScreen::EmployeeScreen(storage::CompanySession* session, const core::Employee* existing, QWidget* parent)
    : Screen(parent), m_session(session), m_editing(existing != nullptr) {
    if (existing) m_editId = existing->id;
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 24, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("formBox");
    box->setFixedWidth(540);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 12);
    auto* hdr = new QLabel(title());
    hdr->setObjectName("gatewayHeader");
    hdr->setAlignment(Qt::AlignCenter);
    v->addWidget(hdr);

    auto* form = new QFormLayout;
    form->setContentsMargins(20, 14, 20, 6);
    form->setVerticalSpacing(8);
    m_name = new QLineEdit;
    m_desig = new QLineEdit;
    m_dept = new QLineEdit;
    m_basic = new QLineEdit; m_basic->setAlignment(Qt::AlignRight); m_basic->setPlaceholderText("0.00");
    m_pan = new QLineEdit;   m_pan->setPlaceholderText("AAAAA9999A");
    m_uan = new QLineEdit;
    m_bank = new QLineEdit;

    form->addRow(tr("Employee Name"), m_name);
    form->addRow(tr("Designation"), m_desig);
    form->addRow(tr("Department"), m_dept);
    form->addRow(tr("Monthly Basic Salary"), m_basic);
    form->addRow(tr("PAN"), m_pan);
    form->addRow(tr("PF UAN"), m_uan);
    form->addRow(tr("Bank A/c No."), m_bank);
    v->addLayout(form);

    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    if (existing) {
        m_name->setText(existing->name);
        m_desig->setText(existing->designation);
        m_dept->setText(existing->department);
        if (existing->basicMonthly > 0) m_basic->setText(core::formatRupees(existing->basicMonthly));
        m_pan->setText(existing->pan);
        m_uan->setText(existing->uan);
        m_bank->setText(existing->bankAccount);
    }

    auto* flow = new EnterAsTab(m_bank, [this] { accept(); }, this);
    for (QWidget* w : {static_cast<QWidget*>(m_name), static_cast<QWidget*>(m_desig),
                       static_cast<QWidget*>(m_dept), static_cast<QWidget*>(m_basic),
                       static_cast<QWidget*>(m_pan), static_cast<QWidget*>(m_uan),
                       static_cast<QWidget*>(m_bank)}) {
        w->installEventFilter(flow);
    }
}

QList<ButtonSpec> EmployeeScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing) b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { remove(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}

void EmployeeScreen::onShown() { m_name->setFocus(); }

void EmployeeScreen::accept() {
    core::Paise basic = 0;
    if (!m_basic->text().trimmed().isEmpty() && !core::parseRupees(m_basic->text(), &basic)) {
        QMessageBox::warning(this, title(), tr("Enter a valid monthly basic salary."));
        m_basic->setFocus();
        return;
    }
    core::Employee em{m_editId, m_name->text().trimmed(), m_desig->text().trimmed(), m_dept->text().trimmed(),
                      basic, m_pan->text().trimmed().toUpper(), m_uan->text().trimmed(), m_bank->text().trimmed()};
    QString err;
    if (!m_session->employees().save(em, &err)) {
        QMessageBox::warning(this, title(), err);
        m_name->setFocus();
        return;
    }
    if (m_editing) { emit closeRequested(); return; }
    m_name->clear(); m_desig->clear(); m_dept->clear(); m_basic->clear(); m_pan->clear(); m_uan->clear(); m_bank->clear();
    m_name->setFocus();
}

void EmployeeScreen::remove() {
    if (!m_editing) return;
    if (QMessageBox::question(this, title(), tr("Delete this employee?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString err;
    if (!m_session->employees().remove(m_editId, &err)) { QMessageBox::warning(this, title(), err); return; }
    emit closeRequested();
}

// ================================================================ EmployeeListScreen
EmployeeListScreen::EmployeeListScreen(storage::CompanySession* session, QWidget* parent)
    : Screen(parent), m_session(session) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 24, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(560);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    auto* hdr = new QLabel(tr("List of Employees"));
    hdr->setObjectName("gatewayHeader");
    hdr->setAlignment(Qt::AlignCenter);
    v->addWidget(hdr);

    auto* fw = new QWidget;
    auto* fl = new QVBoxLayout(fw);
    fl->setContentsMargins(10, 8, 10, 8);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Type employee or department to filter..."));
    m_filter->installEventFilter(this);
    fl->addWidget(m_filter);
    v->addWidget(fw);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setMinimumHeight(380);
    v->addWidget(m_list);
    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_filter, &QLineEdit::textChanged, this, &EmployeeListScreen::applyFilter);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { openCurrent(); });
}

QList<ButtonSpec> EmployeeListScreen::buttons() {
    return {
        ButtonSpec{"Alt+C", tr("Create"), QKeySequence("Alt+C"), [this] { emit openScreen(new EmployeeScreen(m_session)); }},
        ButtonSpec{"Esc",   tr("Quit"),   QKeySequence(),       [this] { emit closeRequested(); }},
    };
}

void EmployeeListScreen::onShown() {
    m_all = m_session->employees().list();
    applyFilter(m_filter->text());
    m_filter->setFocus();
}

void EmployeeListScreen::applyFilter(const QString& text) {
    const QString q = text.trimmed();
    m_visible.clear();
    m_list->clear();
    for (const core::Employee& e : m_all) {
        if (!q.isEmpty() && !e.name.contains(q, Qt::CaseInsensitive) && !e.department.contains(q, Qt::CaseInsensitive)) continue;
        m_visible.push_back(e);
        m_list->addItem(QString("%1   (%2)   —   Basic: %3").arg(e.name, e.designation, core::formatRupees(e.basicMonthly)));
    }
    if (m_list->count() > 0) m_list->setCurrentRow(0);
}

void EmployeeListScreen::openCurrent() {
    const int i = m_list->currentRow();
    if (i >= 0 && i < m_visible.size()) emit openScreen(new EmployeeScreen(m_session, &m_visible[i]));
}

bool EmployeeListScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_filter && ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(ev);
        if (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) {
            if (m_list->count() > 0) m_list->setCurrentRow(qBound(0, m_list->currentRow() + (ke->key() == Qt::Key_Down ? 1 : -1), m_list->count() - 1));
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) { openCurrent(); return true; }
    }
    return Screen::eventFilter(obj, ev);
}

// ================================================================ PaySheetScreen
PaySheetScreen::PaySheetScreen(storage::CompanySession* session, QWidget* parent) : Screen(parent), m_session(session) {
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);

    auto* top = new QWidget;
    top->setObjectName("reportSubtitle");
    auto* th = new QHBoxLayout(top);
    th->setContentsMargins(14, 6, 14, 6);
    th->addWidget(new QLabel(tr("Pay Month (YYYY-MM):")));
    m_monthEdit = new QLineEdit(QDate::currentDate().toString("yyyy-MM"));
    m_monthEdit->setFixedWidth(100);
    auto* loadBtn = new QPushButton(tr("Load Month"));
    th->addWidget(m_monthEdit);
    th->addWidget(loadBtn);
    th->addStretch(1);
    th->addWidget(new QLabel(tr("Edit Days Worked / Allowances / TDS, then press Ctrl+A to save")));
    l->addWidget(top);

    m_table = new QTableWidget;
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->verticalHeader()->hide();
    l->addWidget(m_table, 1);

    m_summary = new QLabel;
    m_summary->setObjectName("reportSubtitle");
    m_summary->setContentsMargins(14, 8, 14, 8);
    l->addWidget(m_summary);

    connect(loadBtn, &QPushButton::clicked, this, &PaySheetScreen::reload);
    connect(m_table, &QTableWidget::cellChanged, this, [this](int r, int c) {
        if (c == 2 || c == 3 || c == 6 || c == 9) recalcRow(r);
    });
}

QList<ButtonSpec> PaySheetScreen::buttons() {
    return {
        ButtonSpec{"Ctrl+A", tr("Save Pay Sheet"), QKeySequence("Ctrl+A"), [this] { saveAll(); }},
        ButtonSpec{"F5",     tr("Post Payment"),   QKeySequence("F5"),     [this] { postPaymentVoucher(); }},
        ButtonSpec{"Alt+P",  tr("Print Payslip"),  QKeySequence("Alt+P"),  [this] { printSelectedPayslip(); }},
        ButtonSpec{"Alt+C",  tr("Add Employee"),   QKeySequence("Alt+C"),  [this] { emit openScreen(new EmployeeScreen(m_session)); }},
        ButtonSpec{"Esc",    tr("Quit"),           QKeySequence(),         [this] { emit closeRequested(); }},
    };
}

void PaySheetScreen::onShown() {
    reload();
    m_table->setFocus();
}

void PaySheetScreen::reload() {
    m_table->blockSignals(true);
    m_employees = m_session->employees().list();
    const QString ym = m_monthEdit->text().trimmed();
    const QDate fyDate = QDate::fromString(ym + "-01", Qt::ISODate);
    const QVector<core::Payslip> saved = fyDate.isValid() ? m_session->listPayslips(fyDate, ym) : QVector<core::Payslip>{};
    QHash<QString, core::Payslip> savedByEmp;
    for (const core::Payslip& s : saved) savedByEmp.insert(s.employeeId, s);

    m_table->clear();
    m_table->setColumnCount(11);
    m_table->setHorizontalHeaderLabels({tr("Employee"), tr("Designation"), tr("Days Worked"), tr("Total Days"),
                                        tr("Basic Earned"), tr("HRA (40%)"), tr("Allowances"),
                                        tr("PF (12%)"), tr("Prof. Tax"), tr("TDS"), tr("Net Pay")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 11; ++c) m_table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

    m_table->setRowCount(m_employees.size());
    const int daysInMon = fyDate.isValid() ? fyDate.daysInMonth() : 30;
    for (int i = 0; i < m_employees.size(); ++i) {
        const core::Employee& e = m_employees[i];
        const bool has = savedByEmp.contains(e.id);
        const core::Payslip s = savedByEmp.value(e.id);
        const int dw = has ? s.daysWorked : daysInMon;
        const int td = has ? s.totalDays : daysInMon;
        const core::Paise basic = has ? s.basicEarned : core::divRoundHalfUp(e.basicMonthly * dw, qMax(1, td));
        const core::Paise hra = has ? s.hra : core::divRoundHalfUp(basic * 40, 100);
        const core::Paise allow = has ? s.allowances : 0;
        const core::Paise pf = has ? s.pfDeducted : core::divRoundHalfUp(basic * 12, 100);
        const core::Paise pt = has ? s.ptDeducted : calcProfTax(basic + hra + allow);
        const core::Paise tds = has ? s.tdsDeducted : 0;
        const core::Paise net = basic + hra + allow - pf - pt - tds;

        auto mk = [&](const QString& txt, bool editable, bool right) {
            auto* it = new QTableWidgetItem(txt);
            if (!editable) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            if (right) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            return it;
        };
        m_table->setItem(i, 0, mk(e.name, false, false));
        m_table->setItem(i, 1, mk(e.designation, false, false));
        m_table->setItem(i, 2, mk(QString::number(dw), true, true));
        m_table->setItem(i, 3, mk(QString::number(td), true, true));
        m_table->setItem(i, 4, mk(core::formatRupees(basic), false, true));
        m_table->setItem(i, 5, mk(core::formatRupees(hra), false, true));
        m_table->setItem(i, 6, mk(core::formatRupees(allow), true, true));
        m_table->setItem(i, 7, mk(core::formatRupees(pf), false, true));
        m_table->setItem(i, 8, mk(core::formatRupees(pt), false, true));
        m_table->setItem(i, 9, mk(core::formatRupees(tds), true, true));
        m_table->setItem(i, 10, mk(core::formatRupees(net), false, true));
    }
    m_table->blockSignals(false);

    core::Paise totalNet = 0;
    for (int i = 0; i < m_table->rowCount(); ++i) {
        core::Paise p = 0;
        if (core::parseRupees(m_table->item(i, 10)->text(), &p)) totalNet += p;
    }
    m_summary->setText(tr("Employees: %1     |     Total Net Payable (%2): %3")
        .arg(m_employees.size()).arg(ym, core::formatRupees(totalNet)));
}

void PaySheetScreen::recalcRow(int r) {
    if (r < 0 || r >= m_employees.size()) return;
    m_table->blockSignals(true);
    const int dw = qMax(0, m_table->item(r, 2)->text().toInt());
    const int td = qMax(1, m_table->item(r, 3)->text().toInt());
    const core::Paise basic = core::divRoundHalfUp(m_employees[r].basicMonthly * dw, td);
    const core::Paise hra = core::divRoundHalfUp(basic * 40, 100);
    core::Paise allow = 0, tds = 0;
    core::parseRupees(m_table->item(r, 6)->text(), &allow);
    core::parseRupees(m_table->item(r, 9)->text(), &tds);
    const core::Paise pf = core::divRoundHalfUp(basic * 12, 100);
    const core::Paise pt = calcProfTax(basic + hra + allow);
    const core::Paise net = basic + hra + allow - pf - pt - tds;
    m_table->item(r, 4)->setText(core::formatRupees(basic));
    m_table->item(r, 5)->setText(core::formatRupees(hra));
    m_table->item(r, 7)->setText(core::formatRupees(pf));
    m_table->item(r, 8)->setText(core::formatRupees(pt));
    m_table->item(r, 10)->setText(core::formatRupees(net));
    m_table->blockSignals(false);
}

void PaySheetScreen::saveAll() {
    const QString ym = m_monthEdit->text().trimmed();
    const QDate fyDate = QDate::fromString(ym + "-01", Qt::ISODate);
    if (!fyDate.isValid()) { QMessageBox::warning(this, title(), tr("Enter month as YYYY-MM.")); return; }

    for (int i = 0; i < m_employees.size(); ++i) {
        core::Payslip s;
        s.employeeId = m_employees[i].id;
        s.monthYYYYMM = ym;
        s.daysWorked = m_table->item(i, 2)->text().toInt();
        s.totalDays = qMax(1, m_table->item(i, 3)->text().toInt());
        core::parseRupees(m_table->item(i, 4)->text(), &s.basicEarned);
        core::parseRupees(m_table->item(i, 5)->text(), &s.hra);
        core::parseRupees(m_table->item(i, 6)->text(), &s.allowances);
        core::parseRupees(m_table->item(i, 7)->text(), &s.pfDeducted);
        core::parseRupees(m_table->item(i, 8)->text(), &s.ptDeducted);
        core::parseRupees(m_table->item(i, 9)->text(), &s.tdsDeducted);
        QString err;
        if (!m_session->savePayslip(fyDate, s, &err)) { QMessageBox::warning(this, title(), err); return; }
    }
    reload();
    QMessageBox::information(this, title(), tr("Pay Sheet saved for %1.").arg(ym));
}

void PaySheetScreen::postPaymentVoucher() {
    emit openScreen(new VoucherScreen(m_session, QStringLiteral("Payment")));
}

void PaySheetScreen::printSelectedPayslip() {
    const int r = m_table->currentRow();
    if (r < 0 || r >= m_employees.size()) { QMessageBox::information(this, title(), tr("Select an employee row first.")); return; }
    const core::Employee& e = m_employees[r];
    const QString ym = m_monthEdit->text().trimmed();
    const QString path = QFileDialog::getSaveFileName(this, tr("Save Payslip PDF"),
        QString("Payslip_%1_%2.pdf").arg(e.name, ym), tr("PDF (*.pdf)"));
    if (path.isEmpty()) return;

    const QString html = QString(
        "<div style='font-family:sans-serif;'>"
        "<h2 align='center'>%1</h2>"
        "<h3 align='center'>PAYSLIP FOR %2</h3>"
        "<table width='100%' cellpadding='5' border='1' style='border-collapse:collapse;'>"
        "<tr><td><b>Employee:</b> %3</td><td><b>Designation:</b> %4</td></tr>"
        "<tr><td><b>Department:</b> %5</td><td><b>PAN / UAN:</b> %6 / %7</td></tr>"
        "<tr><td><b>Days Worked:</b> %8 / %9</td><td><b>Bank A/c:</b> %10</td></tr>"
        "</table><br/>"
        "<table width='100%' cellpadding='5' border='1' style='border-collapse:collapse;'>"
        "<tr><th>Earnings</th><th>Amount</th><th>Deductions</th><th>Amount</th></tr>"
        "<tr><td>Basic Earned</td><td align='right'>%11</td><td>PF (12%)</td><td align='right'>%14</td></tr>"
        "<tr><td>HRA</td><td align='right'>%12</td><td>Prof. Tax</td><td align='right'>%15</td></tr>"
        "<tr><td>Allowances</td><td align='right'>%13</td><td>TDS</td><td align='right'>%16</td></tr>"
        "<tr><td colspan='3' align='right'><b>Net Pay</b></td><td align='right'><b>%17</b></td></tr>"
        "</table></div>")
        .arg(m_session->manifest().companyName.toHtmlEscaped(), ym,
             e.name.toHtmlEscaped(), e.designation.toHtmlEscaped(), e.department.toHtmlEscaped(),
             e.pan, e.uan, m_table->item(r, 2)->text(), m_table->item(r, 3)->text(), e.bankAccount,
             m_table->item(r, 4)->text(), m_table->item(r, 5)->text(), m_table->item(r, 6)->text(),
             m_table->item(r, 7)->text(), m_table->item(r, 8)->text(), m_table->item(r, 9)->text(),
             m_table->item(r, 10)->text());

    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(96);
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&pdf);
    QMessageBox::information(this, title(), tr("Payslip saved to:\n%1").arg(path));
}
