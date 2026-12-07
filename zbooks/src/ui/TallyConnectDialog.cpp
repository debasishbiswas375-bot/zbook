#include "ui/TallyConnectDialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSharedPointer>
#include <QTabWidget>
#include <QTcpSocket>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include "core/FinancialYear.h"
#include "storage/CompanySession.h"

TallyConnectDialog::TallyConnectDialog(storage::CompanySession* session, QWidget* parent,
                                       const QString& initialDir, const QString& initialTallyCompany)
    : QDialog(parent), m_session(session), m_net(new QNetworkAccessManager(this)) {
    setWindowTitle(tr("Tally Connect — Sync & Import"));
    setMinimumSize(680, 580);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 10);
    v->setSpacing(8);

    auto* hdr = new QLabel(tr("Connect with TallyPrime / Tally XML Data"));
    hdr->setObjectName("gatewayHeader");
    v->addWidget(hdr);

    auto* note = new QLabel(tr("Note: TallyPrime .1800/.900 files are proprietary binary files and cannot be edited directly offline.\n"
                               "Open the company in TallyPrime (port 9000) for Live Sync, or export XML from Tally to import below."));
    note->setWordWrap(true);
    note->setContentsMargins(14, 4, 14, 2);
    v->addWidget(note);

    m_tabs = new QTabWidget;
    m_tabs->setContentsMargins(10, 0, 10, 0);

    // ---- Tab 1: Live TallyPrime Sync ----
    auto* liveTab = new QWidget;
    auto* lv = new QVBoxLayout(liveTab);
    lv->setContentsMargins(12, 10, 12, 10);
    lv->setSpacing(10);

    auto* form = new QFormLayout;
    auto* urlRow = new QHBoxLayout;
    m_urlEdit = new QLineEdit("http://localhost:9000");
    auto* testBtn = new QPushButton(tr("Detect Open Companies"));
    urlRow->addWidget(m_urlEdit, 1);
    urlRow->addWidget(testBtn);
    form->addRow(tr("TallyPrime Server URL:"), urlRow);

    m_companyCombo = new QComboBox;
    m_companyCombo->setEditable(true);
    m_companyCombo->setPlaceholderText(tr("Click 'Detect Open Companies' or type exact Tally company name"));
    form->addRow(tr("Tally Company Name:"), m_companyCombo);

    const int fy = core::fyStartYear(QDate::currentDate());
    const QDate defFrom = (m_session && m_session->periodFrom.isValid()) ? m_session->periodFrom : QDate(fy, 4, 1);
    const QDate defTo   = (m_session && m_session->periodTo.isValid()) ? m_session->periodTo : QDate(fy + 1, 3, 31);
    auto* dateRow = new QHBoxLayout;
    m_fromDate = new QLineEdit(defFrom.toString("dd-MM-yyyy"));
    m_toDate   = new QLineEdit(defTo.toString("dd-MM-yyyy"));
    dateRow->addWidget(new QLabel(tr("From:")));
    dateRow->addWidget(m_fromDate);
    dateRow->addWidget(new QLabel(tr("To:")));
    dateRow->addWidget(m_toDate);
    form->addRow(tr("Voucher Period:"), dateRow);

    m_chkMasters = new QCheckBox(tr("Import Masters (Groups, Ledgers, Units, Stock Groups, Stock Items)"));
    m_chkMasters->setChecked(true);
    m_chkVouchers = new QCheckBox(tr("Import Transactions (Day Book Vouchers for period)"));
    m_chkVouchers->setChecked(true);
    form->addRow(QString(), m_chkMasters);
    form->addRow(QString(), m_chkVouchers);
    lv->addLayout(form);

    auto* syncRow = new QHBoxLayout;
    m_liveStatus = new QLabel(tr("Status: Not checked yet"));
    m_syncBtn = new QPushButton(tr("Sync Now from TallyPrime"));
    syncRow->addWidget(m_liveStatus, 1);
    syncRow->addWidget(m_syncBtn);
    lv->addLayout(syncRow);
    lv->addStretch(1);
    m_tabs->addTab(liveTab, tr("Live TallyPrime Sync (Port 9000)"));

    // ---- Tab 2: Folder Scanner (e.g. D:\AAA) & XML File Import ----
    auto* fileTab = new QWidget;
    auto* fv = new QVBoxLayout(fileTab);
    fv->setContentsMargins(12, 10, 12, 10);
    fv->setSpacing(8);

    auto* dirRow = new QHBoxLayout;
    const QString defaultDir = !initialDir.isEmpty() && QDir(initialDir).exists()
        ? initialDir
        : (QDir("D:/AAA").exists() ? QStringLiteral("D:/AAA")
           : (QDir("D:/202621").exists() ? QStringLiteral("D:/") : QDir::homePath()));
    m_folderEdit = new QLineEdit(defaultDir);
    auto* browseDirBtn = new QPushButton(tr("Browse..."));
    auto* scanBtn = new QPushButton(tr("Scan Folder"));
    dirRow->addWidget(new QLabel(tr("Tally Folder:")));
    dirRow->addWidget(m_folderEdit, 1);
    dirRow->addWidget(browseDirBtn);
    dirRow->addWidget(scanBtn);
    fv->addLayout(dirRow);

    auto* listsRow = new QHBoxLayout;
    auto* g1 = new QGroupBox(tr("Tally Company Folders (.1800 / .900)"));
    auto* g1v = new QVBoxLayout(g1);
    m_tallyDirsList = new QListWidget;
    auto* g1Hint = new QLabel(tr("Open these folders in TallyPrime, then use Live Sync or export to XML."));
    g1Hint->setWordWrap(true);
    g1v->addWidget(m_tallyDirsList);
    g1v->addWidget(g1Hint);

    auto* g2 = new QGroupBox(tr("Exported Tally XML Files (*.xml)"));
    auto* g2v = new QVBoxLayout(g2);
    m_xmlFilesList = new QListWidget;
    auto* xmlBtnRow = new QHBoxLayout;
    auto* importSelBtn = new QPushButton(tr("Import Selected XML"));
    auto* browseXmlBtn = new QPushButton(tr("Pick Any XML File..."));
    xmlBtnRow->addWidget(importSelBtn);
    xmlBtnRow->addWidget(browseXmlBtn);
    g2v->addWidget(m_xmlFilesList);
    g2v->addLayout(xmlBtnRow);

    listsRow->addWidget(g1, 1);
    listsRow->addWidget(g2, 1);
    fv->addLayout(listsRow, 1);
    m_tabs->addTab(fileTab, tr("Tally Folder & XML Import"));

    auto* tabWrap = new QWidget;
    auto* twv = new QVBoxLayout(tabWrap);
    twv->setContentsMargins(12, 0, 12, 0);
    twv->addWidget(m_tabs);
    v->addWidget(tabWrap, 1);

    m_log = new QTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(130);
    m_log->setPlaceholderText(tr("Import / sync results will appear here..."));
    auto* logWrap = new QWidget;
    auto* lw = new QVBoxLayout(logWrap);
    lw->setContentsMargins(12, 0, 12, 0);
    lw->addWidget(m_log);
    v->addWidget(logWrap);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Close);
    box->setContentsMargins(12, 0, 12, 0);
    v->addWidget(box);

    connect(testBtn, &QPushButton::clicked, this, &TallyConnectDialog::testConnection);
    connect(m_syncBtn, &QPushButton::clicked, this, &TallyConnectDialog::syncLive);
    connect(scanBtn, &QPushButton::clicked, this, &TallyConnectDialog::scanFolder);
    connect(browseDirBtn, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Select Tally Data Folder"), m_folderEdit->text());
        if (!d.isEmpty()) { m_folderEdit->setText(d); scanFolder(); }
    });
    connect(importSelBtn, &QPushButton::clicked, this, &TallyConnectDialog::importSelectedXml);
    connect(browseXmlBtn, &QPushButton::clicked, this, &TallyConnectDialog::browseAndImportXml);
    connect(m_tallyDirsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
        const QString cname = it->data(Qt::UserRole + 1).toString();
        if (!cname.isEmpty()) m_companyCombo->setCurrentText(cname);
        m_tabs->setCurrentIndex(0);
        testConnection();
    });
    connect(m_xmlFilesList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { importSelectedXml(); });
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    scanFolder();
    if (!initialTallyCompany.isEmpty()) {
        m_companyCombo->setCurrentText(initialTallyCompany);
        testConnection();
    }
}

