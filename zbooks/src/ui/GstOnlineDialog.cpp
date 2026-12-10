#include "ui/GstOnlineDialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTabWidget>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include "core/Books.h"
#include "core/FinancialYear.h"
#include "core/GstExport.h"
#include "core/Money.h"
#include "storage/CompanySession.h"

namespace {
QString pickJsonString(const QJsonObject& o, const QStringList& keys) {
    for (const QString& k : keys) {
        if (o.contains(k) && o.value(k).isString()) return o.value(k).toString();
        if (o.contains(k) && o.value(k).isDouble()) return QString::number(qint64(o.value(k).toDouble()));
    }
    if (o.value("data").isObject()) return pickJsonString(o.value("data").toObject(), keys);
    return {};
}
} // namespace

GstOnlineDialog::GstOnlineDialog(storage::CompanySession* session, Target initialTarget,
                                 const QString& voucherId, QWidget* parent)
    : QDialog(parent), m_session(session), m_net(new QNetworkAccessManager(this)) {
    setWindowTitle(tr("GST Portal — Online Upload & e-Invoice / e-Way Bill"));
    setMinimumSize(700, 560);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 10);
    v->setSpacing(8);

    auto* hdr = new QLabel(tr("Online GST Return Upload, e-Invoice (IRN) & e-Way Bill"));
    hdr->setObjectName("gatewayHeader");
    v->addWidget(hdr);

    const int fyY = core::fyStartYear(m_session->periodFrom.isValid() ? m_session->periodFrom : QDate::currentDate());
    const QDate defFrom = m_session->periodFrom.isValid() ? m_session->periodFrom : QDate(fyY, 4, 1);
    const QDate defTo   = m_session->periodTo.isValid()   ? m_session->periodTo   : QDate(fyY + 1, 3, 31);

    auto* topForm = new QFormLayout;
    topForm->setContentsMargins(14, 4, 14, 2);
    m_targetCombo = new QComboBox;
    m_targetCombo->addItems({
        tr("GSTR-1 Return (Outward Supplies)"),
        tr("GSTR-3B Return (Monthly Summary)"),
        tr("e-Invoice (Generate IRN)"),
        tr("e-Way Bill (Generate EWB No.)"),
    });
    m_targetCombo->setCurrentIndex(int(initialTarget));

    auto* periodRow = new QHBoxLayout;
    m_periodPreset = new QComboBox;
    m_periodPreset->addItem(tr("Current Period (%1 to %2)").arg(defFrom.toString("MMM-yy"), defTo.toString("MMM-yy")), QStringLiteral("F2"));
    for (int m = 0; m < 12; ++m) {
        const QDate mStart = QDate(fyY, 4, 1).addMonths(m);
        m_periodPreset->addItem(mStart.toString("MMMM yyyy"), mStart.toString("yyyy-MM"));
    }
    m_fromEdit = new QLineEdit(defFrom.toString("dd-MM-yyyy"));
    m_fromEdit->setFixedWidth(96);
    m_toEdit = new QLineEdit(defTo.toString("dd-MM-yyyy"));
    m_toEdit->setFixedWidth(96);
    periodRow->addWidget(m_periodPreset, 1);
    periodRow->addWidget(new QLabel(tr("From:")));
    periodRow->addWidget(m_fromEdit);
    periodRow->addWidget(new QLabel(tr("To:")));
    periodRow->addWidget(m_toEdit);

    m_voucherCombo = new QComboBox;
    topForm->addRow(tr("Upload Type:"), m_targetCombo);
    topForm->addRow(tr("Return Period:"), periodRow);
    topForm->addRow(tr("Invoice Voucher:"), m_voucherCombo);
    v->addLayout(topForm);

    auto* tabs = new QTabWidget;
    auto* tabWrap = new QWidget;
    auto* twv = new QVBoxLayout(tabWrap);
    twv->setContentsMargins(12, 0, 12, 0);
    twv->addWidget(tabs);
    v->addWidget(tabWrap, 1);

    // ---- Tab 1: Simple Credentials + Optional Advanced GSP Settings ----
    auto* apiTab = new QWidget;
    auto* av = new QVBoxLayout(apiTab);
    av->setContentsMargins(12, 8, 12, 8);
    av->setSpacing(8);

    auto* apiInfo = new QLabel(tr("Enter your GST Portal / IRP Username & Password below and choose your period above. "
                                  "For direct background API upload, open Advanced GSP Settings if your GSP provider gave you API URLs; "
                                  "otherwise click \"Save JSON & Open Govt. Portal\" for 1-click browser login & upload."));
    apiInfo->setWordWrap(true);
    av->addWidget(apiInfo);

    const core::CompanyProfile prof = m_session->profile();
    auto* credForm = new QFormLayout;
    m_apiUser = new QLineEdit(prof.gspUsername);
    m_apiUser->setPlaceholderText(tr("Your GST / e-Invoice Portal Username"));
    m_apiPass = new QLineEdit(prof.gspPassword);
    m_apiPass->setEchoMode(QLineEdit::Password);
    m_apiPass->setPlaceholderText(tr("Your GST / e-Invoice Portal Password"));
    credForm->addRow(tr("Username:"), m_apiUser);
    credForm->addRow(tr("Password:"), m_apiPass);
    av->addLayout(credForm);

    m_showAdvChk = new QCheckBox(tr("Configure Advanced GSP / IRP API Endpoints & Client ID (optional, for automated GSP API)"));
    av->addWidget(m_showAdvChk);

    m_advBox = new QGroupBox(tr("Advanced GSP / IRP API Configuration"));
    auto* af = new QFormLayout(m_advBox);
    m_authUrl      = new QLineEdit(prof.gspAuthUrl);
    m_gstr1Url     = new QLineEdit(prof.gspGstr1Url);
    m_gstr3bUrl    = new QLineEdit(prof.gspGstr3bUrl);
    m_einvUrl      = new QLineEdit(prof.gspEinvoiceUrl);
    m_ewbUrl       = new QLineEdit(prof.gspEwbUrl);
    m_clientId     = new QLineEdit(prof.gspClientId);
    m_clientSecret = new QLineEdit(prof.gspClientSecret);
    m_clientSecret->setEchoMode(QLineEdit::Password);

    m_authUrl->setPlaceholderText("https://api.your-gsp.in/v1/authenticate");
    m_gstr1Url->setPlaceholderText("https://api.your-gsp.in/v1/gstr1/save");
    m_gstr3bUrl->setPlaceholderText("https://api.your-gsp.in/v1/gstr3b/save");
    m_einvUrl->setPlaceholderText("https://api.your-gsp.in/eicore/v1.03/Invoice");
    m_ewbUrl->setPlaceholderText("https://api.your-gsp.in/ewayapi/v1.03/ewayapi");

    af->addRow(tr("Auth Token URL:"),    m_authUrl);
    af->addRow(tr("GSTR-1 API URL:"),    m_gstr1Url);
    af->addRow(tr("GSTR-3B API URL:"),   m_gstr3bUrl);
    af->addRow(tr("e-Invoice API URL:"), m_einvUrl);
    af->addRow(tr("e-Way Bill API URL:"),m_ewbUrl);
    af->addRow(tr("Client ID:"),         m_clientId);
    af->addRow(tr("Client Secret:"),     m_clientSecret);
    m_advBox->setVisible(false);
    av->addWidget(m_advBox);
    av->addStretch(1);

    auto* apiBtns = new QHBoxLayout;
    auto* saveCfgBtn = new QPushButton(tr("Save Credentials"));
    auto* portalQuickBtn = new QPushButton(tr("Save JSON & Open Govt. Portal"));
    m_uploadBtn = new QPushButton(tr("Upload Online Now"));
    m_uploadBtn->setDefault(true);
    apiBtns->addWidget(saveCfgBtn);
    apiBtns->addStretch(1);
    apiBtns->addWidget(portalQuickBtn);
    apiBtns->addWidget(m_uploadBtn);
    av->addLayout(apiBtns);
    tabs->addTab(apiTab, tr("Online Upload & Login"));

    // ---- Tab 2: Official Portal Links & Live JSON Preview ----
    auto* portalTab = new QWidget;
    auto* pv = new QVBoxLayout(portalTab);
    pv->setContentsMargins(12, 8, 12, 8);
    auto* pInfo = new QLabel(tr("Official Government Portals (browser login with your GST Username, Password & CAPTCHA):"));
    pInfo->setWordWrap(true);
    pv->addWidget(pInfo);

    auto* pBtns = new QHBoxLayout;
    auto* bGst  = new QPushButton(tr("Save JSON + Open GST Portal"));
    auto* bEinv = new QPushButton(tr("Save JSON + Open e-Invoice Portal"));
    auto* bEwb  = new QPushButton(tr("Save JSON + Open e-Way Bill Portal"));
    pBtns->addWidget(bGst);
    pBtns->addWidget(bEinv);
    pBtns->addWidget(bEwb);
    pv->addLayout(pBtns);

    m_preview = new QTextEdit;
    m_preview->setReadOnly(true);
    pv->addWidget(m_preview, 1);
    tabs->addTab(portalTab, tr("Govt. Portal & JSON Preview"));

    m_log = new QTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(95);
    m_log->setPlaceholderText(tr("Upload status, server response, or saved JSON path will appear here..."));
    auto* logWrap = new QWidget;
    auto* lw = new QVBoxLayout(logWrap);
    lw->setContentsMargins(12, 0, 12, 0);
    lw->addWidget(m_log);
    v->addWidget(logWrap);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Close);
    box->setContentsMargins(12, 0, 12, 0);
    v->addWidget(box);

    loadVouchers();
    if (!voucherId.isEmpty()) {
        const int idx = m_voucherCombo->findData(voucherId);
        if (idx >= 0) m_voucherCombo->setCurrentIndex(idx);
    }

    connect(m_showAdvChk, &QCheckBox::toggled, m_advBox, &QWidget::setVisible);
    connect(m_periodPreset, &QComboBox::currentIndexChanged, this, &GstOnlineDialog::onPeriodPresetChanged);
    connect(m_fromEdit, &QLineEdit::editingFinished, this, [this] { loadVouchers(); refreshPayloadPreview(); });
    connect(m_toEdit,   &QLineEdit::editingFinished, this, [this] { loadVouchers(); refreshPayloadPreview(); });
    connect(m_targetCombo,  &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(m_voucherCombo, &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(saveCfgBtn, &QPushButton::clicked, this, &GstOnlineDialog::saveApiConfig);
    connect(portalQuickBtn, &QPushButton::clicked, this, [this] {
        const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
        if (tgt == Target::EInvoice)      saveAndOpenPortal("https://einvoice1.gst.gov.in/");
        else if (tgt == Target::EwayBill) saveAndOpenPortal("https://ewaybillgst.gov.in/");
        else                              saveAndOpenPortal("https://services.gst.gov.in/services/login");
    });
    connect(m_uploadBtn, &QPushButton::clicked, this, &GstOnlineDialog::uploadOnline);
    connect(bGst,  &QPushButton::clicked, this, [this] { saveAndOpenPortal("https://services.gst.gov.in/services/login"); });
    connect(bEinv, &QPushButton::clicked, this, [this] { saveAndOpenPortal("https://einvoice1.gst.gov.in/"); });
    connect(bEwb,  &QPushButton::clicked, this, [this] { saveAndOpenPortal("https://ewaybillgst.gov.in/"); });
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    refreshPayloadPreview();
}

void GstOnlineDialog::selectedRange(QDate* fromOut, QDate* toOut) const {
    const int y = core::fyStartYear(QDate::currentDate());
    QDate f = m_session->periodFrom.isValid() ? m_session->periodFrom : QDate(y, 4, 1);
    QDate t = m_session->periodTo.isValid()   ? m_session->periodTo   : QDate(y + 1, 3, 31);
    QDate pf, pt;
    if (core::parseVoucherDate(m_fromEdit->text(), f, &pf)) f = pf;
    if (core::parseVoucherDate(m_toEdit->text(),   t, &pt)) t = pt;
    if (f > t) { const QDate tmp = f; f = t; t = tmp; }
    *fromOut = f;
    *toOut = t;
}

void GstOnlineDialog::onPeriodPresetChanged() {
    const QString key = m_periodPreset->currentData().toString();
    if (key == "F2") {
        const int y = core::fyStartYear(QDate::currentDate());
        const QDate f = m_session->periodFrom.isValid() ? m_session->periodFrom : QDate(y, 4, 1);
        const QDate t = m_session->periodTo.isValid()   ? m_session->periodTo   : QDate(y + 1, 3, 31);
        m_fromEdit->setText(f.toString("dd-MM-yyyy"));
        m_toEdit->setText(t.toString("dd-MM-yyyy"));
    } else {
        const QDate ms = QDate::fromString(key + "-01", Qt::ISODate);
        if (ms.isValid()) {
            const QDate me(ms.year(), ms.month(), ms.daysInMonth());
            m_fromEdit->setText(ms.toString("dd-MM-yyyy"));
            m_toEdit->setText(me.toString("dd-MM-yyyy"));
        }
    }
    loadVouchers();
    refreshPayloadPreview();
}

void GstOnlineDialog::loadVouchers() {
    const QString prevId = m_voucherCombo->currentData().toString();
    m_voucherCombo->clear();
    m_invoices.clear();
    QDate from, to;
    selectedRange(&from, &to);
    for (const core::Voucher& v : m_session->vouchers().findByDateRange(from, to)) {
        if (v.type == "Sales" || v.type == "CreditNote" || v.type == "DebitNote") {
            m_invoices.push_back(v);
            m_voucherCombo->addItem(QString("%1 #%2  (%3)").arg(v.type).arg(v.number).arg(v.date.toString("dd-MMM-yy")), v.id);
        }
    }
    const int idx = m_voucherCombo->findData(prevId);
    if (idx >= 0) m_voucherCombo->setCurrentIndex(idx);
}

void GstOnlineDialog::saveApiConfig() {
    core::CompanyProfile p = m_session->profile();
    p.gspAuthUrl = m_authUrl->text().trimmed();
    p.gspGstr1Url = m_gstr1Url->text().trimmed();
    p.gspGstr3bUrl = m_gstr3bUrl->text().trimmed();
    p.gspEinvoiceUrl = m_einvUrl->text().trimmed();
    p.gspEwbUrl = m_ewbUrl->text().trimmed();
    p.gspClientId = m_clientId->text().trimmed();
    p.gspClientSecret = m_clientSecret->text();
    p.gspUsername = m_apiUser->text().trimmed();
    p.gspPassword = m_apiPass->text();
    QString err;
    if (!m_session->saveProfile(p, &err)) {
        QMessageBox::warning(this, windowTitle(), err);
        return;
    }
    m_log->append(tr("[Saved] GST credentials & settings saved encrypted inside masters.zdb."));
}

QByteArray GstOnlineDialog::currentPayloadJson(core::Voucher* selectedVoucherOut) const {
    QDate from, to;
    selectedRange(&from, &to);
    const core::Books b = core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(),
                                          from, to, &m_session->stockGroups(), &m_session->units(), &m_session->stockItems(),
                                          &m_session->godowns(), &m_session->costCentres());
    const core::CompanyProfile prof = m_session->profile();
    const QString fp = from.toString("MMyyyy");

    const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
    if (tgt == Target::Gstr1) return core::exportGstr1Json(b, prof.gstin, fp);
    if (tgt == Target::Gstr3b) return core::exportGstr3bJson(b, prof.gstin, fp);

    const int vi = m_voucherCombo->currentIndex();
    if (vi < 0 || vi >= m_invoices.size()) return {};
    if (selectedVoucherOut) *selectedVoucherOut = m_invoices[vi];
    return (tgt == Target::EInvoice)
        ? core::exportEInvoiceJson(b, m_session->manifest().companyName, prof, m_invoices[vi])
        : core::exportEwayBillJson(b, m_session->manifest().companyName, prof, m_invoices[vi]);
}

