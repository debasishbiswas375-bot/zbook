#include "ui/MainWindow.h"
#include <QAction>
#include <QCursor>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QStringList>
#include <QUrl>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "storage/CompanyFolder.h"
#include "ui/ButtonBar.h"
#include "ui/ChartOfAccountsScreen.h"
#include "ui/CreateLedgerScreen.h"
#include "ui/DisplayMoreReportsScreen.h"
#include "ui/ExtendedReports.h"
#include "ui/FeaturesDialog.h"
#include "ui/GatewayScreen.h"
#include "ui/GoToDialog.h"
#include "ui/GstOnlineDialog.h"
#include "ui/LedgerListScreen.h"
#include "ui/PayrollScreens.h"
#include "ui/PlaceholderScreen.h"
#include "ui/ReportScreens.h"
#include "ui/SelectCompanyScreen.h"
#include "ui/StockMasterScreens.h"
#include "ui/TallyConnectDialog.h"
#include "ui/TdlDialog.h"
#include "ui/VoucherScreen.h"

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("ZBooks Prime");
    setWindowIcon(QIcon(QStringLiteral(":/logo.png")));
    setMinimumSize(1020, 700);

    auto* root = new QWidget;
    root->setObjectName("root");
    setCentralWidget(root);
    auto* col = new QVBoxLayout(root);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);

    // ---- TallyPrime GOLD Top Application Bar ----
    auto* top = new QWidget;
    top->setObjectName("topBar");
    top->setFixedHeight(48);
    auto* th = new QHBoxLayout(top);
    th->setContentsMargins(12, 4, 12, 4);
    th->setSpacing(6);

    auto* brandRow = new QHBoxLayout;
    brandRow->setSpacing(8);
    brandRow->setContentsMargins(0, 0, 0, 0);
    auto* logoLbl = new QLabel(top);
    logoLbl->setObjectName("brandLogo");
    logoLbl->setFixedSize(34, 30);
    logoLbl->setAlignment(Qt::AlignCenter);
    QPixmap logoPx(QStringLiteral(":/logo.png"));
    if (!logoPx.isNull()) {
        const qreal dpr = qMax<qreal>(1.0, devicePixelRatioF());
        QPixmap scaled = logoPx.scaled(QSize(34, 30) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        logoLbl->setPixmap(scaled);
    }
    brandRow->addWidget(logoLbl);

    auto* brandCol = new QVBoxLayout;
    brandCol->setSpacing(1);
    auto* brandTitle = new QLabel("ZBooksPrime");
    brandTitle->setObjectName("brandTitle");
    auto* badge = new QLabel("GOLD");
    badge->setObjectName("brandBadge");
    badge->setFixedWidth(48);
    badge->setAlignment(Qt::AlignCenter);
    brandCol->addWidget(brandTitle);
    brandCol->addWidget(badge);
    brandRow->addLayout(brandCol);
    th->addLayout(brandRow);
    th->addSpacing(12);

    auto makeTopBtn = [top](const QString& text, const char* objName = "topMenuBtn") {
        auto* b = new QPushButton(text, top);
        b->setObjectName(objName);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };

    m_companyMenuBtn = makeTopBtn(tr("K: Company"));
    m_dataBtn        = makeTopBtn(tr("Y: Data"));
    m_syncBtn        = makeTopBtn(tr("Z: Exchange"));
    auto* goToBtn    = makeTopBtn(tr("G: Go To"), "goToBtn");
    m_importBtn      = makeTopBtn(tr("O: Import"));
    m_exportBtn      = makeTopBtn(tr("E: Export"));
    m_shareBtn       = makeTopBtn(tr("M: Share"));
    m_printBtn       = makeTopBtn(tr("P: Print"));
    m_helpBtn        = makeTopBtn(tr("F1: Help"));

    th->addWidget(m_companyMenuBtn);
    th->addWidget(m_dataBtn);
    th->addWidget(m_syncBtn);
    th->addStretch(1);
    th->addWidget(goToBtn);
    th->addStretch(1);
    th->addWidget(m_importBtn);
    th->addWidget(m_exportBtn);
    th->addWidget(m_shareBtn);
    th->addWidget(m_printBtn);
    th->addWidget(m_helpBtn);
    th->addSpacing(8);

    m_company = new QLabel(tr("No company selected"));
    m_company->setObjectName("companyBadge");
    th->addWidget(m_company);
    col->addWidget(top);

    connect(m_companyMenuBtn, &QPushButton::clicked, this, &MainWindow::openCompanyMenu);
    connect(m_dataBtn,   &QPushButton::clicked, this, &MainWindow::openDataMenu);
    connect(m_syncBtn,   &QPushButton::clicked, this, &MainWindow::openExchangeMenu);
    connect(goToBtn,     &QPushButton::clicked, this, &MainWindow::openGoTo);
    connect(m_importBtn, &QPushButton::clicked, this, &MainWindow::openImportMenu);
    connect(m_exportBtn, &QPushButton::clicked, this, &MainWindow::triggerTopExport);
    connect(m_shareBtn,  &QPushButton::clicked, this, &MainWindow::openShareMenu);
    connect(m_printBtn,  &QPushButton::clicked, this, &MainWindow::triggerTopPrint);
    connect(m_helpBtn,   &QPushButton::clicked, this, &MainWindow::openHelp);

    // ---- TallyPrime Sub-Header Bar (Screen Title + Close x) ----
    auto* subBar = new QWidget;
    subBar->setObjectName("subHeaderBar");
    subBar->setFixedHeight(26);
    auto* sbh = new QHBoxLayout(subBar);
    sbh->setContentsMargins(6, 0, 4, 0);
    m_subHeaderTitle = new QLabel(tr("Gateway of ZBooks"));
    m_subHeaderTitle->setObjectName("subHeaderTitle");
    m_subHeaderClose = new QPushButton("×");
    m_subHeaderClose->setObjectName("subHeaderClose");
    m_subHeaderClose->setFocusPolicy(Qt::NoFocus);
    sbh->addWidget(m_subHeaderTitle);
    sbh->addStretch(1);
    sbh->addWidget(m_subHeaderClose);
    col->addWidget(subBar);
    connect(m_subHeaderClose, &QPushButton::clicked, this, &MainWindow::pop);

    // ---- Middle: screen stack | right button bar ----
    auto* mid = new QHBoxLayout;
    mid->setSpacing(0);
    m_stack = new QStackedWidget;
    m_bar = new ButtonBar;
    mid->addWidget(m_stack, 1);
    mid->addWidget(m_bar);
    col->addLayout(mid, 1);

    // ---- Bottom TallyPrime status / breadcrumb bar ----
    auto* statusBar = new QWidget;
    statusBar->setObjectName("statusBar");
    auto* sh = new QHBoxLayout(statusBar);
    sh->setContentsMargins(0, 0, 0, 0);
    m_breadcrumb = new QLabel(tr("Gateway of ZBooks"));
    m_breadcrumb->setObjectName("statusBreadcrumb");
    auto* hint = new QLabel(tr("Esc / Q: Back   |   Alt+G: Go To   |   F3: Company   |   Alt+F2: Period   |   F11: Features   |   Ctrl+Q: Quit"));
    hint->setObjectName("statusHint");
    sh->addWidget(m_breadcrumb);
    sh->addStretch(1);
    sh->addWidget(hint);
    col->addWidget(statusBar);

    // ---- Global TallyPrime Shortcuts ----
    auto bindKey = [this](const char* seq, auto slot) {
        auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(seq)), this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, slot);
    };
    bindKey("Esc",    &MainWindow::pop);
    bindKey("Ctrl+Q", &MainWindow::confirmQuit);
    bindKey("Alt+G",  &MainWindow::openGoTo);
    bindKey("F3",     &MainWindow::openCompanyMenu);
    bindKey("Alt+K",  &MainWindow::openCompanyMenu);
    bindKey("Alt+Y",  &MainWindow::openDataMenu);
    bindKey("Alt+Z",  &MainWindow::openExchangeMenu);
    bindKey("Alt+M",  &MainWindow::openShareMenu);
    bindKey("Alt+O",  &MainWindow::openImportMenu);
    bindKey("Alt+E",  &MainWindow::triggerTopExport);
    bindKey("Alt+P",  &MainWindow::triggerTopPrint);
    bindKey("Alt+F2", &MainWindow::changePeriod);
    bindKey("F11",    &MainWindow::openFeatures);
    bindKey("F1",     &MainWindow::openHelp);
    bindKey("Ctrl+Alt+T", &MainWindow::openTdlManager);

    m_gateway = new GatewayScreen;
    connect(m_gateway, &GatewayScreen::activated, this, &MainWindow::handleAction);
    connect(m_gateway, &GatewayScreen::dateChangeRequested, this, &MainWindow::changeCurrentDate);
    connect(m_gateway, &GatewayScreen::periodChangeRequested, this, &MainWindow::changePeriod);
    connect(m_gateway, &GatewayScreen::companyMenuRequested, this, &MainWindow::openCompanyMenu);
    connect(m_gateway, &GatewayScreen::featuresRequested, this, &MainWindow::openFeatures);
    push(m_gateway);
}