void TallyConnectDialog::postTallyXml(const QString& url, const QByteArray& body,
                                      std::function<void(const QByteArray&, const QString&)> onDone) {
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, "text/xml; charset=utf-8");
    req.setRawHeader("Accept-Encoding", "identity");
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    req.setTransferTimeout(60000);
    QNetworkReply* reply = m_net->post(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, url, body, reply, onDone]() {
        const QByteArray data = reply->readAll();
        const QString err = (reply->error() == QNetworkReply::NoError) ? QString() : reply->errorString();
        reply->deleteLater();

        // Fallback for TallyPrime's HTTP server when Qt's built-in gzip decoder fails
        if (!err.isEmpty() && err.contains("Decompress", Qt::CaseInsensitive)) {
            const QUrl u(url);
            const QString host = u.host().isEmpty() ? QStringLiteral("localhost") : u.host();
            const quint16 port = quint16(u.port(9000));
            const QString path = u.path().isEmpty() ? QStringLiteral("/") : u.path();

            auto* sock = new QTcpSocket(this);
            auto rawBuf = QSharedPointer<QByteArray>::create();
            connect(sock, &QTcpSocket::connected, this, [sock, host, port, path, body]() {
                QByteArray httpReq =
                    "POST " + path.toUtf8() + " HTTP/1.1\r\n"
                    "Host: " + host.toUtf8() + ":" + QByteArray::number(port) + "\r\n"
                    "Content-Type: text/xml; charset=utf-8\r\n"
                    "Accept-Encoding: identity\r\n"
                    "Connection: close\r\n"
                    "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
                sock->write(httpReq);
            });
            connect(sock, &QTcpSocket::readyRead, this, [sock, rawBuf]() {
                rawBuf->append(sock->readAll());
            });
            connect(sock, &QTcpSocket::disconnected, this, [sock, rawBuf, onDone]() {
                sock->deleteLater();
                const int sep = rawBuf->indexOf("\r\n\r\n");
                if (sep < 0) {
                    onDone({}, tr("Empty or invalid HTTP response from TallyPrime."));
                    return;
                }
                const QByteArray hdr = rawBuf->left(sep).toLower();
                QByteArray payload = rawBuf->mid(sep + 4);
                if (hdr.contains("transfer-encoding: chunked")) {
                    QByteArray decoded;
                    int pos = 0;
                    while (pos < payload.size()) {
                        const int crlf = payload.indexOf("\r\n", pos);
                        if (crlf < 0) break;
                        bool ok = false;
                        const int chunkLen = payload.mid(pos, crlf - pos).trimmed().toInt(&ok, 16);
                        if (!ok || chunkLen <= 0) break;
                        pos = crlf + 2;
                        decoded.append(payload.mid(pos, chunkLen));
                        pos += chunkLen + 2;
                    }
                    if (!decoded.isEmpty()) payload = decoded;
                }
                onDone(payload, QString());
            });
            connect(sock, &QTcpSocket::errorOccurred, this, [sock, rawBuf, onDone](QAbstractSocket::SocketError) {
                if (rawBuf->isEmpty()) {
                    const QString serr = sock->errorString();
                    sock->deleteLater();
                    onDone({}, serr);
                }
            });
            sock->connectToHost(host, port);
            return;
        }
        onDone(data, err);
    });
}

