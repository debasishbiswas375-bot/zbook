#include "ui/StockMasterScreens.h"
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QVBoxLayout>
#include "core/Money.h"
#include "core/Tax.h"
#include "storage/CompanySession.h"
#include "ui/EnterAsTab.h"
#include "ui/ExtendedReports.h"
#include "ui/MenuHotkeys.h"

namespace {
const ui::MenuEntry kCreateEntries[] = {
    {nullptr, "ACCOUNTING MASTERS", 0},
    {"master.create.ledger",    "Ledger                                    [L]", 'L'},
    {"master.create.cost",      "Cost Centre                               [C]", 'C'},
    {nullptr, "INVENTORY MASTERS", 0},
    {"master.create.stkgrp",    "Stock Group                               [G]", 'G'},
    {"master.create.stkitem",   "Stock Item                                [I]", 'I'},
    {"master.create.unit",      "Unit                                      [U]", 'U'},
    {"master.create.godown",    "Godown / Location                         [W]", 'W'},
    {nullptr, "PAYROLL MASTERS", 0},
    {"master.create.employee",  "Employee                                  [E]", 'E'},
    {nullptr, "", 0},
    {"close",                   "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kAlterEntries[] = {
    {nullptr, "ACCOUNTING MASTERS", 0},
    {"master.alter.ledger",     "Ledger                                    [L]", 'L'},
    {"master.alter.cost",       "Cost Centre                               [C]", 'C'},
    {nullptr, "INVENTORY MASTERS", 0},
    {"master.alter.stkgrp",     "Stock Group                               [G]", 'G'},
    {"master.alter.stkitem",    "Stock Item                                [I]", 'I'},
    {"master.alter.unit",       "Unit                                      [U]", 'U'},
    {"master.alter.godown",     "Godown / Location                         [W]", 'W'},
    {nullptr, "PAYROLL MASTERS", 0},
    {"master.alter.employee",   "Employee                                  [E]", 'E'},
    {nullptr, "", 0},
    {"close",                   "Quit                                      [Q]", 'Q'},
};

QFrame* makeCard(QWidget* parent, const QString& headerText, QVBoxLayout** bodyOut) {
    auto* outer = new QVBoxLayout(parent);
    outer->setContentsMargins(0, 26, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("formBox");
    box->setFixedWidth(520);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 12);
    v->setSpacing(0);
    auto* hdr = new QLabel(headerText);
    hdr->setObjectName("gatewayHeader");
    hdr->setAlignment(Qt::AlignCenter);
    v->addWidget(hdr);
    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);
    *bodyOut = v;
    return box;
}
} // namespace

// ================================================================ MasterTypeScreen
MasterTypeScreen::MasterTypeScreen(bool alterMode, QWidget* parent) : Screen(parent), m_alter(alterMode) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 30, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(440);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 8);
    v->setSpacing(0);

    auto* hdr = new QLabel(m_alter ? tr("Master Alteration") : tr("Master Creation"));
    hdr->setObjectName("gatewayHeader");
    hdr->setAlignment(Qt::AlignCenter);
    v->addWidget(hdr);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->installEventFilter(this);
    if (m_alter) ui::populateMenuList(m_list, kAlterEntries);
    else         ui::populateMenuList(m_list, kCreateEntries);
    v->addWidget(m_list);

    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        const QString id = it->data(Qt::UserRole).toString();
        if (id == "close") emit closeRequested();
        else if (!id.isEmpty()) emit activated(id);
    });
}

bool MasterTypeScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_list && ui::handleMenuHotkey(m_list, ev, [this](const QString& id) {
            if (id == "close") emit closeRequested();
            else emit activated(id);
        })) {
        return true;
    }
    return Screen::eventFilter(obj, ev);
}

QList<ButtonSpec> MasterTypeScreen::buttons() {
    return {ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }}};
}

void MasterTypeScreen::onShown() { m_list->setFocus(); }