void MainWindow::push(Screen* s) {
    connect(s, &Screen::openScreen, this, &MainWindow::push);
    connect(s, &Screen::actionRequested, this, &MainWindow::handleAction);
    connect(s, &Screen::closeRequested, this, &MainWindow::pop);
    connect(s, &Screen::chromeChanged, this, &MainWindow::refreshChrome);
    m_stack->addWidget(s);
    m_screens.push_back(s);
    showCurrent();
}

void MainWindow::pop() {
    if (m_screens.size() <= 1) { confirmQuit(); return; }
    if (!m_screens.last()->confirmClose()) return;
    Screen* s = m_screens.takeLast();
    m_stack->removeWidget(s);
    s->deleteLater();
    showCurrent();
}

void MainWindow::popToGateway() {
    while (m_screens.size() > 1) {
        Screen* s = m_screens.takeLast();
        m_stack->removeWidget(s);
        s->deleteLater();
    }
    showCurrent();
}

void MainWindow::refreshChrome() {
    Screen* s = m_screens.last();
    m_bar->setButtons(s->buttons());
    m_subHeaderTitle->setText(s->title());
    m_subHeaderClose->setVisible(m_screens.size() > 1);
    const bool hasCo = (m_session != nullptr);
    m_dataBtn->setVisible(true);
    m_syncBtn->setVisible(true);
    m_exportBtn->setVisible(true);
    m_shareBtn->setVisible(true);
    m_printBtn->setVisible(true);
    m_dataBtn->setEnabled(hasCo);
    m_syncBtn->setEnabled(hasCo);
    m_exportBtn->setEnabled(s->canExport());
    m_shareBtn->setEnabled(hasCo);
    m_printBtn->setEnabled(s->canPrint());

    QStringList crumbs;
    for (Screen* scr : m_screens) crumbs << scr->title();
    m_breadcrumb->setText(crumbs.join("  >  "));
}