void TallyConnectDialog::testConnection() {
    const QString url = m_urlEdit->text().trimmed();
    m_liveStatus->setText(tr("Connecting to %1...").arg(url));
    postTallyXml(url, core::tallyLoadedCompaniesRequestXml(), [this](const QByteArray& data, const QString& err) {
        if (!err.isEmpty()) {
            m_liveStatus->setText(tr("Cannot reach TallyPrime (%1)").arg(err));
            m_log->append(tr("[Live Sync] Failed to connect: %1\n"
                             "Make sure TallyPrime is running and Help -> Settings -> Connectivity -> Client/Server port is 9000.").arg(err));
            return;
        }
        const QStringList cos = core::parseTallyCompanyListXml(data);
        m_companyCombo->clear();
        m_companyCombo->addItems(cos);
        if (cos.isEmpty()) {
            m_liveStatus->setText(tr("Connected, but no company is open in TallyPrime."));
            m_log->append(tr("[Live Sync] TallyPrime responded, no loaded company found. Open a company in TallyPrime first."));
        } else {
            m_liveStatus->setText(tr("Connected! %1 open company(s) detected.").arg(cos.size()));
            m_log->append(tr("[Live Sync] Open Tally companies: %1").arg(cos.join(", ")));
        }
    });
}

void TallyConnectDialog::syncLive() {
    if (!m_session) {
        QMessageBox::information(this, windowTitle(), tr("Please create or select a ZBooks company first (F3) to import into."));
        return;
    }
    const QString url = m_urlEdit->text().trimmed();
    const QString company = m_companyCombo->currentText().trimmed();
    if (company.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Enter or detect the Tally company name first."));
        return;
    }

    QDate f, t;
    const QDate ref = QDate::currentDate();
    if (!core::parseVoucherDate(m_fromDate->text(), ref, &f) ||
        !core::parseVoucherDate(m_toDate->text(), ref, &t) || f > t) {
        QMessageBox::warning(this, windowTitle(), tr("Enter valid From and To dates."));
        return;
    }

    m_syncBtn->setEnabled(false);
    auto runVouchers = [this, url, company, f, t]() {
        if (!m_chkVouchers->isChecked()) {
            m_syncBtn->setEnabled(true);
            return;
        }
        m_liveStatus->setText(tr("Fetching Day Book vouchers..."));
        postTallyXml(url, core::tallyDayBookRequestXml(company, f, t), [this](const QByteArray& data, const QString& err) {
            m_syncBtn->setEnabled(true);
            if (!err.isEmpty()) {
                m_liveStatus->setText(tr("Day Book sync failed: %1").arg(err));
                m_log->append(tr("[Day Book Error] %1").arg(err));
                return;
            }
            importXmlPayload(data, tr("TallyPrime Day Book"));
            m_liveStatus->setText(tr("Live sync completed."));
        });
    };

    if (m_chkMasters->isChecked()) {
        m_liveStatus->setText(tr("Fetching Masters (List of Accounts)..."));
        postTallyXml(url, core::tallyMastersRequestXml(company), [this, runVouchers](const QByteArray& data, const QString& err) {
            if (!err.isEmpty()) {
                m_syncBtn->setEnabled(true);
                m_liveStatus->setText(tr("Masters sync failed: %1").arg(err));
                m_log->append(tr("[Masters Error] %1").arg(err));
                return;
            }
            importXmlPayload(data, tr("TallyPrime Masters"));
            runVouchers();
        });
    } else {
        runVouchers();
    }
}