void GstOnlineDialog::refreshPayloadPreview() {
    const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
    m_voucherCombo->setEnabled(tgt == Target::EInvoice || tgt == Target::EwayBill);
    const QByteArray payload = currentPayloadJson();
    m_preview->setPlainText(payload.isEmpty()
        ? tr("No matching Sales / CreditNote / DebitNote invoice found in the selected period.")
        : QString::fromUtf8(payload));
}

QString GstOnlineDialog::currentTargetUrl() const {
    switch (static_cast<Target>(m_targetCombo->currentIndex())) {
        case Target::Gstr1:    return m_gstr1Url->text().trimmed();
        case Target::Gstr3b:   return m_gstr3bUrl->text().trimmed();
        case Target::EInvoice: return m_einvUrl->text().trimmed();
        case Target::EwayBill: return m_ewbUrl->text().trimmed();
    }
    return {};
}

void GstOnlineDialog::uploadOnline() {
    saveApiConfig();
    const QString url = currentTargetUrl();
    if (url.isEmpty()) {
        const auto res = QMessageBox::question(this, windowTitle(),
            tr("Indian Govt. GST / NIC servers require an authorized GSP API key (Client ID + Endpoint URL) for automated background upload "
               "(unlike browser login which uses Username + Password + CAPTCHA).\n\n"
               "No GSP API URL is configured yet.\nSave this period's JSON automatically and open the official GST Portal in your browser now?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (res == QMessageBox::Yes) {
            const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
            if (tgt == Target::EInvoice)      saveAndOpenPortal("https://einvoice1.gst.gov.in/");
            else if (tgt == Target::EwayBill) saveAndOpenPortal("https://ewaybillgst.gov.in/");
            else                              saveAndOpenPortal("https://services.gst.gov.in/services/login");
        } else {
            m_showAdvChk->setChecked(true);
        }
        return;
    }

    core::Voucher targetVch;
    const QByteArray payload = currentPayloadJson(&targetVch);
    if (payload.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Nothing to upload (check period or select an invoice)."));
        return;
    }

    const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
    const bool isEinv = (tgt == Target::EInvoice);
    const bool isEwb  = (tgt == Target::EwayBill);
    const QString authUrl = m_authUrl->text().trimmed();

    m_uploadBtn->setEnabled(false);
    if (authUrl.isEmpty()) {
        sendUploadRequest(url, payload, QString(), targetVch, isEinv, isEwb);
        return;
    }

    m_log->append(tr("[Auth] Requesting token from %1...").arg(authUrl));
    QNetworkRequest authReq{QUrl(authUrl)};
    authReq.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    authReq.setRawHeader("client_id", m_clientId->text().trimmed().toUtf8());
    authReq.setRawHeader("client_secret", m_clientSecret->text().toUtf8());
    authReq.setRawHeader("gstin", m_session->profile().gstin.toUtf8());

    const QByteArray authBody = QJsonDocument(QJsonObject{
        {"username", m_apiUser->text().trimmed()},
        {"password", m_apiPass->text()},
        {"client_id", m_clientId->text().trimmed()},
        {"client_secret", m_clientSecret->text()},
        {"gstin", m_session->profile().gstin}
    }).toJson(QJsonDocument::Compact);

    QNetworkReply* reply = m_net->post(authReq, authBody);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, payload, targetVch, isEinv, isEwb]() {
        const QByteArray resp = reply->readAll();
        const QString err = (reply->error() == QNetworkReply::NoError) ? QString() : reply->errorString();
        reply->deleteLater();
        if (!err.isEmpty()) {
            m_uploadBtn->setEnabled(true);
            m_log->append(tr("[Auth Error] %1\n%2").arg(err, QString::fromUtf8(resp)));
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(resp).object();
        const QString token = pickJsonString(obj, {"access_token", "AuthToken", "authToken", "token"});
        sendUploadRequest(url, payload, token, targetVch, isEinv, isEwb);
    });
}

