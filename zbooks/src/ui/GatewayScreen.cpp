#include "ui/GatewayScreen.h"
#include <QDate>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "core/Models.h"
#include "core/TdlEngine.h"
#include "storage/CompanySession.h"
#include "ui/MenuHotkeys.h"
#include "ui/TdlDialog.h"

namespace {
const ui::MenuEntry kItems[] = {
    {nullptr, "MASTERS", 0},
    {"master.create",      "Create                                    [C]", 'C'},
    {"master.alter",       "Alter                                     [A]", 'A'},
    {"master.chart",       "Chart of Accounts                         [H]", 'H'},
    {nullptr, "TRANSACTIONS", 0},
    {"txn.vouchers",       "Vouchers                                  [V]", 'V'},
    {"txn.daybook",        "Day Book                                  [K]", 'K'},
    {nullptr, "UTILITIES", 0},
    {"company.backup",     "Backup Company                            [Y]", 'Y'},
    {"company.tally",      "Tally Connect / Import XML                [O]", 'O'},
    {"company.tdl",        "TDLs & Add-ons                            [U]", 'U'},
    {nullptr, "REPORTS", 0},
    {"rep.bs",             "Balance Sheet                             [B]", 'B'},
    {"rep.pl",             "Profit & Loss A/c                         [P]", 'P'},
    {"rep.stock",          "Stock Summary                             [S]", 'S'},
    {"rep.ratio",          "Ratio Analysis                            [R]", 'R'},
    {"rep.tb",             "Trial Balance                             [T]", 'T'},
    {"rep.paysheet",       "Payroll Pay Sheet                         [L]", 'L'},
    {"rep.more",           "Display More Reports                      [D]", 'D'},
    {nullptr, "", 0},
    {"quit",               "Quit                                      [Q]", 'Q'},
};

const ui::MenuEntry kNoCompanyItems[] = {
    {nullptr, "COMPANY", 0},
    {"company.select",     "Select Company                            [S]", 'S'},
    {"company.create",     "Create Company                            [C]", 'C'},
    {"company.tally",      "Tally Connect / Import XML                [O]", 'O'},
    {"company.tdl",        "TDLs & Add-ons                            [U]", 'U'},
    {nullptr, "", 0},
    {"quit",               "Quit                                      [Q]", 'Q'},
};

QFrame* makeDivider() {
    auto* line = new QFrame;
    line->setObjectName("infoDivider");
    line->setFrameShape(QFrame::HLine);
    return line;
}

QLabel* makeSectionLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setObjectName("infoSectionLabel");
    return l;
}
} // namespace