void MainWindow::showCurrent() {
    Screen* s = m_screens.last();
    m_stack->setCurrentWidget(s);
    refreshChrome();
    s->onShown();
}

void MainWindow::syncSessionUi() {
    m_company->setText(m_session ? m_session->manifest().companyName : tr("No company selected"));
    m_gateway->setSession(m_session.get());
    if (!m_screens.isEmpty()) m_screens.last()->onShown();
}

void MainWindow::handleAction(const QString& id) {
    if (id == "company.create")   { createCompany();    return; }
    if (id == "company.select")   { selectCompany();    return; }
    if (id == "company.backup")   { backupCompany();    return; }
    if (id == "company.tally")    { openTallyConnect(); return; }
    if (id == "company.tdl")      { openTdlManager();   return; }
    if (id == "company.features") { openFeatures();     return; }
    if (id == "quit")             { confirmQuit();      return; }

    if (id == "master.create") {
        if (!requireCompany()) return;
        auto* m = new MasterTypeScreen(false);
        connect(m, &MasterTypeScreen::activated, this, &MainWindow::handleAction);
        push(m);
        return;
    }
    if (id == "master.alter") {
        if (!requireCompany()) return;
        auto* m = new MasterTypeScreen(true);
        connect(m, &MasterTypeScreen::activated, this, &MainWindow::handleAction);
        push(m);
        return;
    }
    if (id == "master.create.ledger")   { if (requireCompany()) push(new CreateLedgerScreen(m_session.get())); return; }
    if (id == "master.create.cost")     { if (requireCompany()) push(new CostCentreScreen(m_session.get())); return; }
    if (id == "master.create.stkgrp")   { if (requireCompany()) push(new StockGroupScreen(m_session.get())); return; }
    if (id == "master.create.stkitem")  { if (requireCompany()) push(new StockItemScreen(m_session.get())); return; }
    if (id == "master.create.unit")     { if (requireCompany()) push(new UnitScreen(m_session.get())); return; }
    if (id == "master.create.godown")   { if (requireCompany()) push(new GodownScreen(m_session.get())); return; }
    if (id == "master.create.employee") { if (requireCompany()) push(new EmployeeScreen(m_session.get())); return; }

    if (id == "master.alter.ledger")    { if (requireCompany()) push(new LedgerListScreen(m_session.get(), LedgerListScreen::Mode::Alter)); return; }
    if (id == "master.alter.cost")      { if (requireCompany()) push(new StockMasterListScreen(m_session.get(), StockMasterListScreen::Kind::CostCentre)); return; }
    if (id == "master.alter.stkgrp")    { if (requireCompany()) push(new StockMasterListScreen(m_session.get(), StockMasterListScreen::Kind::StockGroup)); return; }
    if (id == "master.alter.stkitem")   { if (requireCompany()) push(new StockMasterListScreen(m_session.get(), StockMasterListScreen::Kind::StockItemAlter)); return; }
    if (id == "master.alter.unit")      { if (requireCompany()) push(new StockMasterListScreen(m_session.get(), StockMasterListScreen::Kind::Unit)); return; }
    if (id == "master.alter.godown")    { if (requireCompany()) push(new StockMasterListScreen(m_session.get(), StockMasterListScreen::Kind::Godown)); return; }
    if (id == "master.alter.employee")  { if (requireCompany()) push(new EmployeeListScreen(m_session.get())); return; }

    if (id == "master.chart")  { if (requireCompany()) push(new ChartOfAccountsScreen(m_session.get())); return; }
    if (id == "rep.ledger")    { if (requireCompany()) push(new LedgerListScreen(m_session.get(), LedgerListScreen::Mode::ViewAccount)); return; }
    if (id == "rep.stockitem") { if (requireCompany()) push(new StockMasterListScreen(m_session.get(), StockMasterListScreen::Kind::StockItemVouchers)); return; }
    if (id == "rep.more" || id == "menu.acctbooks" || id == "menu.stmt" || id == "menu.invbooks" ||
        id == "menu.statutory" || id == "menu.gst" || id == "menu.tds" || id == "menu.banking" ||
        id == "menu.payroll") {
        if (!requireCompany()) return;
        auto kind = DisplayMoreReportsScreen::MenuKind::DisplayMore;
        if (id == "menu.acctbooks")      kind = DisplayMoreReportsScreen::MenuKind::AccountBooks;
        else if (id == "menu.stmt")      kind = DisplayMoreReportsScreen::MenuKind::StatementsOfAccounts;
        else if (id == "menu.invbooks")  kind = DisplayMoreReportsScreen::MenuKind::InventoryBooks;
        else if (id == "menu.statutory") kind = DisplayMoreReportsScreen::MenuKind::StatutoryReports;
        else if (id == "menu.gst")       kind = DisplayMoreReportsScreen::MenuKind::GstReports;
        else if (id == "menu.tds")       kind = DisplayMoreReportsScreen::MenuKind::TdsReports;
        else if (id == "menu.banking")   kind = DisplayMoreReportsScreen::MenuKind::Banking;
        else if (id == "menu.payroll")   kind = DisplayMoreReportsScreen::MenuKind::PayrollReports;
        auto* more = new DisplayMoreReportsScreen(m_session.get(), kind);
        connect(more, &DisplayMoreReportsScreen::activated, this, &MainWindow::handleAction);
        push(more);
        return;
    }
    if (id == "reg.sales")      { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "Sales")); return; }
    if (id == "reg.purchase")   { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "Purchase")); return; }
    if (id == "reg.journal")    { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "Journal")); return; }
    if (id == "reg.payment")    { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "Payment")); return; }
    if (id == "reg.receipt")    { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "Receipt")); return; }
    if (id == "reg.contra")     { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "Contra")); return; }
    if (id == "reg.creditnote") { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "CreditNote")); return; }
    if (id == "reg.debitnote")  { if (requireCompany()) push(new VoucherRegisterScreen(m_session.get(), "DebitNote")); return; }
    if (id == "rep.stock")     { if (requireCompany()) push(new StockSummaryScreen(m_session.get())); return; }
    if (id == "rep.godowns")   { if (requireCompany()) push(new GodownSummaryScreen(m_session.get())); return; }
    if (id == "rep.batches")   { if (requireCompany()) push(new BatchSummaryScreen(m_session.get())); return; }
    if (id == "rep.orders")    { if (requireCompany()) push(new OrderBookScreen(m_session.get(), true)); return; }
    if (id == "rep.porders")   { if (requireCompany()) push(new OrderBookScreen(m_session.get(), false)); return; }
    if (id == "rep.cost")      { if (requireCompany()) push(new CostCentreSummaryScreen(m_session.get())); return; }
    if (id == "rep.ratio")     { if (requireCompany()) push(new RatioAnalysisScreen(m_session.get())); return; }
    if (id == "rep.interest")  { if (requireCompany()) push(new InterestScreen(m_session.get())); return; }
    if (id == "rep.paysheet")  { if (requireCompany()) push(new PaySheetScreen(m_session.get())); return; }
    if (id == "rep.gst")       { if (requireCompany()) push(new GstSummaryScreen(m_session.get())); return; }
    if (id == "rep.gstr1")     { if (requireCompany()) push(new Gstr1Screen(m_session.get())); return; }
    if (id == "rep.gstr2")     { if (requireCompany()) push(new Gstr2ReconcileScreen(m_session.get())); return; }
    if (id == "rep.gstr3b")    { if (requireCompany()) push(new Gstr3bScreen(m_session.get())); return; }
    if (id == "rep.gstr9")     { if (requireCompany()) push(new Gstr9Screen(m_session.get())); return; }
    if (id == "rep.hsn")       { if (requireCompany()) push(new HsnSummaryScreen(m_session.get())); return; }
    if (id == "rep.einv")      { if (requireCompany()) push(new EInvoiceWayBillScreen(m_session.get())); return; }
    if (id == "exchange.online") {
        if (requireCompany()) {
            GstOnlineDialog dlg(m_session.get(), GstOnlineDialog::Target::Gstr1, QString(), this);
            dlg.exec();
        }
        return;
    }
    if (id == "rep.tds")       { if (requireCompany()) push(new TdsSummaryScreen(m_session.get())); return; }
    if (id == "rep.recv")      { if (requireCompany()) push(new OutstandingScreen(m_session.get(), true)); return; }
    if (id == "rep.payb")      { if (requireCompany()) push(new OutstandingScreen(m_session.get(), false)); return; }
    if (id == "rep.cashflow")  { if (requireCompany()) push(new FlowStatementScreen(m_session.get(), false)); return; }
    if (id == "rep.fundsflow") { if (requireCompany()) push(new FlowStatementScreen(m_session.get(), true)); return; }
    if (id == "rep.brs")       { if (requireCompany()) push(new BankReconScreen(m_session.get())); return; }
    if (id == "txn.daybook")   { if (requireCompany()) push(new DayBookScreen(m_session.get())); return; }
    if (id == "rep.tb")        { if (requireCompany()) push(new TrialBalanceScreen(m_session.get())); return; }
    if (id == "rep.pl")        { if (requireCompany()) push(new TwoSidedScreen(m_session.get(), false)); return; }
    if (id == "rep.bs")        { if (requireCompany()) push(new TwoSidedScreen(m_session.get(), true)); return; }

    if (id.startsWith("ledger:")) {
        if (requireCompany()) push(new LedgerAccountScreen(m_session.get(), id.mid(7)));
        return;
    }
    if (id.startsWith("stockitem:")) {
        if (requireCompany()) push(new StockItemVouchersScreen(m_session.get(), id.mid(10)));
        return;
    }

    static const QHash<QString, QString> voucherTypes = {
        {"voucher.contra", "Contra"}, {"voucher.payment", "Payment"},
        {"voucher.receipt", "Receipt"}, {"voucher.journal", "Journal"},
        {"voucher.sales", "Sales"}, {"voucher.purchase", "Purchase"},
        {"voucher.creditnote", "CreditNote"}, {"voucher.debitnote", "DebitNote"},
        {"voucher.salesorder", "SalesOrder"}, {"voucher.purchaseorder", "PurchaseOrder"},
        {"voucher.deliverynote", "DeliveryNote"}, {"voucher.receiptnote", "ReceiptNote"},
        {"voucher.stockjournal", "StockJournal"}, {"voucher.physicalstock", "PhysicalStock"},
        {"txn.vouchers", "Payment"}
    };
    if (voucherTypes.contains(id)) {
        if (requireCompany()) push(new VoucherScreen(m_session.get(), voucherTypes.value(id)));
        return;
    }

    if (id.startsWith("tdl.info:")) {
        QMessageBox::information(this, tr("TDL Extension"),
                                 tr("Custom TDL target \"%1\" invoked.\nMap targets to Balance Sheet, GSTR-1, GSTR-2B, Ratio Analysis, etc. inside your .tdl script.").arg(id.mid(9)));
        return;
    }
    push(new PlaceholderScreen(id));
}

