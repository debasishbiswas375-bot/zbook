#include "ui/GstOnlineDialog.h"
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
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
#include <QStandardPaths>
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
    setMinimumSize(680, 500);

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
        tr("e-Way Bill from IRN"),
        tr("Cancel e-Invoice (IRN)"),
        tr("Update EWB Vehicle (Part-B)"),
        tr("Extend EWB Validity (+/- 8h)"),
        tr("Cancel e-Way Bill"),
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
    m_reasonCombo = new QComboBox;
    m_reasonCombo->addItem(tr("1 - Duplicate / Break Down"), 1);
    m_reasonCombo->addItem(tr("2 - Data Entry Mistake / Trans-shipment"), 2);
    m_reasonCombo->addItem(tr("3 - Order Cancelled / Others"), 3);
    m_reasonCombo->addItem(tr("4 - Others / First Time Vehicle"), 4);
    m_extraParam1 = new QLineEdit;
    m_extraParam1->setPlaceholderText(tr("New Vehicle No. / Remaining Distance (km)"));
    m_extraParam2 = new QLineEdit;
    m_extraParam2->setPlaceholderText(tr("Remark / Dispatch Place"));
    auto* optRow = new QHBoxLayout;
    optRow->addWidget(m_reasonCombo);
    optRow->addWidget(m_extraParam1, 1);
    optRow->addWidget(m_extraParam2, 1);

    topForm->addRow(tr("Upload Type:"), m_targetCombo);
    topForm->addRow(tr("Return Period:"), periodRow);
    topForm->addRow(tr("Invoice Voucher:"), m_voucherCombo);
    topForm->addRow(tr("Lifecycle Opts:"), optRow);
    v->addLayout(topForm);

    auto* tabs = new QTabWidget;
    auto* tabWrap = new QWidget;
    auto* twv = new QVBoxLayout(tabWrap);
    twv->setContentsMargins(12, 0, 12, 0);
    twv->addWidget(tabs);
    v->addWidget(tabWrap, 1);

    // ---- Tab 1: Clean Username & Password ONLY ----
    auto* loginTab = new QWidget;
    auto* lv = new QVBoxLayout(loginTab);
    lv->setContentsMargins(14, 12, 14, 10);
    lv->setSpacing(10);

    auto* apiInfo = new QLabel(tr("Enter your GST / e-Invoice Portal Username & Password and select the Return Period above.\n"
                                  "Click Upload Online to prepare the JSON for the selected period automatically and submit."));
    apiInfo->setWordWrap(true);
    lv->addWidget(apiInfo);

    const core::CompanyProfile prof = m_session->profile();
    auto* credForm = new QFormLayout;
    credForm->setVerticalSpacing(10);
    m_apiUser = new QLineEdit(prof.gspUsername);
    m_apiUser->setPlaceholderText(tr("GST / e-Invoice Portal Username"));
    m_apiPass = new QLineEdit(prof.gspPassword);
    m_apiPass->setEchoMode(QLineEdit::Password);
    m_apiPass->setPlaceholderText(tr("GST / e-Invoice Portal Password"));
    credForm->addRow(tr("Username:"), m_apiUser);
    credForm->addRow(tr("Password:"), m_apiPass);
    lv->addLayout(credForm);
    lv->addStretch(1);

    auto* apiBtns = new QHBoxLayout;
    auto* saveJsonBtn = new QPushButton(tr("Export JSON File..."));
    m_uploadBtn = new QPushButton(tr("Upload Online"));
    m_uploadBtn->setDefault(true);
    apiBtns->addWidget(saveJsonBtn);
    apiBtns->addStretch(1);
    apiBtns->addWidget(m_uploadBtn);
    lv->addLayout(apiBtns);
    tabs->addTab(loginTab, tr("Online Upload"));

    // ---- Tab 2: JSON Preview ----
    auto* previewTab = new QWidget;
    auto* pv = new QVBoxLayout(previewTab);
    pv->setContentsMargins(12, 8, 12, 8);
    m_preview = new QTextEdit;
    m_preview->setReadOnly(true);
    pv->addWidget(m_preview, 1);
    tabs->addTab(previewTab, tr("JSON Preview"));

    // ---- Tab 3: Optional GSP / IRP API Settings (for businesses with a GSP license) ----
    auto* gspTab = new QWidget;
    auto* gv = new QVBoxLayout(gspTab);
    gv->setContentsMargins(12, 8, 12, 8);
    auto* gInfo = new QLabel(tr("Optional: Only fill this tab if you have an API subscription from a licensed GSP provider "
                                "(otherwise Upload Online automatically prepares the JSON and opens the official GST portal in your browser)."));
    gInfo->setWordWrap(true);
    gv->addWidget(gInfo);

    auto* af = new QFormLayout;
    m_authUrl       = new QLineEdit(prof.gspAuthUrl);
    m_gstr1Url      = new QLineEdit(prof.gspGstr1Url);
    m_gstr3bUrl     = new QLineEdit(prof.gspGstr3bUrl);
    m_einvUrl       = new QLineEdit(prof.gspEinvoiceUrl);
    m_einvCancelUrl = new QLineEdit(prof.gspEinvCancelUrl);
    m_ewbUrl        = new QLineEdit(prof.gspEwbUrl);
    m_ewbIrnUrl     = new QLineEdit(prof.gspEwbByIrnUrl);
    m_ewbVehUrl     = new QLineEdit(prof.gspEwbVehUrl);
    m_ewbExtUrl     = new QLineEdit(prof.gspEwbExtUrl);
    m_ewbCancelUrl  = new QLineEdit(prof.gspEwbCancelUrl);
    m_clientId      = new QLineEdit(prof.gspClientId);
    m_clientSecret  = new QLineEdit(prof.gspClientSecret);
    m_clientSecret->setEchoMode(QLineEdit::Password);

    m_authUrl->setPlaceholderText("https://api.your-gsp.in/v1/authenticate");
    m_gstr1Url->setPlaceholderText("https://api.your-gsp.in/v1/gstr1/save");
    m_gstr3bUrl->setPlaceholderText("https://api.your-gsp.in/v1/gstr3b/save");
    m_einvUrl->setPlaceholderText("https://api.your-gsp.in/eicore/v1.03/Invoice");
    m_einvCancelUrl->setPlaceholderText("https://api.your-gsp.in/eicore/v1.03/Invoice/Cancel");
    m_ewbUrl->setPlaceholderText("https://api.your-gsp.in/ewayapi/v1.03/ewayapi");
    m_ewbIrnUrl->setPlaceholderText("https://api.your-gsp.in/eiewb/v1.03/ewaybill");
    m_ewbVehUrl->setPlaceholderText("https://api.your-gsp.in/ewayapi/v1.03/ewayapi/vehewb");
    m_ewbExtUrl->setPlaceholderText("https://api.your-gsp.in/ewayapi/v1.03/ewayapi/extendvalidity");
    m_ewbCancelUrl->setPlaceholderText("https://api.your-gsp.in/ewayapi/v1.03/ewayapi/canewb");

    af->addRow(tr("Auth Token URL:"),        m_authUrl);
    af->addRow(tr("GSTR-1 API URL:"),        m_gstr1Url);
    af->addRow(tr("GSTR-3B API URL:"),       m_gstr3bUrl);
    af->addRow(tr("e-Invoice API URL:"),     m_einvUrl);
    af->addRow(tr("Cancel IRN URL:"),        m_einvCancelUrl);
    af->addRow(tr("e-Way Bill API URL:"),    m_ewbUrl);
    af->addRow(tr("EWB by IRN API URL:"),    m_ewbIrnUrl);
    af->addRow(tr("EWB Vehicle Update URL:"),m_ewbVehUrl);
    af->addRow(tr("EWB Extend URL:"),        m_ewbExtUrl);
    af->addRow(tr("EWB Cancel URL:"),        m_ewbCancelUrl);
    af->addRow(tr("Client ID:"),             m_clientId);
    af->addRow(tr("Client Secret:"),         m_clientSecret);
    gv->addLayout(af);

    auto* saveGspBtn = new QPushButton(tr("Save GSP Settings"));
    gv->addWidget(saveGspBtn, 0, Qt::AlignRight);
    tabs->addTab(gspTab, tr("GSP API (Optional)"));

    m_log = new QTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(95);
    m_log->setPlaceholderText(tr("Status, saved JSON path, or IRN / EWB numbers will appear here..."));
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

    connect(m_periodPreset, &QComboBox::currentIndexChanged, this, &GstOnlineDialog::onPeriodPresetChanged);
    connect(m_fromEdit, &QLineEdit::editingFinished, this, [this] { loadVouchers(); refreshPayloadPreview(); });
    connect(m_toEdit,   &QLineEdit::editingFinished, this, [this] { loadVouchers(); refreshPayloadPreview(); });
    connect(m_targetCombo,  &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(m_voucherCombo, &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(m_reasonCombo,  &QComboBox::currentIndexChanged, this, [this] { refreshPayloadPreview(); });
    connect(m_extraParam1,  &QLineEdit::textChanged,         this, [this] { refreshPayloadPreview(); });
    connect(m_extraParam2,  &QLineEdit::textChanged,         this, [this] { refreshPayloadPreview(); });
    connect(saveJsonBtn, &QPushButton::clicked, this, [this] { saveAndOpenPortal(false, QString()); });
    connect(saveGspBtn,  &QPushButton::clicked, this, &GstOnlineDialog::saveApiConfig);
    connect(m_uploadBtn, &QPushButton::clicked, this, &GstOnlineDialog::uploadOnline);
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
    p.gspEinvCancelUrl = m_einvCancelUrl->text().trimmed();
    p.gspEwbUrl = m_ewbUrl->text().trimmed();
    p.gspEwbByIrnUrl = m_ewbIrnUrl->text().trimmed();
    p.gspEwbVehUrl = m_ewbVehUrl->text().trimmed();
    p.gspEwbExtUrl = m_ewbExtUrl->text().trimmed();
    p.gspEwbCancelUrl = m_ewbCancelUrl->text().trimmed();
    p.gspClientId = m_clientId->text().trimmed();
    p.gspClientSecret = m_clientSecret->text();
    p.gspUsername = m_apiUser->text().trimmed();
    p.gspPassword = m_apiPass->text();
    QString err;
    if (!m_session->saveProfile(p, &err)) {
        QMessageBox::warning(this, windowTitle(), err);
        return;
    }
    m_log->append(tr("[Saved] Credentials saved encrypted inside masters.zdb."));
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
    const core::Voucher& vch = m_invoices[vi];
    if (selectedVoucherOut) *selectedVoucherOut = vch;

    const int rsn = m_reasonCombo->currentData().toInt();
    const QString p1 = m_extraParam1->text().trimmed();
    const QString p2 = m_extraParam2->text().trimmed();
    switch (tgt) {
        case Target::EInvoice:      return core::exportEInvoiceJson(b, m_session->manifest().companyName, prof, vch);
        case Target::EwayBill:      return core::exportEwayBillJson(b, m_session->manifest().companyName, prof, vch, true);
        case Target::EwbByIrn:      return core::exportEwbByIrnJson(vch);
        case Target::CancelIrn:     return core::exportCancelIrnJson(vch, rsn, p2);
        case Target::UpdateVehicle: return core::exportUpdateVehicleJson(vch, p1.isEmpty() ? vch.vehicleNo : p1, rsn, p2, prof.stateName, core::gstStateCodeFromGstin(prof.gstin));
        case Target::ExtendEwb:     return core::exportExtendEwbJson(vch, p1.toInt() > 0 ? p1.toInt() : vch.distanceKm, 99, p2);
        case Target::CancelEwb:     return core::exportCancelEwbJson(vch, rsn, p2);
        default:                    return {};
    }
}

void GstOnlineDialog::refreshPayloadPreview() {
    const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
    const bool needVch = (tgt != Target::Gstr1 && tgt != Target::Gstr3b);
    const bool needOpt = (tgt >= Target::CancelIrn);
    m_voucherCombo->setEnabled(needVch);
    m_reasonCombo->setEnabled(needOpt);
    m_extraParam1->setEnabled(tgt == Target::UpdateVehicle || tgt == Target::ExtendEwb);
    m_extraParam2->setEnabled(needOpt);
    const QByteArray payload = currentPayloadJson();
    m_preview->setPlainText(payload.isEmpty()
        ? tr("No matching Sales / CreditNote / DebitNote invoice found in the selected period.")
        : QString::fromUtf8(payload));
}

QString GstOnlineDialog::currentTargetUrl() const {
    switch (static_cast<Target>(m_targetCombo->currentIndex())) {
        case Target::Gstr1:         return m_gstr1Url->text().trimmed();
        case Target::Gstr3b:        return m_gstr3bUrl->text().trimmed();
        case Target::EInvoice:      return m_einvUrl->text().trimmed();
        case Target::EwayBill:      return m_ewbUrl->text().trimmed();
        case Target::EwbByIrn:      return m_ewbIrnUrl->text().trimmed();
        case Target::CancelIrn:     return m_einvCancelUrl->text().trimmed();
        case Target::UpdateVehicle: return m_ewbVehUrl->text().trimmed();
        case Target::ExtendEwb:     return m_ewbExtUrl->text().trimmed();
        case Target::CancelEwb:     return m_ewbCancelUrl->text().trimmed();
    }
    return {};
}

void GstOnlineDialog::uploadOnline() {
    saveApiConfig();

    core::Voucher targetVch;
    const QByteArray payload = currentPayloadJson(&targetVch);
    if (payload.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Nothing to upload (check Return Period or select an invoice)."));
        return;
    }

    const auto tgt = static_cast<Target>(m_targetCombo->currentIndex());
    if (tgt == Target::EInvoice || tgt == Target::EwayBill) {
        QDate from, to;
        selectedRange(&from, &to);
        const core::Books b = core::Books::load(m_session->groups(), m_session->ledgers(), m_session->vouchers(), from, to);
        const QStringList valErrs = (tgt == Target::EInvoice)
            ? core::validateEInvoice(b, m_session->manifest().companyName, m_session->profile(), targetVch)
            : core::validateEwayBill(b, m_session->manifest().companyName, m_session->profile(), targetVch);
        if (!valErrs.isEmpty()) {
            m_log->append(tr("[Pre-flight Check Warnings]\n• %1").arg(valErrs.join("\n• ")));
            if (QMessageBox::question(this, tr("Pre-flight Validation Warnings"),
                    tr("%1\n\nContinue anyway?").arg(valErrs.join("\n• ")),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes) {
                return;
            }
        }
    }

    const QString url = currentTargetUrl();
    if (url.isEmpty()) {
        const bool isEinvPortal = (tgt == Target::EInvoice || tgt == Target::EwbByIrn || tgt == Target::CancelIrn);
        const bool isEwbPortal  = (tgt == Target::EwayBill || tgt == Target::UpdateVehicle || tgt == Target::ExtendEwb || tgt == Target::CancelEwb);
        const QString portal = isEinvPortal ? QStringLiteral("https://einvoice1.gst.gov.in/")
                             : isEwbPortal  ? QStringLiteral("https://ewaybillgst.gov.in/")
                                            : QStringLiteral("https://services.gst.gov.in/services/login");
        saveAndOpenPortal(true, portal);
        return;
    }

    const QString authUrl = m_authUrl->text().trimmed();
    m_uploadBtn->setEnabled(false);
    if (authUrl.isEmpty()) {
        sendUploadRequest(url, payload, QByteArray(), targetVch, tgt);
        return;
    }

    m_log->append(tr("[Auth] Authenticating..."));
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, payload, targetVch, tgt]() {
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
        sendUploadRequest(url, payload, token.toUtf8(), targetVch, tgt);
    });
}