// ================================================================ StockGroupScreen
StockGroupScreen::StockGroupScreen(storage::CompanySession* session, const core::StockGroup* existing, QWidget* parent)
    : Screen(parent), m_session(session), m_editing(existing != nullptr) {
    if (existing) m_editId = existing->id;
    QVBoxLayout* v = nullptr;
    makeCard(this, m_editing ? tr("Stock Group Alteration") : tr("Stock Group Creation"), &v);

    auto* form = new QFormLayout;
    form->setContentsMargins(20, 16, 20, 4);
    form->setVerticalSpacing(10);
    m_name = new QLineEdit;
    m_parent = new QComboBox;
    m_parent->addItem(tr("(Primary / Top Level)"), QString());
    for (const core::StockGroup& sg : m_session->stockGroups().list()) {
        if (sg.id != m_editId) m_parent->addItem(sg.name, sg.id);
    }
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Under"), m_parent);
    v->addLayout(form);

    if (existing) {
        m_name->setText(existing->name);
        const int idx = m_parent->findData(existing->parentId);
        if (idx >= 0) m_parent->setCurrentIndex(idx);
    } else if (m_kind == Kind::Godown) {
        for (int i = 0; i < m_godowns.size(); ++i) {
            if (!q.isEmpty() && !m_godowns[i].name.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(m_godowns[i].name);
        }
    } else if (m_kind == Kind::CostCentre) {
        for (int i = 0; i < m_costCentres.size(); ++i) {
            if (!q.isEmpty() && !m_costCentres[i].name.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(QString("%1  (%2)").arg(m_costCentres[i].name, m_costCentres[i].category));
        }
    } else {
        const int pIdx = m_parent->findData(QStringLiteral("stkgrp.primary"));
        if (pIdx >= 0) m_parent->setCurrentIndex(pIdx);
    }

    auto* flow = new EnterAsTab(m_parent, [this] { accept(); }, this);
    m_name->installEventFilter(flow);
    m_parent->installEventFilter(flow);
}

QList<ButtonSpec> StockGroupScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing && m_editId != "stkgrp.primary")
        b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { remove(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}

void StockGroupScreen::onShown() { m_name->setFocus(); }

void StockGroupScreen::accept() {
    core::StockGroup sg{m_editId, m_name->text().trimmed(), m_parent->currentData().toString()};
    QString err;
    if (!m_session->stockGroups().save(sg, &err)) {
        QMessageBox::warning(this, title(), err);
        m_name->setFocus();
        return;
    }
    if (m_editing) { emit closeRequested(); return; }
    m_name->clear();
    m_name->setFocus();
}

void StockGroupScreen::remove() {
    if (!m_editing) return;
    if (QMessageBox::question(this, title(), tr("Delete this stock group?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString err;
    if (!m_session->stockGroups().remove(m_editId, &err)) { QMessageBox::warning(this, title(), err); return; }
    emit closeRequested();
}

// ================================================================ UnitScreen
UnitScreen::UnitScreen(storage::CompanySession* session, const core::Unit* existing, QWidget* parent)
    : Screen(parent), m_session(session), m_editing(existing != nullptr) {
    if (existing) m_editId = existing->id;
    QVBoxLayout* v = nullptr;
    makeCard(this, m_editing ? tr("Unit Alteration") : tr("Unit Creation"), &v);

    auto* form = new QFormLayout;
    form->setContentsMargins(20, 16, 20, 4);
    form->setVerticalSpacing(10);
    m_symbol = new QLineEdit;
    m_symbol->setPlaceholderText(tr("e.g. Nos, Kg, Box"));
    m_formal = new QLineEdit;
    m_formal->setPlaceholderText(tr("e.g. Numbers, Kilograms"));
    m_decimals = new QLineEdit("2");
    form->addRow(tr("Symbol"), m_symbol);
    form->addRow(tr("Formal Name"), m_formal);
    form->addRow(tr("Decimal Places (0-3)"), m_decimals);
    v->addLayout(form);

    if (existing) {
        m_symbol->setText(existing->symbol);
        m_formal->setText(existing->formalName);
        m_decimals->setText(QString::number(existing->decimals));
    }

    auto* flow = new EnterAsTab(m_decimals, [this] { accept(); }, this);
    for (QWidget* w : {static_cast<QWidget*>(m_symbol), static_cast<QWidget*>(m_formal), static_cast<QWidget*>(m_decimals)})
        w->installEventFilter(flow);
}

QList<ButtonSpec> UnitScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing) b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { remove(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}

void UnitScreen::onShown() { m_symbol->setFocus(); }

void UnitScreen::accept() {
    bool ok = false;
    const int dec = m_decimals->text().trimmed().toInt(&ok);
    if (!ok || dec < 0 || dec > 3) {
        QMessageBox::warning(this, title(), tr("Enter decimal places between 0 and 3."));
        m_decimals->setFocus();
        return;
    }
    core::Unit u{m_editId, m_symbol->text().trimmed(), m_formal->text().trimmed(), dec};
    QString err;
    if (!m_session->units().save(u, &err)) {
        QMessageBox::warning(this, title(), err);
        m_symbol->setFocus();
        return;
    }
    if (m_editing) { emit closeRequested(); return; }
    m_symbol->clear(); m_formal->clear(); m_decimals->setText("2");
    m_symbol->setFocus();
}

void UnitScreen::remove() {
    if (!m_editing) return;
    if (QMessageBox::question(this, title(), tr("Delete this unit?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString err;
    if (!m_session->units().remove(m_editId, &err)) { QMessageBox::warning(this, title(), err); return; }
    emit closeRequested();
}

// ================================================================ StockItemScreen
StockItemScreen::StockItemScreen(storage::CompanySession* session, const core::StockItem* existing, QWidget* parent)
    : Screen(parent), m_session(session), m_editing(existing != nullptr) {
    if (existing) m_editId = existing->id;
    QVBoxLayout* v = nullptr;
    makeCard(this, m_editing ? tr("Stock Item Alteration") : tr("Stock Item Creation"), &v);

    auto* form = new QFormLayout;
    form->setContentsMargins(20, 16, 20, 4);
    form->setVerticalSpacing(10);

    m_name = new QLineEdit;
    m_group = new QComboBox;
    for (const core::StockGroup& sg : m_session->stockGroups().list()) m_group->addItem(sg.name, sg.id);
    m_unit = new QComboBox;
    for (const core::Unit& u : m_session->units().list())
        m_unit->addItem(QString("%1 (%2)").arg(u.symbol, u.formalName), u.id);
    m_hsn = new QLineEdit;
    m_hsn->setPlaceholderText(tr("e.g. 8471"));
    m_gstRate = new QLineEdit("18");
    m_openQty = new QLineEdit;
    m_openQty->setPlaceholderText("0");
    m_openQty->setAlignment(Qt::AlignRight);
    m_openRate = new QLineEdit;
    m_openRate->setPlaceholderText("0.00");
    m_openRate->setAlignment(Qt::AlignRight);
    m_openVal = new QLabel("0.00");

    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Under (Stock Group)"), m_group);
    form->addRow(tr("Units"), m_unit);
    form->addRow(tr("HSN / SAC"), m_hsn);
    form->addRow(tr("GST Rate %"), m_gstRate);
    form->addRow(tr("Opening Qty"), m_openQty);
    form->addRow(tr("Opening Rate"), m_openRate);
    form->addRow(tr("Opening Value"), m_openVal);
    v->addLayout(form);

    if (existing) {
        m_name->setText(existing->name);
        int idx = m_group->findData(existing->groupId);
        if (idx >= 0) m_group->setCurrentIndex(idx);
        idx = m_unit->findData(existing->unitId);
        if (idx >= 0) m_unit->setCurrentIndex(idx);
        m_hsn->setText(existing->hsn);
        m_gstRate->setText(core::formatRatePercent(existing->gstRateBp));
        if (existing->openingQtyMilli > 0) m_openQty->setText(core::formatQty(existing->openingQtyMilli, 3));
        if (existing->openingRate > 0) m_openRate->setText(core::formatRupees(existing->openingRate));
    }

    connect(m_openQty,  &QLineEdit::textChanged, this, &StockItemScreen::updateOpeningValue);
    connect(m_openRate, &QLineEdit::textChanged, this, &StockItemScreen::updateOpeningValue);
    updateOpeningValue();

    auto* flow = new EnterAsTab(m_openRate, [this] { accept(); }, this);
    for (QWidget* w : {static_cast<QWidget*>(m_name), static_cast<QWidget*>(m_group),
                       static_cast<QWidget*>(m_unit), static_cast<QWidget*>(m_hsn),
                       static_cast<QWidget*>(m_gstRate), static_cast<QWidget*>(m_openQty),
                       static_cast<QWidget*>(m_openRate)}) {
        w->installEventFilter(flow);
    }
}

void StockItemScreen::updateOpeningValue() {
    core::MilliQty qty = 0;
    core::Paise rate = 0;
    const bool qOk = m_openQty->text().trimmed().isEmpty() || core::parseQty(m_openQty->text(), &qty);
    const bool rOk = m_openRate->text().trimmed().isEmpty() || core::parseRupees(m_openRate->text(), &rate);
    const core::Paise val = (qOk && rOk && qty > 0 && rate > 0) ? core::divRoundHalfUp(qty * rate, 1000) : 0;
    m_openVal->setText(core::formatRupees(val));
}

QList<ButtonSpec> StockItemScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing) b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { remove(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}

void StockItemScreen::onShown() { m_name->setFocus(); }

void StockItemScreen::accept() {
    int rateBp = 0;
    if (!m_gstRate->text().trimmed().isEmpty() && !core::parseRatePercent(m_gstRate->text(), &rateBp)) {
        QMessageBox::warning(this, title(), tr("Enter GST rate as a percentage, e.g. 18 or 5."));
        m_gstRate->setFocus();
        return;
    }
    core::MilliQty qty = 0;
    if (!m_openQty->text().trimmed().isEmpty() && !core::parseQty(m_openQty->text(), &qty)) {
        QMessageBox::warning(this, title(), tr("Enter a valid opening quantity."));
        m_openQty->setFocus();
        return;
    }
    core::Paise rate = 0;
    if (!m_openRate->text().trimmed().isEmpty() && !core::parseRupees(m_openRate->text(), &rate)) {
        QMessageBox::warning(this, title(), tr("Enter a valid opening rate."));
        m_openRate->setFocus();
        return;
    }

    core::StockItem it;
    it.id = m_editId;
    it.name = m_name->text().trimmed();
    it.groupId = m_group->currentData().toString();
    it.unitId = m_unit->currentData().toString();
    it.hsn = m_hsn->text().trimmed();
    it.gstRateBp = rateBp;
    it.openingQtyMilli = qty;
    it.openingRate = rate;

    QString err;
    if (!m_session->stockItems().save(it, &err)) {
        QMessageBox::warning(this, title(), err);
        m_name->setFocus();
        return;
    }
    if (m_editing) { emit closeRequested(); return; }
    m_name->clear(); m_hsn->clear(); m_openQty->clear(); m_openRate->clear();
    m_name->setFocus();
}

void StockItemScreen::remove() {
    if (!m_editing) return;
    if (QMessageBox::question(this, title(), tr("Delete this stock item permanently?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString err;
    if (!m_session->stockItems().remove(m_editId, &err)) { QMessageBox::warning(this, title(), err); return; }
    emit closeRequested();
}

// ================================================================ GodownScreen
GodownScreen::GodownScreen(storage::CompanySession* session, const core::Godown* existing, QWidget* parent)
    : Screen(parent), m_session(session), m_editing(existing != nullptr) {
    if (existing) m_editId = existing->id;
    QVBoxLayout* v = nullptr;
    makeCard(this, title(), &v);
    auto* form = new QFormLayout;
    form->setContentsMargins(20, 16, 20, 4);
    form->setVerticalSpacing(10);
    m_name = new QLineEdit;
    m_addr = new QLineEdit;
    form->addRow(tr("Godown Name"), m_name);
    form->addRow(tr("Address"), m_addr);
    v->addLayout(form);
    if (existing) { m_name->setText(existing->name); m_addr->setText(existing->address); }
    auto* flow = new EnterAsTab(m_addr, [this] { accept(); }, this);
    m_name->installEventFilter(flow); m_addr->installEventFilter(flow);
}

QList<ButtonSpec> GodownScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing && m_editId != "godown.main")
        b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { remove(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}
void GodownScreen::onShown() { m_name->setFocus(); }
void GodownScreen::accept() {
    QString err;
    if (!m_session->godowns().save({m_editId, m_name->text().trimmed(), m_addr->text().trimmed()}, &err)) {
        QMessageBox::warning(this, title(), err); m_name->setFocus(); return;
    }
    if (m_editing) { emit closeRequested(); return; }
    m_name->clear(); m_addr->clear(); m_name->setFocus();
}
void GodownScreen::remove() {
    QString err;
    if (!m_session->godowns().remove(m_editId, &err)) { QMessageBox::warning(this, title(), err); return; }
    emit closeRequested();
}

// ================================================================ CostCentreScreen
CostCentreScreen::CostCentreScreen(storage::CompanySession* session, const core::CostCentre* existing, QWidget* parent)
    : Screen(parent), m_session(session), m_editing(existing != nullptr) {
    if (existing) m_editId = existing->id;
    QVBoxLayout* v = nullptr;
    makeCard(this, title(), &v);
    auto* form = new QFormLayout;
    form->setContentsMargins(20, 16, 20, 4);
    form->setVerticalSpacing(10);
    m_name = new QLineEdit;
    m_cat = new QLineEdit("Primary Cost Category");
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Category"), m_cat);
    v->addLayout(form);
    if (existing) { m_name->setText(existing->name); m_cat->setText(existing->category); }
    auto* flow = new EnterAsTab(m_cat, [this] { accept(); }, this);
    m_name->installEventFilter(flow); m_cat->installEventFilter(flow);
}

QList<ButtonSpec> CostCentreScreen::buttons() {
    QList<ButtonSpec> b{ButtonSpec{"Ctrl+A", tr("Accept"), QKeySequence("Ctrl+A"), [this] { accept(); }}};
    if (m_editing) b.push_back(ButtonSpec{"Alt+D", tr("Delete"), QKeySequence("Alt+D"), [this] { remove(); }});
    b.push_back(ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }});
    return b;
}
void CostCentreScreen::onShown() { m_name->setFocus(); }
void CostCentreScreen::accept() {
    QString err;
    if (!m_session->costCentres().save({m_editId, m_name->text().trimmed(), m_cat->text().trimmed()}, &err)) {
        QMessageBox::warning(this, title(), err); m_name->setFocus(); return;
    }
    if (m_editing) { emit closeRequested(); return; }
    m_name->clear(); m_name->setFocus();
}
void CostCentreScreen::remove() {
    QString err;
    if (!m_session->costCentres().remove(m_editId, &err)) { QMessageBox::warning(this, title(), err); return; }
    emit closeRequested();
}

// ================================================================ StockMasterListScreen
StockMasterListScreen::StockMasterListScreen(storage::CompanySession* session, Kind kind, QWidget* parent)
    : Screen(parent), m_session(session), m_kind(kind) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 24, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(560);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto* hdr = new QLabel(title());
    hdr->setObjectName("gatewayHeader");
    hdr->setAlignment(Qt::AlignCenter);
    v->addWidget(hdr);

    auto* filterWrap = new QWidget;
    auto* fv = new QVBoxLayout(filterWrap);
    fv->setContentsMargins(10, 8, 10, 8);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Type to filter..."));
    m_filter->installEventFilter(this);
    fv->addWidget(m_filter);
    v->addWidget(filterWrap);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setMinimumHeight(380);
    v->addWidget(m_list);
    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_filter, &QLineEdit::textChanged, this, &StockMasterListScreen::applyFilter);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { openCurrent(); });
}

QString StockMasterListScreen::title() const {
    switch (m_kind) {
        case Kind::StockGroup:        return tr("List of Stock Groups");
        case Kind::Unit:              return tr("List of Units");
        case Kind::StockItemAlter:    return tr("List of Stock Items (Alter)");
        case Kind::StockItemVouchers: return tr("Select Stock Item");
        case Kind::Godown:            return tr("List of Godowns");
        case Kind::CostCentre:        return tr("List of Cost Centres");
    }
    return tr("List");
}

QList<ButtonSpec> StockMasterListScreen::buttons() {
    return {
        ButtonSpec{"Alt+C", tr("Create"), QKeySequence("Alt+C"), [this] {
            if (m_kind == Kind::StockGroup)      emit openScreen(new StockGroupScreen(m_session));
            else if (m_kind == Kind::Unit)       emit openScreen(new UnitScreen(m_session));
            else if (m_kind == Kind::Godown)     emit openScreen(new GodownScreen(m_session));
            else if (m_kind == Kind::CostCentre) emit openScreen(new CostCentreScreen(m_session));
            else                                 emit openScreen(new StockItemScreen(m_session));
        }},
        ButtonSpec{"Esc", tr("Quit"), QKeySequence(), [this] { emit closeRequested(); }},
    };
}

void StockMasterListScreen::onShown() {
    m_groups = m_session->stockGroups().list();
    m_units  = m_session->units().list();
    m_items  = m_session->stockItems().list();
    m_godowns = m_session->godowns().list();
    m_costCentres = m_session->costCentres().list();
    applyFilter(m_filter->text());
    m_filter->setFocus();
}

void StockMasterListScreen::applyFilter(const QString& text) {
    const QString q = text.trimmed();
    m_visibleIndices.clear();
    m_list->clear();
    if (m_kind == Kind::StockGroup) {
        for (int i = 0; i < m_groups.size(); ++i) {
            if (!q.isEmpty() && !m_groups[i].name.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(m_groups[i].name);
        }
    } else if (m_kind == Kind::Unit) {
        for (int i = 0; i < m_units.size(); ++i) {
            if (!q.isEmpty() && !m_units[i].symbol.contains(q, Qt::CaseInsensitive) &&
                !m_units[i].formalName.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(QString("%1  (%2)").arg(m_units[i].symbol, m_units[i].formalName));
        }
    } else if (m_kind == Kind::Godown) {
        for (int i = 0; i < m_godowns.size(); ++i) {
            if (!q.isEmpty() && !m_godowns[i].name.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(m_godowns[i].name);
        }
    } else if (m_kind == Kind::CostCentre) {
        for (int i = 0; i < m_costCentres.size(); ++i) {
            if (!q.isEmpty() && !m_costCentres[i].name.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(QString("%1  (%2)").arg(m_costCentres[i].name, m_costCentres[i].category));
        }
    } else {
        for (int i = 0; i < m_items.size(); ++i) {
            if (!q.isEmpty() && !m_items[i].name.contains(q, Qt::CaseInsensitive) &&
                !m_items[i].hsn.contains(q, Qt::CaseInsensitive)) continue;
            m_visibleIndices.push_back(i);
            m_list->addItem(QString("%1   [HSN: %2 | GST: %3%]")
                .arg(m_items[i].name,
                     m_items[i].hsn.isEmpty() ? "-" : m_items[i].hsn,
                     core::formatRatePercent(m_items[i].gstRateBp)));
        }
    }
    if (m_list->count() > 0) m_list->setCurrentRow(0);
}

void StockMasterListScreen::openCurrent() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_visibleIndices.size()) return;
    const int idx = m_visibleIndices[row];
    if (m_kind == Kind::StockGroup)           emit openScreen(new StockGroupScreen(m_session, &m_groups[idx]));
    else if (m_kind == Kind::Unit)            emit openScreen(new UnitScreen(m_session, &m_units[idx]));
    else if (m_kind == Kind::Godown)          emit openScreen(new GodownScreen(m_session, &m_godowns[idx]));
    else if (m_kind == Kind::CostCentre)      emit openScreen(new CostCentreScreen(m_session, &m_costCentres[idx]));
    else if (m_kind == Kind::StockItemAlter)  emit openScreen(new StockItemScreen(m_session, &m_items[idx]));
    else                                      emit openScreen(new StockItemVouchersScreen(m_session, m_items[idx].id));
}

bool StockMasterListScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_filter && ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(ev);
        if (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) {
            if (m_list->count() > 0) {
                const int step = (ke->key() == Qt::Key_Down) ? 1 : -1;
                m_list->setCurrentRow(qBound(0, m_list->currentRow() + step, m_list->count() - 1));
            }
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            openCurrent();
            return true;
        }
    }
    return Screen::eventFilter(obj, ev);
}