bool MainWindow::requireCompany() {
    if (m_session) return true;
    QMessageBox::information(this, tr("No company"), tr("Please create or select a company first (F3)."));
    return false;
}

void MainWindow::openCompanyMenu() {
    QMenu menu(this);
    menu.addAction(tr("&Select Company...   (F3 / List of Companies)"), this, &MainWindow::selectCompany);
    menu.addAction(tr("&Create Company..."), this, [this] { createCompany(); });
    menu.addAction(tr("&Tally Connect / Sync..."), this, [this] { openTallyConnect(); });
    menu.addSeparator();
    QAction* backupAct = menu.addAction(tr("&Backup Company...   (Alt+Y)"), this, &MainWindow::backupCompany);
    QAction* shutAct   = menu.addAction(tr("S&hut Company"), this, &MainWindow::shutCompany);
    backupAct->setEnabled(m_session != nullptr);
    shutAct->setEnabled(m_session != nullptr);

    const QPoint pos = m_companyMenuBtn->mapToGlobal(QPoint(0, m_companyMenuBtn->height()));
    menu.exec(pos);
}

void MainWindow::openGoTo() {
    GoToDialog dlg(m_session.get(), this);
    if (dlg.exec() == QDialog::Accepted && !dlg.selectedAction().isEmpty()) {
        handleAction(dlg.selectedAction());
    }
}

