#include "ui/CreateLedgerScreen.h"
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QUuid>
#include <QVBoxLayout>
#include "core/GroupTree.h"
#include "core/Money.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"
#include "ui/EnterAsTab.h"

CreateLedgerScreen::CreateLedgerScreen(storage::CompanySession* session, const core::Ledger* existing, QWidget* parent)
    : Screen(parent), m_session(session) {
    m_editing = existing != nullptr;
    if (existing) m_editId = existing->id;
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 30, 0, 0);

    auto* box = new QFrame;
    box->setObjectName("formBox");
    box->setFixedWidth(520);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 12);
    v->setSpacing(0);

    auto* header = new QLabel(m_editing ? tr("Ledger Alteration") : tr("Ledger Creation"));
    header->setObjectName("gatewayHeader");
    header->setAlignment(Qt::AlignCenter);
    v->addWidget(header);

    auto* form = new QFormLayout;
    form->setContentsMargins(20, 16, 20, 4);
    form->setVerticalSpacing(10);
    m_name = new QLineEdit;
    m_group = new QComboBox;
    m_opening = new QLineEdit;
    m_opening->setPlaceholderText("0.00");
    m_opening->setAlignment(Qt::AlignRight);
    m_drcr = new QComboBox;
    m_drcr->addItems({tr("Dr"), tr("Cr")});
    m_form = form;
    m_rate = new QLineEdit;
    m_rate->setPlaceholderText(tr("e.g. 18"));
    m_taxKind = new QComboBox;
    m_taxKind->addItems({tr("(none)"), "CGST", "SGST", "IGST", "TDS"});
    m_taxDir = new QComboBox;
    m_taxDir->addItems({tr("Output"), tr("Input")});
    m_section = new QLineEdit;
    m_section->setPlaceholderText(tr("e.g. 194C"));
    m_gstin = new QLineEdit;
    m_gstin->setPlaceholderText(tr("15-character GSTIN"));
    m_pan = new QLineEdit;
    m_pan->setPlaceholderText(tr("AAAAA9999A"));
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Under"), m_group);
    form->addRow(tr("Tax type"), m_taxKind);          // only shown for Duties & Taxes
    form->addRow(tr("Output / Input"), m_taxDir);
    form->addRow(tr("TDS section"), m_section);
    form->addRow(tr("Rate %"), m_rate);               // GST rate on Sales/Purchase ledgers, TDS rate on TDS ledgers
    form->addRow(tr("GSTIN"), m_gstin);               // only shown for Sundry Debtors / Creditors
    form->addRow(tr("PAN"), m_pan);
    form->addRow(tr("Opening Balance"), m_opening);
    form->addRow(tr("Dr / Cr"), m_drcr);
    v->addLayout(form);

    for (const core::Group& g : core::orderedGroups(m_session->groups().list()))
        m_group->addItem(g.name, g.id);

    connect(m_group, &QComboBox::currentIndexChanged, this, [this] { updateTaxFields(); });
    connect(m_taxKind, &QComboBox::currentIndexChanged, this, [this] { updateTaxFields(); });
    if (existing) {
        m_name->setText(existing->name);
        if (existing->gstRateBp > 0) m_rate->setText(core::formatRatePercent(existing->gstRateBp));
        m_taxKind->setCurrentIndex(qMax(0, m_taxKind->findText(existing->taxKind)));
        m_taxDir->setCurrentIndex(existing->taxDir == "Input" ? 1 : 0);
        m_section->setText(existing->taxSection);
        m_gstin->setText(existing->gstin);
        m_pan->setText(existing->pan);
        const int gi = m_group->findData(existing->groupId);
        if (gi >= 0) m_group->setCurrentIndex(gi);
        if (existing->openingBalance != 0) m_opening->setText(core::formatRupees(existing->openingBalance));
        m_drcr->setCurrentIndex(existing->openingIsDebit ? 0 : 1);
    }
    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    auto* flow = new EnterAsTab(m_drcr, [this] { accept(); }, this);
    for (QWidget* w : {static_cast<QWidget*>(m_name), static_cast<QWidget*>(m_group), static_cast<QWidget*>(m_taxKind),
                       static_cast<QWidget*>(m_taxDir), static_cast<QWidget*>(m_section), static_cast<QWidget*>(m_rate),
                       static_cast<QWidget*>(m_gstin), static_cast<QWidget*>(m_pan),
                       static_cast<QWidget*>(m_opening), static_cast<QWidget*>(m_drcr)})
        w->installEventFilter(flow);
    setTabOrder(m_name, m_group);
    setTabOrder(m_group, m_taxKind);
    setTabOrder(m_taxKind, m_taxDir);
    setTabOrder(m_taxDir, m_section);
    setTabOrder(m_section, m_rate);
    setTabOrder(m_rate, m_gstin);
    setTabOrder(m_gstin, m_pan);
    setTabOrder(m_pan, m_opening);
    setTabOrder(m_opening, m_drcr);
    updateTaxFields();
}