void TallyConnectDialog::scanFolder() {
    m_tallyDirsList->clear();
    m_xmlFilesList->clear();

    const QDir root(m_folderEdit->text().trimmed());
    if (!root.exists()) return;

    auto checkDir = [&](const QDir& d, int depth) {
        const bool isTallyBin = !d.entryList({"*.1800", "*.900"}, QDir::Files).isEmpty();
        if (isTallyBin) {
            const QString cname = core::readTallyCompanyName(d.absolutePath());
            const QString rel = root.relativeFilePath(d.absolutePath());
            const QString num = rel.isEmpty() || rel == "." ? d.dirName() : rel;
            const QString label = cname.isEmpty()
                ? QString("%1   [%2]").arg(num, d.absolutePath())
                : QString("%1   (%2)").arg(cname, num);
            auto* it = new QListWidgetItem(label);
            it->setData(Qt::UserRole, d.absolutePath());
            it->setData(Qt::UserRole + 1, cname);
            m_tallyDirsList->addItem(it);
        }
        for (const QFileInfo& xf : d.entryInfoList({"*.xml"}, QDir::Files, QDir::Name)) {
            auto* li = new QListWidgetItem(root.relativeFilePath(xf.absoluteFilePath()));
            li->setData(Qt::UserRole, xf.absoluteFilePath());
            m_xmlFilesList->addItem(li);
        }
        if (depth >= 2 || isTallyBin) return;
    };

    checkDir(root, 0);
    for (const QFileInfo& sd1 : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QDir d1(sd1.absoluteFilePath());
        checkDir(d1, 1);
        if (d1.entryList({"*.1800", "*.900"}, QDir::Files).isEmpty()) {
            for (const QFileInfo& sd2 : d1.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
                checkDir(QDir(sd2.absoluteFilePath()), 2);
            }
        }
    }
}

void TallyConnectDialog::importSelectedXml() {
    QListWidgetItem* cur = m_xmlFilesList->currentItem();
    if (!cur) return;
    const QString path = cur->data(Qt::UserRole).toString();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, windowTitle(), tr("Cannot read file:\n%1").arg(path));
        return;
    }
    importXmlPayload(f.readAll(), path);
}

void TallyConnectDialog::browseAndImportXml() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Select Tally XML File"),
                                                      m_folderEdit->text(), tr("XML Files (*.xml)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, windowTitle(), tr("Cannot read file:\n%1").arg(path));
        return;
    }
    importXmlPayload(f.readAll(), path);
}

void TallyConnectDialog::importXmlPayload(const QByteArray& xml, const QString& sourceLabel) {
    if (!m_session) {
        QMessageBox::information(this, windowTitle(), tr("Please create or select a ZBooks company first (F3)."));
        return;
    }
    const core::TallyImportResult res = core::importTallyXml(*m_session, xml);
    appendSummary(sourceLabel, res);
    emit companyCreatedOrUpdated();
}

void TallyConnectDialog::appendSummary(const QString& source, const core::TallyImportResult& r) {
    m_log->append(tr("[%1] Imported: %2 ledger(s), %3 unit(s), %4 stock group(s), %5 stock item(s), %6 voucher(s)%7")
        .arg(source)
        .arg(r.ledgersImported)
        .arg(r.unitsImported)
        .arg(r.stockGroupsImported)
        .arg(r.stockItemsImported)
        .arg(r.vouchersImported)
        .arg(r.vouchersSkipped > 0 ? tr(" (%1 skipped)").arg(r.vouchersSkipped) : QString()));
    for (const QString& w : r.warnings) m_log->append("  - " + w);
}