void MainWindow::changeCurrentDate() {
    if (!requireCompany()) return;
    const QDate ref = m_session->lastVoucherDate.isValid() ? m_session->lastVoucherDate : QDate::currentDate();
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Current Date (F2)"),
        tr("Enter date (e.g. 5, 5-2, or 05-02-2027):"),
        QLineEdit::Normal, ref.toString("dd-MM-yyyy"), &ok);
    if (!ok) return;
    QDate parsed;
    if (!core::parseVoucherDate(text, ref, &parsed)) {
        QMessageBox::warning(this, tr("Current Date"), tr("Invalid date format."));
        return;
    }
    m_session->lastVoucherDate = parsed;
    m_gateway->refreshInfo();
}

void MainWindow::changePeriod() {
    if (!requireCompany()) return;
    if (!m_session->periodFrom.isValid() || !m_session->periodTo.isValid()) {
        const int y = core::fyStartYear(QDate::currentDate());
        m_session->periodFrom = QDate(y, 4, 1);
        m_session->periodTo = QDate(y + 1, 3, 31);
    }
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Change Period (Alt+F2)"));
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
        QMessageBox::warning(this, tr("Change Period"), tr("Enter valid From and To dates (From <= To)."));
        return;
    }
    m_session->periodFrom = f;
    m_session->periodTo = t;
    m_gateway->refreshInfo();
    if (!m_screens.isEmpty()) m_screens.last()->onShown();
}

