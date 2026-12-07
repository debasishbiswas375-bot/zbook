#include "ui/TdlDialog.h"
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include "storage/CompanySession.h"

QString TdlDialog::registryPath(storage::CompanySession* session) {
    if (session) return session->dir() + QStringLiteral("/tdls.json");
    return QDir::homePath() + QStringLiteral("/.zbooks_tdls.json");
}

TdlDialog::TdlDialog(storage::CompanySession* session, QWidget* parent)
    : QDialog(parent), m_regPath(registryPath(session)) {
    setWindowTitle(tr("TDLs & Add-ons Manager"));
    setMinimumSize(720, 480);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 10);
    root->setSpacing(8);

    auto* hdr = new QLabel(tr("TDLs & Add-ons  —  Manage Local TDL Extensions (.tdl / .txt)"));
    hdr->setObjectName("gatewayHeader");
    root->addWidget(hdr);

    auto* hint = new QLabel(tr("Loaded TDLs automatically inject custom Gateway / Display Report menu items and right-sidebar Buttons."));
    hint->setContentsMargins(14, 2, 14, 2);
    hint->setWordWrap(true);
    root->addWidget(hint);

    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({tr("Add-on Name"), tr("Status"), tr("Menus"), tr("Buttons"), tr("File Path")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    root->addWidget(m_table, 2);

    m_inspector = new QTextEdit;
    m_inspector->setReadOnly(true);
    m_inspector->setMinimumHeight(130);
    m_inspector->setPlaceholderText(tr("Select an add-on above to inspect parsed TDL Menus, Buttons, UDFs, or Warnings."));
    root->addWidget(m_inspector, 1);

    auto* btnRow = new QHBoxLayout;
    btnRow->setContentsMargins(12, 0, 12, 0);
    auto* addBtn    = new QPushButton(tr("Install TDL File..."));
    auto* sampleBtn = new QPushButton(tr("Install Sample GST TDL"));
    auto* toggleBtn = new QPushButton(tr("Enable / Disable"));
    auto* remBtn    = new QPushButton(tr("Unload / Remove"));
    auto* closeBtn  = new QPushButton(tr("Close"));
    closeBtn->setDefault(true);
    btnRow->addWidget(addBtn);
    btnRow->addWidget(sampleBtn);
    btnRow->addWidget(toggleBtn);
    btnRow->addWidget(remBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    m_addons = core::loadTdlRegistry(m_regPath);
    reloadTable();

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &TdlDialog::updateInspector);
    connect(addBtn, &QPushButton::clicked, this, &TdlDialog::installFile);
    connect(sampleBtn, &QPushButton::clicked, this, &TdlDialog::installSample);
    connect(toggleBtn, &QPushButton::clicked, this, &TdlDialog::toggleSelected);
    connect(remBtn, &QPushButton::clicked, this, &TdlDialog::removeSelected);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

void TdlDialog::reloadTable() {
    m_table->setRowCount(0);
    for (const core::TdlAddon& a : m_addons) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        m_table->setItem(r, 0, new QTableWidgetItem(a.name));
        m_table->setItem(r, 1, new QTableWidgetItem(a.enabled ? tr("Loaded") : tr("Disabled")));
        m_table->setItem(r, 2, new QTableWidgetItem(QString::number(a.menus.size())));
        m_table->setItem(r, 3, new QTableWidgetItem(QString::number(a.buttons.size())));
        m_table->setItem(r, 4, new QTableWidgetItem(a.filePath));
    }
    if (!m_addons.isEmpty()) m_table->selectRow(0);
    else m_inspector->clear();
}

void TdlDialog::installFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Tally TDL / Add-on File"), QString(),
        tr("Tally TDL Files (*.tdl *.txt *.tcp);;All Files (*)"));
    if (path.isEmpty()) return;

    QString err;
    core::TdlAddon addon = core::parseTdlFile(path, &err);
    if (!err.isEmpty()) { QMessageBox::warning(this, tr("Install TDL"), err); return; }
    if (addon.isBinaryTcp) {
        QMessageBox::information(this, tr("Compiled TCP Notice"),
            tr("This looks like a compiled Tally .tcp binary. Only Tally Solutions' runtime can execute .tcp binaries.\n"
               "Please load the plain-text .tdl / .txt source file if you want ZBooks to activate its menus and buttons."));
    }
    for (core::TdlAddon& existing : m_addons) {
        if (existing.filePath.compare(path, Qt::CaseInsensitive) == 0) {
            existing = addon;
            core::saveTdlRegistry(m_regPath, m_addons);
            reloadTable();
            emit tdlsChanged();
            return;
        }
    }
    m_addons.push_back(addon);
    core::saveTdlRegistry(m_regPath, m_addons);
    reloadTable();
    emit tdlsChanged();
}

void TdlDialog::installSample() {
    const QString samplePath = QFileInfo(m_regPath).dir().filePath(QStringLiteral("sample_gst_shortcuts.tdl"));
    QFile f(samplePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Sample TDL"), f.errorString());
        return;
    }
    f.write(core::sampleTdlScript().toUtf8());
    f.close();

    QString err;
    core::TdlAddon addon = core::parseTdlFile(samplePath, &err);
    if (!err.isEmpty()) { QMessageBox::warning(this, tr("Sample TDL"), err); return; }

    for (core::TdlAddon& existing : m_addons) {
        if (existing.filePath == samplePath) {
            existing = addon;
            core::saveTdlRegistry(m_regPath, m_addons);
            reloadTable();
            emit tdlsChanged();
            return;
        }
    }
    m_addons.push_back(addon);
    core::saveTdlRegistry(m_regPath, m_addons);
    reloadTable();
    emit tdlsChanged();
}

void TdlDialog::toggleSelected() {
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_addons.size()) return;
    m_addons[row].enabled = !m_addons[row].enabled;
    core::saveTdlRegistry(m_regPath, m_addons);
    reloadTable();
    m_table->selectRow(row);
    emit tdlsChanged();
}

void TdlDialog::removeSelected() {
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_addons.size()) return;
    m_addons.removeAt(row);
    core::saveTdlRegistry(m_regPath, m_addons);
    reloadTable();
    emit tdlsChanged();
}

void TdlDialog::updateInspector() {
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_addons.size()) { m_inspector->clear(); return; }
    const core::TdlAddon& a = m_addons[row];
    QString out;
    out += tr("File: %1  (%2 lines)\n").arg(a.filePath).arg(a.lineCount);
    if (!a.warnings.isEmpty()) out += tr("Warnings:\n  - %1\n").arg(a.warnings.join("\n  - "));
    if (!a.menus.isEmpty()) {
        out += tr("Injected Menus (%1):\n").arg(a.menus.size());
        for (const auto& m : a.menus)
            out += QString("  [%1] %2 -> %3\n").arg(m.targetMenu, m.title, m.actionId);
    }
    if (!a.buttons.isEmpty()) {
        out += tr("Injected Right-Bar Buttons (%1):\n").arg(a.buttons.size());
        for (const auto& b : a.buttons)
            out += QString("  [%1] %2: %3 -> %4\n").arg(b.targetForm, b.keyLabel, b.title, b.actionId);
    }
    if (!a.udfs.isEmpty()) {
        out += tr("System UDF Fields (%1):\n").arg(a.udfs.size());
        for (const auto& u : a.udfs)
            out += QString("  %1 (%2 #%3)\n").arg(u.name, u.dataType).arg(u.index);
    }
    m_inspector->setPlainText(out);
}