GatewayScreen::GatewayScreen(QWidget* parent) : Screen(parent) {
    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    outer->setSpacing(24);

    // ---- Left pane: TallyPrime Company / Period / Date status ----
    auto* infoPane = new QFrame;
    infoPane->setObjectName("gatewayInfoPane");
    infoPane->setMinimumWidth(420);
    auto* iv = new QVBoxLayout(infoPane);
    iv->setContentsMargins(22, 20, 22, 20);
    iv->setSpacing(14);

    auto* topGrid = new QGridLayout;
    topGrid->setHorizontalSpacing(24);
    topGrid->setVerticalSpacing(4);
    topGrid->addWidget(makeSectionLabel(tr("CURRENT PERIOD")), 0, 0);
    topGrid->addWidget(makeSectionLabel(tr("CURRENT DATE")), 0, 1);

    m_periodLabel = new QLabel("-");
    m_periodLabel->setObjectName("infoValueLabel");
    m_dateLabel = new QLabel(QDate::currentDate().toString("dddd, d-MMM-yyyy"));
    m_dateLabel->setObjectName("infoValueLabel");
    topGrid->addWidget(m_periodLabel, 1, 0);
    topGrid->addWidget(m_dateLabel, 1, 1);
    iv->addLayout(topGrid);

    iv->addWidget(makeDivider());

    auto* compGrid = new QGridLayout;
    compGrid->setHorizontalSpacing(24);
    compGrid->setVerticalSpacing(8);
    compGrid->setColumnStretch(0, 1);
    compGrid->addWidget(makeSectionLabel(tr("NAME OF COMPANY")), 0, 0);
    compGrid->addWidget(makeSectionLabel(tr("DATE OF LAST ENTRY")), 0, 1);

    m_companyNameLabel = new QLabel(tr("No Company Open"));
    m_companyNameLabel->setObjectName("infoValueLabel");
    m_companyNameLabel->setWordWrap(true);
    m_lastEntryLabel = new QLabel(tr("Press F3 to Select or Create"));
    m_lastEntryLabel->setObjectName("infoSubLabel");
    compGrid->addWidget(m_companyNameLabel, 1, 0);
    compGrid->addWidget(m_lastEntryLabel, 1, 1);
    iv->addLayout(compGrid);

    iv->addWidget(makeDivider());

    m_statsLabel = new QLabel(tr("Tip: Press Alt+G from anywhere to Go To any report, ledger, or voucher."));
    m_statsLabel->setObjectName("infoSubLabel");
    m_statsLabel->setWordWrap(true);
    iv->addWidget(m_statsLabel);
    iv->addStretch(1);

    // ---- Right pane: Gateway of ZBooks menu ----
    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(430);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 8);
    v->setSpacing(0);

    auto* header = new QLabel(tr("Gateway of ZBooks"));
    header->setObjectName("gatewayHeader");
    header->setAlignment(Qt::AlignCenter);
    v->addWidget(header);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->installEventFilter(this);
    rebuildMenu();
    v->addWidget(m_list);

    outer->addWidget(infoPane, 1);
    outer->addWidget(box, 0, Qt::AlignTop);

    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        const QString id = it->data(Qt::UserRole).toString();
        if (!id.isEmpty()) emit activated(id);
    });
}

void GatewayScreen::setSession(storage::CompanySession* session) {
    m_session = session;
    rebuildMenu();
    refreshInfo();
    emit chromeChanged();
}

void GatewayScreen::rebuildMenu() {
    if (!m_list) return;
    if (!m_session) {
        ui::populateMenuList(m_list, kNoCompanyItems);
        return;
    }
    ui::populateMenuList(m_list, kItems);

    const auto addons = core::loadTdlRegistry(TdlDialog::registryPath(m_session));
    QVector<core::TdlMenuItem> extraMenus;
    for (const core::TdlAddon& a : addons) {
        if (!a.enabled) continue;
        for (const core::TdlMenuItem& mi : a.menus) {
            if (mi.targetMenu == "Gateway") extraMenus.push_back(mi);
        }
    }
    if (!extraMenus.isEmpty()) {
        const int insertRow = qMax(0, m_list->count() - 2);
        auto* hdr = new QListWidgetItem(tr("TDL ADD-ONS"));
        hdr->setFlags(Qt::NoItemFlags);
        m_list->insertItem(insertRow, hdr);
        int pos = insertRow + 1;
        for (const core::TdlMenuItem& mi : extraMenus) {
            QString label = mi.title;
            if (mi.hotkey != 0) label += QString("  [%1]").arg(QChar(mi.hotkey));
            auto* it = new QListWidgetItem(label);
            it->setData(Qt::UserRole, mi.actionId);
            if (mi.hotkey != 0) it->setData(Qt::UserRole + 1, int(mi.hotkey));
            m_list->insertItem(pos++, it);
        }
    }
    if (m_list->count() > 1) m_list->setCurrentRow(1);
}