void MainWindow::openFeatures() {
    if (!requireCompany()) return;
    FeaturesDialog dlg(m_session.get(), this);
    if (dlg.exec() != QDialog::Accepted) return;
    switch (dlg.requestedAction()) {
        case FeaturesDialog::ChangeDate:   changeCurrentDate(); break;
        case FeaturesDialog::ChangePeriod: changePeriod();      break;
        case FeaturesDialog::Backup:       backupCompany();     break;
        case FeaturesDialog::None:         break;
    }
}

void MainWindow::openHelp() {
    QMenu menu(this);
    menu.addAction(tr("&TDLs && Add-ons...   (Ctrl+Alt+T)"), this, &MainWindow::openTdlManager);
    menu.addAction(tr("&Keyboard Shortcuts   (F1)"), this, [this] {
        ShortcutsHelpDialog dlg(this);
        dlg.exec();
    });
    if (m_helpBtn) menu.exec(m_helpBtn->mapToGlobal(QPoint(0, m_helpBtn->height())));
    else {
        ShortcutsHelpDialog dlg(this);
        dlg.exec();
    }
}

void MainWindow::openTdlManager() {
    TdlDialog dlg(m_session.get(), this);
    connect(&dlg, &TdlDialog::tdlsChanged, this, [this] {
        m_gateway->rebuildMenu();
        refreshChrome();
    });
    dlg.exec();
}