void GstOnlineDialog::sendUploadRequest(const QString& url, const QByteArray& payload, const QString& bearerToken,
                                        const core::Voucher& targetVoucher, bool isEinvoice, bool isEwb) {
    m_log->append(tr("[Upload] Posting JSON to %1...").arg(url));
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!bearerToken.isEmpty()) {
        req.setRawHeader("Authorization", ("Bearer " + bearerToken).toUtf8());
        req.setRawHeader("AuthToken", bearerToken.toUtf8());
    }
    if (!m_clientId->text().trimmed().isEmpty()) req.setRawHeader("client_id", m_clientId->text().trimmed().toUtf8());
    if (!m_clientSecret->text().isEmpty()) req.setRawHeader("client_secret", m_clientSecret->text().toUtf8());
    if (!m_session->profile().gstin.isEmpty()) req.setRawHeader("Gstin", m_session->profile().gstin.toUtf8());
    if (!m_apiUser->text().trimmed().isEmpty()) req.setRawHeader("user_name", m_apiUser->text().trimmed().toUtf8());

    QNetworkReply* reply = m_net->post(req, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, targetVoucher, isEinvoice, isEwb]() {
        m_uploadBtn->setEnabled(true);
        const QByteArray resp = reply->readAll();
        const QString err = (reply->error() == QNetworkReply::NoError) ? QString() : reply->errorString();
        reply->deleteLater();

        if (!err.isEmpty()) {
            m_log->append(tr("[Upload Error] %1\n%2").arg(err, QString::fromUtf8(resp)));
            return;
        }
        m_log->append(tr("[Success] Response:\n%1").arg(QString::fromUtf8(resp)));

        if ((isEinvoice || isEwb) && !targetVoucher.id.isEmpty()) {
            const QJsonObject obj = QJsonDocument::fromJson(resp).object();
            core::Voucher updated = targetVoucher;
            const QString irn = pickJsonString(obj, {"Irn", "irn"});
            const QString ack = pickJsonString(obj, {"AckNo", "ackNo"});
            const QString ewb = pickJsonString(obj, {"EwbNo", "ewayBillNo", "ewbNo"});
            bool changed = false;
            if (!irn.isEmpty()) { updated.irn = irn; changed = true; }
            if (!ack.isEmpty()) { updated.ackNo = ack; updated.ackDate = QDate::currentDate(); changed = true; }
            if (!ewb.isEmpty()) { updated.ewbNo = ewb; updated.ewbDate = QDate::currentDate(); changed = true; }
            if (changed) {
                QString uerr;
                if (m_session->vouchers().update(updated, updated.date, &uerr)) {
                    m_log->append(tr("[Saved] IRN / EWB updated on %1 #%2.").arg(updated.type).arg(updated.number));
                    emit voucherUpdated();
                }
            }
        }
    });
}

