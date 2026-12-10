#include "ui/GatewayScreen.h"
#include <QDate>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QShortcut>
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
    {"master.create",      "Create",                    'C'},
    {"master.alter",       "Alter",                     'A'},
    {"master.chart",       "CHart of Accounts",         'H'},
    {nullptr, "TRANSACTIONS", 0},
    {"txn.vouchers",       "Vouchers",                  'V'},
    {"txn.daybook",        "Day BooK",                  'K'},
    {nullptr, "UTILITIES", 0},
    {"menu.banking",       "BaNking",                   'N'},
    {"company.backup",     "Backup CompanY",            'Y'},
    {"company.tally",      "Tally Connect / XML",       'O'},
    {"company.tdl",        "TDLs & Add-ons",            'U'},
    {nullptr, "REPORTS", 0},
    {"rep.bs",             "Balance Sheet",             'B'},
    {"rep.pl",             "Profit & Loss A/c",         'P'},
    {"rep.stock",          "Stock Summary",             'S'},
    {"rep.ratio",          "Ratio Analysis",            'R'},
    {"rep.tb",             "Trial Balance",             'T'},
    {"rep.paysheet",       "PayrolL Pay Sheet",         'L'},
    {"rep.more",           "Display More Reports",      'D'},
    {nullptr, "", 0},
    {"quit",               "Quit",                      'Q'},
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
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // ---- Left pane: TallyPrime Company / Period / Date status ----
    auto* infoPane = new QFrame;
    infoPane->setObjectName("gatewayInfoPane");
    auto* iv = new QVBoxLayout(infoPane);
    iv->setContentsMargins(24, 24, 24, 20);
    iv->setSpacing(12);

    auto* topGrid = new QGridLayout;
    topGrid->setHorizontalSpacing(24);
    topGrid->setVerticalSpacing(4);
    topGrid->setColumnStretch(0, 1);
    topGrid->setColumnStretch(1, 1);
    auto* curPerLbl = makeSectionLabel(tr("CURRENT PERIOD"));
    auto* curDtLbl  = makeSectionLabel(tr("CURRENT DATE"));
    curDtLbl->setAlignment(Qt::AlignRight);
    topGrid->addWidget(curPerLbl, 0, 0);
    topGrid->addWidget(curDtLbl, 0, 1);

    m_periodLabel = new QLabel("-");
    m_periodLabel->setObjectName("infoValueLabel");
    m_dateLabel = new QLabel(QDate::currentDate().toString("dddd, d-MMM-yyyy"));
    m_dateLabel->setObjectName("infoValueLabel");
    m_dateLabel->setAlignment(Qt::AlignRight);
    topGrid->addWidget(m_periodLabel, 1, 0);
    topGrid->addWidget(m_dateLabel, 1, 1);
    iv->addLayout(topGrid);

    iv->addWidget(makeDivider());

    auto* compGrid = new QGridLayout;
    compGrid->setHorizontalSpacing(24);
    compGrid->setVerticalSpacing(8);
    compGrid->setColumnStretch(0, 1);
    auto* coLbl   = makeSectionLabel(tr("NAME OF COMPANY"));
    auto* lastLbl = makeSectionLabel(tr("DATE OF LAST ENTRY"));
    lastLbl->setAlignment(Qt::AlignRight);
    compGrid->addWidget(coLbl, 0, 0);
    compGrid->addWidget(lastLbl, 0, 1);

    m_companyNameLabel = new QLabel(tr("No Company Open"));
    m_companyNameLabel->setObjectName("infoValueLabel");
    m_companyNameLabel->setWordWrap(true);
    m_lastEntryLabel = new QLabel(tr("Press F3 to Select or Create"));
    m_lastEntryLabel->setObjectName("infoSubLabel");
    m_lastEntryLabel->setAlignment(Qt::AlignRight);
    compGrid->addWidget(m_companyNameLabel, 1, 0);
    compGrid->addWidget(m_lastEntryLabel, 1, 1);
    iv->addLayout(compGrid);

    iv->addWidget(makeDivider());

    m_statsLabel = new QLabel(tr("Tip: Press Alt+G from anywhere to Go To any report, ledger, or voucher."));
    m_statsLabel->setObjectName("infoSubLabel");
    m_statsLabel->setWordWrap(true);
    iv->addWidget(m_statsLabel);
    iv->addStretch(1);

    // ---- Right pane: centered TallyPrime Gateway card ----
    auto* rightPane = new QWidget;
    auto* rv = new QVBoxLayout(rightPane);
    rv->setContentsMargins(20, 40, 20, 20);
    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(330);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 6);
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

    rv->addStretch(1);
    rv->addWidget(box, 0, Qt::AlignHCenter);
    rv->addStretch(2);

    outer->addWidget(infoPane, 1);
    outer->addWidget(rightPane, 1);

    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        const QString id = it->data(Qt::UserRole).toString();
        if (!id.isEmpty()) emit activated(id);
    });

    // Keep F4-F9 direct voucher hotkeys active from Gateway even with clean sidebar
    auto bindVch = [this](const char* seq, const char* id) {
        auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(seq)), this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [this, id] { emit activated(QString::fromLatin1(id)); });
    };
    bindVch("F4", "voucher.contra");
    bindVch("F5", "voucher.payment");
    bindVch("F6", "voucher.receipt");
    bindVch("F7", "voucher.journal");
    bindVch("F8", "voucher.sales");
    bindVch("F9", "voucher.purchase");
}

void GatewayScreen::setSession(storage::CompanySession* session) {
    m_session = session;
    rebuildMenu();
    refreshInfo();
    emit chromeChanged();
}

void GatewayScreen::rebuildMenu() {
    if (!m_list) return;
    ui::populateMenuList(m_list, kItems);

    if (m_session) {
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
                auto* it = new QListWidgetItem(mi.title);
                it->setData(Qt::UserRole, mi.actionId);
                if (mi.hotkey != 0) it->setData(Qt::UserRole + 1, int(mi.hotkey));
                m_list->insertItem(pos++, it);
            }
            m_list->setFixedHeight(m_list->sizeHintForRow(0) * m_list->count() + 14);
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
    b.push_back(ButtonSpec{"F2",     tr("Date"),     QKeySequence("F2"), [this] { emit dateChangeRequested(); }, true, open});
    b.push_back(ButtonSpec{"Alt+F2", tr("Period"),   QKeySequence(),     [this] { emit periodChangeRequested(); }, true, open});
    b.push_back(ButtonSpec{"F3",     tr("Company"),  QKeySequence(),     [this] { emit companyMenuRequested(); }, true, true});
    b.push_back(ButtonSpec{"F11",    tr("Features"), QKeySequence(),     [this] { emit featuresRequested(); }, true, open, false, true});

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