void MainWindow::openExchangeMenu() {
    QMenu menu(this);
    menu.addAction(tr("&Online Upload (GSTR-1 / 3B / e-Invoice / EWB)..."), this, [this] { handleAction("exchange.online"); });
    menu.addSeparator();
    menu.addAction(tr("GSTR-&1 Return & JSON Upload"),   this, [this] { handleAction("rep.gstr1"); });
    menu.addAction(tr("GSTR-&2A / 2B Reconciliation"),    this, [this] { handleAction("rep.gstr2"); });
    menu.addAction(tr("GSTR-&3B Return & JSON Upload"),  this, [this] { handleAction("rep.gstr3b"); });
    menu.addAction(tr("GSTR-&9 Annual Summary"),          this, [this] { handleAction("rep.gstr9"); });
    menu.addAction(tr("&e-Invoice & e-Way Bill Register"),this, [this] { handleAction("rep.einv"); });
    menu.addSeparator();
    menu.addAction(tr("&TallyPrime Live Sync (Port 9000)..."), this, [this] { openTallyConnect(); });
    if (m_syncBtn) menu.exec(m_syncBtn->mapToGlobal(QPoint(0, m_syncBtn->height())));
    else           menu.exec(QCursor::pos());
}

void MainWindow::openDataMenu() {
    QMenu menu(this);
    menu.addAction(tr("&Backup Company..."), this, &MainWindow::backupCompany);
    menu.addAction(tr("&Restore / Select Company...   (F3)"), this, &MainWindow::selectCompany);
    menu.addAction(tr("&Change Period...   (Alt+F2)"), this, &MainWindow::changePeriod);
    menu.addAction(tr("&Company Data Path..."), this, [this] {
        if (!m_session) return;
        QMessageBox::information(this, tr("Company Data Path"),
                                 tr("Company folder:\n%1\n\nAll files are AES-256 encrypted SQLCipher databases.").arg(m_session->dir()));
    });
    if (m_dataBtn) menu.exec(m_dataBtn->mapToGlobal(QPoint(0, m_dataBtn->height())));
    else           menu.exec(QCursor::pos());
}

void MainWindow::openImportMenu() {
    QMenu menu(this);
    menu.addAction(tr("&TallyPrime Live Sync (Port 9000)..."), this, [this] { openTallyConnect(); });
    menu.addAction(tr("Import Tally &XML File..."), this, [this] { openTallyConnect(); });
    QAction* g2 = menu.addAction(tr("&GSTR-2A / 2B JSON Reconciliation..."), this, [this] { handleAction("rep.gstr2"); });
    g2->setEnabled(m_session != nullptr);
    if (m_importBtn) menu.exec(m_importBtn->mapToGlobal(QPoint(0, m_importBtn->height())));
    else             menu.exec(QCursor::pos());
}

void MainWindow::openShareMenu() {
    QMenu menu(this);
    QAction* expAct = menu.addAction(tr("&Export Current Screen (PDF / CSV)...   (Alt+E)"), this, &MainWindow::triggerTopExport);
    QAction* prtAct = menu.addAction(tr("&Print Current Screen / Voucher...   (Alt+P)"), this, &MainWindow::triggerTopPrint);
    expAct->setEnabled(!m_screens.isEmpty() && m_screens.last()->canExport());
    prtAct->setEnabled(!m_screens.isEmpty() && m_screens.last()->canPrint());
    menu.addSeparator();
    menu.addAction(tr("&Open Encrypted Data Folder"), this, [this] {
        if (m_session) QDesktopServices::openUrl(QUrl::fromLocalFile(m_session->dir()));
    });
    menu.addAction(tr("&Backup Encrypted Copy..."), this, &MainWindow::backupCompany);
    if (m_shareBtn) menu.exec(m_shareBtn->mapToGlobal(QPoint(0, m_shareBtn->height())));
    else            menu.exec(QCursor::pos());
}