void GstOnlineDialog::sendUploadRequest(const QString& url, const QByteArray& payload, const QByteArray& bearerToken,
                                        const core::Voucher& targetVoucher, Target tgt) {
    m_log->append(tr("[Upload] Sending payload to %1...").arg(url));
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!bearerToken.isEmpty()) {
        req.setRawHeader("Authorization", "Bearer " + bearerToken);
        req.setRawHeader("AuthToken", bearerToken);
    }
    if (!m_clientId->text().trimmed().isEmpty()) req.setRawHeader("client_id", m_clientId->text().trimmed().toUtf8());
    if (!m_clientSecret->text().isEmpty()) req.setRawHeader("client_secret", m_clientSecret->text().toUtf8());
    if (!m_session->profile().gstin.isEmpty()) req.setRawHeader("Gstin", m_session->profile().gstin.toUtf8());
    if (!m_apiUser->text().trimmed().isEmpty()) req.setRawHeader("user_name", m_apiUser->text().trimmed().toUtf8());

    QNetworkReply* reply = m_net->post(req, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, targetVoucher, tgt]() {
        m_uploadBtn->setEnabled(true);
        const QByteArray resp = reply->readAll();
        const QString err = (reply->error() == QNetworkReply::NoError) ? QString() : reply->errorString();
        reply->deleteLater();

        const QJsonObject obj = QJsonDocument::fromJson(resp).object();
        const QString errCode = pickJsonString(obj, {"ErrorCode", "errorCode", "error_cd"});
        if (!err.isEmpty() || !errCode.isEmpty()) {
            const QString nicHint = core::nicErrorDescription(errCode);
            m_log->append(tr("[NIC / Upload Error] %1%2\n%3")
                .arg(err.isEmpty() ? errCode : err,
                     nicHint.isEmpty() ? QString() : QString(" — %1").arg(nicHint),
                     QString::fromUtf8(resp)));
            return;
        }
        m_log->append(tr("[Success] Response:\n%1").arg(QString::fromUtf8(resp)));

        if (!targetVoucher.id.isEmpty() && tgt != Target::Gstr1 && tgt != Target::Gstr3b) {
            core::Voucher updated = targetVoucher;
            bool changed = false;
            const QString irn = pickJsonString(obj, {"Irn", "irn"});
            const QString ack = pickJsonString(obj, {"AckNo", "ackNo"});
            const QString qr  = pickJsonString(obj, {"SignedQRCode", "signedQrCode"});
            const QString ewb = pickJsonString(obj, {"EwbNo", "ewayBillNo", "ewbNo"});
            const QString vu  = pickJsonString(obj, {"EwbValidTill", "validUpto", "ewbValidTill"});
            if (!irn.isEmpty()) { updated.irn = irn; updated.einvStatus = QStringLiteral("Generated"); changed = true; }
            if (!ack.isEmpty()) { updated.ackNo = ack; updated.ackDate = QDate::currentDate(); changed = true; }
            if (!qr.isEmpty())  { updated.signedQrCode = qr; changed = true; }
            if (!ewb.isEmpty()) { updated.ewbNo = ewb; updated.ewbDate = QDate::currentDate(); updated.ewbStatus = QStringLiteral("Generated"); changed = true; }
            if (!vu.isEmpty())  {
                const QDate vd = QDate::fromString(vu.left(10), "dd/MM/yyyy");
                if (vd.isValid()) { updated.ewbValidUpto = vd; changed = true; }
            }
            if (tgt == Target::CancelIrn) { updated.einvStatus = QStringLiteral("Cancelled"); changed = true; }
            if (tgt == Target::CancelEwb) { updated.ewbStatus  = QStringLiteral("Cancelled"); changed = true; }
            if (tgt == Target::ExtendEwb) { updated.ewbStatus  = QStringLiteral("Extended"); changed = true; }
            if (tgt == Target::UpdateVehicle && !m_extraParam1->text().trimmed().isEmpty()) {
                updated.vehicleNo = m_extraParam1->text().trimmed().toUpper();
                changed = true;
            }
            if (changed) {
                QString uerr;
                if (m_session->vouchers().update(updated, updated.date, &uerr)) {
                    m_log->append(tr("[Saved] Updated compliance status on %1 #%2.").arg(updated.type).arg(updated.number));
                    emit voucherUpdated();
                }
            }
        }
    });
}