void GstOnlineDialog::saveAndOpenPortal(const QString& portalUrl) {
    const QByteArray payload = currentPayloadJson();
    if (payload.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("No data generated for the selected period/option."));
        return;
    }
    QDate from, to;
    selectedRange(&from, &to);
    const QString fp = from.toString("MMyyyy");
    const QString kindTag = (m_targetCombo->currentIndex() == 0) ? QStringLiteral("GSTR1")
                          : (m_targetCombo->currentIndex() == 1) ? QStringLiteral("GSTR3B")
                          : (m_targetCombo->currentIndex() == 2) ? QStringLiteral("eInvoice")
                                                                 : QStringLiteral("eWayBill");
    const QString defName = QDir::homePath() + QString("/%1_%2.json").arg(kindTag, fp);
    const QString path = QFileDialog::getSaveFileName(this, tr("Save JSON before opening portal"), defName, tr("JSON (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, windowTitle(), tr("Cannot write file:\n%1").arg(path));
        return;
    }
    f.write(payload);
    QDesktopServices::openUrl(QUrl(portalUrl));
    m_log->append(tr("[Portal] Saved %1 (%2 to %3) and opened %4.").arg(path, from.toString("dd-MMM-yyyy"), to.toString("dd-MMM-yyyy"), portalUrl));
}