QList<ButtonSpec> CreateLedgerScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing) b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { deleteLedger(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}

void CreateLedgerScreen::onShown() { m_name->setFocus(); }

void CreateLedgerScreen::accept() {
    core::Paise paise = 0;
    if (!m_opening->text().trimmed().isEmpty() && !core::parseRupees(m_opening->text(), &paise)) {
        QMessageBox::warning(this, tr("Ledger Creation"), tr("Enter the opening balance as a number, e.g. 1,25,000.50"));
        m_opening->setFocus();
        return;
    }
    core::Ledger l;
    l.id = m_editing ? m_editId : QUuid::createUuid().toString(QUuid::WithoutBraces);
    l.name = m_name->text().trimmed();
    l.groupId = m_group->currentData().toString();
    l.openingBalance = paise;
    l.openingIsDebit = (m_drcr->currentIndex() == 0);

    const QString grp = l.groupId;
    const bool taxGroup = grp == "grp.taxes", itemGroup = grp == "grp.sales" || grp == "grp.purchase";
    const bool tds = taxGroup && m_taxKind->currentText() == "TDS";
    if (taxGroup && m_taxKind->currentIndex() > 0) {
        l.taxKind = m_taxKind->currentText();
        if (!tds) l.taxDir = m_taxDir->currentIndex() == 0 ? "Output" : "Input";
        else l.taxSection = m_section->text().trimmed();
    }
    if ((itemGroup || tds) && !m_rate->text().trimmed().isEmpty()) {
        if (!core::parseRatePercent(m_rate->text(), &l.gstRateBp)) {
            QMessageBox::warning(this, tr("Ledger Creation"), tr("Enter the rate as a percentage between 0 and 100, e.g. 18 or 2.5"));
            m_rate->setFocus();
            return;
        }
    }
    if (grp == "grp.debtors" || grp == "grp.creditors") { l.gstin = m_gstin->text().trimmed(); l.pan = m_pan->text().trimmed(); }

    QString err;
    if (!m_session->ledgers().save(l, &err)) {
        QMessageBox::warning(this, tr("Ledger Creation"), err);
        m_name->setFocus();
        return;
    }
    emit closeRequested();
}

void CreateLedgerScreen::deleteLedger() {
    if (!m_editing) return;
    if (QMessageBox::question(this, tr("Delete ledger"), tr("Delete this ledger permanently?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString err;
    if (!m_session->ledgers().remove(m_editId, &err)) { QMessageBox::warning(this, tr("Delete ledger"), err); return; }
    emit closeRequested();
}

void CreateLedgerScreen::updateTaxFields() {
    const QString g = m_group->currentData().toString();
    const bool item = g == "grp.sales" || g == "grp.purchase";
    const bool duty = g == "grp.taxes";
    const bool party = g == "grp.debtors" || g == "grp.creditors";
    const QString kind = m_taxKind->currentText();
    const bool tds = duty && kind == "TDS";
    const bool gstKind = duty && (kind == "CGST" || kind == "SGST" || kind == "IGST");
    m_form->setRowVisible(m_taxKind, duty);
    m_form->setRowVisible(m_taxDir, gstKind);
    m_form->setRowVisible(m_section, tds);
    m_form->setRowVisible(m_rate, item || tds);
    m_form->setRowVisible(m_gstin, party);
    m_form->setRowVisible(m_pan, party);
}
