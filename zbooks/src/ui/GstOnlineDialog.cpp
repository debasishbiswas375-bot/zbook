#include "ui/GstOnlineDialog.h"
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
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
    setMinimumSize(720, 620);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 10);
    v->setSpacing(8);

    auto* hdr = new QLabel(tr("Online GST Return Upload, e-Invoice (IRN) & e-Way Bill"));
    hdr->setObjectName("gatewayHeader");
    v->addWidget(hdr);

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
    m_voucherCombo = new QComboBox;
    topForm->addRow(tr("Upload Type:"), m_targetCombo);
    topForm->addRow(tr("Invoice Voucher:"), m_voucherCombo);
    v->addLayout(topForm);

    auto* tabs = new QTabWidget;
    auto* tabWrap = new QWidget;
    auto* twv = new QVBoxLayout(tabWrap);
    twv->setContentsMargins(12, 0, 12, 0);
    twv->addWidget(tabs);
    v->addWidget(tabWrap, 1);

    // ---- Tab 1: Direct GSP / IRP API Upload ----
    auto* apiTab = new QWidget;
    auto* av = new QVBoxLayout(apiTab);
    av->setContentsMargins(12, 8, 12, 8);
    auto* apiInfo = new QLabel(tr("Configure your authorized GSP / IRP Sandbox or Production API credentials (encrypted inside your company file). "
                                  "When generating an e-Invoice or e-Way Bill, returned IRN / Ack No. / EWB No. are saved automatically onto the voucher."));
    apiInfo->setWordWrap(true);
    av->addWidget(apiInfo);

    const core::CompanyProfile prof = m_session->profile();
    auto* af = new QFormLayout;
    m_authUrl      = new QLineEdit(prof.gspAuthUrl);
    m_gstr1Url     = new QLineEdit(prof.gspGstr1Url);
    m_gstr3bUrl    = new QLineEdit(prof.gspGstr3bUrl);
    m_einvUrl      = new QLineEdit(prof.gspEinvoiceUrl);
    m_ewbUrl       = new QLineEdit(prof.gspEwbUrl);
    m_clientId     = new QLineEdit(prof.gspClientId);
    m_clientSecret = new QLineEdit(prof.gspClientSecret); m_clientSecret->setEchoMode(QLineEdit::Password);
    m_apiUser      = new QLineEdit(prof.gspUsername);
    m_apiPass      = new QLineEdit(prof.gspPassword);     m_apiPass->setEchoMode(QLineEdit::Password);

    m_authUrl->setPlaceholderText("https://api.your-gsp.in/v1/authenticate");
    m_gstr1Url->setPlaceholderText("https://api.your-gsp.in/v1/gstr1/save");
    m_gstr3bUrl->setPlaceholderText("https://api.your-gsp.in/v1/gstr3b/save");
    m_einvUrl->setPlaceholderText("https://api.your-gsp.in/eicore/v1.03/Invoice");
    m_ewbUrl->setPlaceholderText("https://api.your-gsp.in/ewayapi/v1.03/ewayapi");

    af->addRow(tr("Auth Token URL:"),   m_authUrl);
    af->addRow(tr("GSTR-1 Upload URL:"),m_gstr1Url);
    af->addRow(tr("GSTR-3B Upload URL:"),m_gstr3bUrl);
    af->addRow(tr("e-Invoice API URL:"),m_einvUrl);
    af->addRow(tr("e-Way Bill API URL:"),m_ewbUrl);
    af->addRow(tr("Client ID:"),        m_clientId);
    af->addRow(tr("Client Secret:"),    m_clientSecret);
    af->addRow(tr("API Username:"),     m_apiUser);
    af->addRow(tr("API Password:"),     m_apiPass);
    av->addLayout(af);

    auto* apiBtns = new QHBoxLayout;
    auto* saveCfgBtn = new QPushButton(tr("Save API Settings"));
    m_uploadBtn = new QPushButton(tr("Upload Online Now"));
    apiBtns->addWidget(saveCfgBtn);
    apiBtns->addStretch(1);
    apiBtns->addWidget(m_uploadBtn);
    av->addLayout(apiBtns);
    tabs->addTab(apiTab, tr("Direct GSP / IRP API Upload"));

    // ---- Tab 2: Official Portal Browser Upload + JSON Preview ----
    auto* portalTab = new QWidget;
    auto* pv = new QVBoxLayout(portalTab);
    pv->setContentsMargins(12, 8, 12, 8);
    auto* pInfo = new QLabel(tr("Without GSP API credentials, official government portals require browser login with CAPTCHA/OTP. "
                                "Click below to save the JSON file and open the official portal directly:"));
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
    tabs->addTab(portalTab, tr("Govt. Portal Browser Upload & JSON Preview"));

    m_log = new QTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(110);
    m_log->setPlaceholderText(tr("Upload status, server response, IRN / EWB numbers will appear here..."));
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

    connect(m_targetCombo, &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(m_voucherCombo, &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(saveCfgBtn, &QPushButton::clicked, this, &GstOnlineDialog::saveApiConfig);
    connect(m_uploadBtn, &QPushButton::clicked, this, &GstOnlineDialog::uploadOnline);
    connect(bGst,  &QPushButton::clicked, this, [this] { saveAndOpenPortal("https://services.gst.gov.in/services/login"); });
    connect(bEinv, &QPushButton::clicked, this, [this] { saveAndOpenPortal("https://einvoice1.gst.gov.in/"); });
    connect(bEwb,  &QPushButton::clicked, this, [this] { saveAndOpenPortal("https://ewaybillgst.gov.in/"); });
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    refreshPayloadPreview();
}

void GstOnlineDialog::loadVouchers() {
    m_voucherCombo->clear();
    m_invoices.clear();
    const int y = core::fyStartYear(QDate::currentDate());
    const QDate from = m_session->periodFrom.isValid() ? m_session->periodFrom : QDate(y, 4, 1);
    const QDate to   = m_session->periodTo.isValid() ? m_session->periodTo : QDate(y + 1, 3, 31);
    for (const core::Voucher& v : m_session->vouchers().findByDateRange(from, to)) {
        if (v.type == "Sales" || v.type == "CreditNote" || v.type == "DebitNote") {
            m_invoices.push_back(v);
            m_voucherCombo->addItem(QString("%1 #%2  (%3)").arg(v.type).arg(v.number).arg(v.date.toString("dd-MMM-yy")), v.id);
        }
    }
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
    m_log->append(tr("[Config] API settings saved encrypted inside masters.zdb."));
}

QByteArray GstOnlineDialog::currentPayloadJson(core::Voucher* selectedVoucherOut) const {
    const int y = core::fyStartYear(QDate::currentDate());
    const QDate from = m_session->periodFrom.isValid() ? m_session->periodFrom : QDate(y, 4, 1);
    const QDate to   = m_session->periodTo.isValid() ? m_session->periodTo : QDate(y + 1, 3, 31);
    const core::Books b = core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(),
                                          from, to, &m_session->stockGroups(), &m_session->units(), &m_session->stockItems());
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
        ? tr("No matching Sales / CreditNote / DebitNote invoice found in the current period.")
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
        QMessageBox::warning(this, windowTitle(), tr("Enter the target GSP / IRP API URL for this upload type."));
        return;
    }

    core::Voucher targetVch;
    const QByteArray payload = currentPayloadJson(&targetVch);
    if (payload.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Nothing to upload (select an invoice first)."));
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
        QMessageBox::warning(this, windowTitle(), tr("No data generated for the selected option."));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Save JSON before opening portal"),
                                                      QStringLiteral("gst_upload.json"), tr("JSON (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, windowTitle(), tr("Cannot write file:\n%1").arg(path));
        return;
    }
    f.write(payload);
    QDesktopServices::openUrl(QUrl(portalUrl));
    m_log->append(tr("[Portal] Saved %1 and opened %2 in your browser.").arg(path, portalUrl));
}