void GstOnlineDialog::saveAndOpenPortal(bool autoSaveToDocs, const QString& portalUrl) {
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

    QString path;
    if (autoSaveToDocs) {
        const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString dirPath = (docs.isEmpty() ? QDir::homePath() : docs) + QStringLiteral("/ZBooks_GST");
        QDir().mkpath(dirPath);
        path = dirPath + QString("/%1_%2_%3.json").arg(kindTag, fp, QDateTime::currentDateTime().toString("HHmmss"));
    } else {
        const QString defName = QDir::homePath() + QString("/%1_%2.json").arg(kindTag, fp);
        path = QFileDialog::getSaveFileName(this, tr("Export GST JSON"), defName, tr("JSON (*.json)"));
        if (path.isEmpty()) return;
    }

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, windowTitle(), tr("Cannot write file:\n%1").arg(path));
        return;
    }
    f.write(payload);
    f.close();

    if (!m_apiUser->text().trimmed().isEmpty()) {
        QGuiApplication::clipboard()->setText(m_apiUser->text().trimmed());
    }
    if (!portalUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(portalUrl));
        m_log->append(tr("[Ready] JSON saved automatically to:\n%1\n"
                         "Govt. portal opened (Username copied to clipboard — log in with CAPTCHA/OTP and upload the file above).")
                      .arg(path));
    } else {
        m_log->append(tr("[Exported] Saved JSON to:\n%1").arg(path));
    }
}