void MainWindow::openTallyConnect(const QString& initialDir, const QString& initialCompany) {
    TallyConnectDialog dlg(m_session.get(), this, initialDir, initialCompany);
    connect(&dlg, &TallyConnectDialog::companyCreatedOrUpdated, this, [this] { syncSessionUi(); });
    dlg.exec();
}

void MainWindow::triggerTopExport() {
    if (!m_screens.isEmpty() && m_screens.last()->canExport()) m_screens.last()->triggerExport();
}

void MainWindow::triggerTopPrint() {
    if (!m_screens.isEmpty() && m_screens.last()->canPrint()) m_screens.last()->triggerPrint();
}

void MainWindow::createCompany(const QString& defaultParentDir) {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Create Company"), tr("Company name:"),
                                               QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) return;

    const QString parentDir = QFileDialog::getExistingDirectory(this,
        tr("Where should the company data folder be created?"), defaultParentDir);
    if (parentDir.isEmpty()) return;

    const QString pw1 = QInputDialog::getText(this, tr("Create Company"),
        tr("Choose a password (min 6 characters).\nThe data is encrypted with it. If you forget it, the data CANNOT be recovered."),
        QLineEdit::Password, QString(), &ok);
    if (!ok) return;
    const QString pw2 = QInputDialog::getText(this, tr("Create Company"), tr("Type the password again:"),
                                              QLineEdit::Password, QString(), &ok);
    if (!ok) return;
    if (pw1 != pw2) { QMessageBox::warning(this, tr("Create Company"), tr("The passwords do not match.")); return; }

    const QString dir = QDir(parentDir).filePath(storage::CompanyFolder::safeFolderName(name));
    QString err;
    auto session = storage::CompanySession::create(dir, name, pw1, &err);
    if (!session) { QMessageBox::warning(this, tr("Create Company"), err); return; }
    m_session = std::move(session);
    popToGateway();
    syncSessionUi();
}

void MainWindow::openCompanyFromDir(const QString& dir) {
    bool ok = false;
    const QString pw = QInputDialog::getText(this, tr("Select Company"), tr("Company password:"),
                                             QLineEdit::Password, QString(), &ok);
    if (!ok) return;

    QString err;
    auto session = storage::CompanySession::open(dir, pw, &err);
    if (!session) { QMessageBox::warning(this, tr("Select Company"), err); return; }
    m_session = std::move(session);
    popToGateway();
    syncSessionUi();
}

void MainWindow::selectCompany() {
    auto* sc = new SelectCompanyScreen;
    connect(sc, &SelectCompanyScreen::openZBooksCompany, this, &MainWindow::openCompanyFromDir);
    connect(sc, &SelectCompanyScreen::createZBooksCompany, this, &MainWindow::createCompany);
    connect(sc, &SelectCompanyScreen::openTallyCompany, this, [this](const QString& tallyDir, const QString& cname) {
        openTallyConnect(tallyDir, cname);
    });
    push(sc);
}

void MainWindow::shutCompany() {
    if (!m_session) return;
    if (m_screens.size() > 1 && !m_screens.last()->confirmClose()) return;
    m_session.reset();
    popToGateway();
    syncSessionUi();
}

void MainWindow::backupCompany() {
    if (!requireCompany()) return;
    const QString parent = QFileDialog::getExistingDirectory(this, tr("Where should the backup be saved?"));
    if (parent.isEmpty()) return;
    const QString name = storage::CompanyFolder::safeFolderName(m_session->manifest().companyName) +
                         "-backup-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    const QString dest = QDir(parent).filePath(name);
    QString err;
    if (!m_session->backupTo(dest, &err)) { QMessageBox::warning(this, tr("Backup"), err); return; }
    QMessageBox::information(this, tr("Backup"),
        tr("Backup saved to:\n%1\n\nIt is encrypted with the same password. To restore, use Select Company and choose that folder.").arg(dest));
}

void MainWindow::confirmQuit() {
    const auto r = QMessageBox::question(this, tr("Quit"), tr("Do you want to quit ZBooks?"),
                                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (r == QMessageBox::Yes) close();
}