void GatewayScreen::refreshInfo() {
    if (!m_session) {
        const int y = core::fyStartYear(QDate::currentDate());
        m_periodLabel->setText(QString("%1  to  %2")
            .arg(QDate(y, 4, 1).toString("d-MMM-yyyy"), QDate(y + 1, 3, 31).toString("d-MMM-yyyy")));
        m_dateLabel->setText(QDate::currentDate().toString("dddd, d-MMM-yyyy"));
        m_companyNameLabel->setText(tr("No Company Open"));
        m_lastEntryLabel->setText(tr("Press F3 to Select or Create"));
        m_statsLabel->setText(tr("Tip: Press F3 (Company) to open or create an encrypted company, or Alt+G for Go To."));
        return;
    }

    if (!m_session->periodFrom.isValid() || !m_session->periodTo.isValid()) {
        const int y = core::fyStartYear(QDate::currentDate());
        m_session->periodFrom = QDate(y, 4, 1);
        m_session->periodTo = QDate(y + 1, 3, 31);
    }
    if (!m_session->lastVoucherDate.isValid()) {
        m_session->lastVoucherDate = QDate::currentDate();
    }

    m_periodLabel->setText(QString("%1  to  %2")
        .arg(m_session->periodFrom.toString("d-MMM-yyyy"), m_session->periodTo.toString("d-MMM-yyyy")));
    m_dateLabel->setText(m_session->lastVoucherDate.toString("dddd, d-MMM-yyyy"));
    m_companyNameLabel->setText(m_session->manifest().companyName);

    const auto allVouchers = m_session->vouchers().findByDateRange(QDate(2000, 1, 1), QDate(2040, 12, 31));
    QDate lastDate;
    for (const core::Voucher& vo : allVouchers) {
        if (!lastDate.isValid() || vo.date > lastDate) lastDate = vo.date;
    }
    m_lastEntryLabel->setText(lastDate.isValid() ? lastDate.toString("d-MMM-yyyy") : tr("No Vouchers Entered"));

    const int ledgerCount = m_session->ledgers().list().size();
    const int itemCount = m_session->stockItems().list().size();
    const QStringList fys = m_session->financialYears();
    const core::CompanyProfile prof = m_session->profile();
    const QString gstLine = prof.gstin.isEmpty()
        ? tr("GSTIN: Not set (press F11 to configure)")
        : tr("GSTIN: %1 (%2)").arg(prof.gstin, prof.stateName);
    m_statsLabel->setText(tr("Ledgers: %1   |   Stock Items: %2   |   Vouchers: %3   |   FY: %4\n%5")
        .arg(ledgerCount)
        .arg(itemCount)
        .arg(allVouchers.size())
        .arg(fys.isEmpty() ? tr("None yet") : fys.join(", "), gstLine));
}

bool GatewayScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_list && ui::handleMenuHotkey(m_list, ev, [this](const QString& id) { emit activated(id); })) {
        return true;
    }
    return Screen::eventFilter(obj, ev);
}

QList<ButtonSpec> GatewayScreen::buttons() {
    const bool open = (m_session != nullptr);
    QList<ButtonSpec> b;
    b.push_back(ButtonSpec{"F2",     tr("Date"),     QKeySequence("F2"), [this] { emit dateChangeRequested(); }, open, open});
    b.push_back(ButtonSpec{"Alt+F2", tr("Period"),   QKeySequence(),     [this] { emit periodChangeRequested(); }, open, open});
    b.push_back(ButtonSpec{"F3",     tr("Company"),  QKeySequence(),     [this] { emit companyMenuRequested(); }, true, true});
    b.push_back(ButtonSpec{"F11",    tr("Features"), QKeySequence(),     [this] { emit featuresRequested(); }, open, open, true});

    if (open) {
        const auto addons = core::loadTdlRegistry(TdlDialog::registryPath(m_session));
        bool firstTdl = true;
        for (const core::TdlAddon& a : addons) {
            if (!a.enabled) continue;
            for (const core::TdlButtonItem& bi : a.buttons) {
                if (bi.targetForm != "Gateway") continue;
                b.push_back(ButtonSpec{bi.keyLabel, bi.title, QKeySequence(bi.keyLabel),
                                       [this, act = bi.actionId] { emit activated(act); },
                                       true, true, firstTdl});
                firstTdl = false;
            }
        }
    }
    return b;
}

void GatewayScreen::onShown() {
    refreshInfo();
    m_list->setFocus();
}
