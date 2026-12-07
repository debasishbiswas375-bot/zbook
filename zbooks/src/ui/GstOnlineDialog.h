#pragma once
#include <QDialog>
#include <QVector>
#include "core/Models.h"

namespace storage { class CompanySession; }
class QComboBox;
class QLineEdit;
class QNetworkAccessManager;
class QPushButton;
class QTextEdit;

// Online upload & portal submission dialog for GSTR-1, GSTR-3B, e-Invoice (IRN), and e-Way Bill.
// Supports both:
//  1. Direct REST upload via configurable GSP / IRP / GSTN API credentials (writes returned IRN/EWB onto voucher).
//  2. Save JSON + 1-click launch of official government portal in browser (gst.gov.in / einvoice1 / ewaybillgst).
class GstOnlineDialog : public QDialog {
    Q_OBJECT
public:
    enum class Target { Gstr1 = 0, Gstr3b = 1, EInvoice = 2, EwayBill = 3 };

    explicit GstOnlineDialog(storage::CompanySession* session, Target initialTarget = Target::Gstr1,
                             const QString& voucherId = QString(), QWidget* parent = nullptr);

signals:
    void voucherUpdated();

private:
    void loadVouchers();
    void saveApiConfig();
    void refreshPayloadPreview();
    QByteArray currentPayloadJson(core::Voucher* selectedVoucherOut = nullptr) const;
    QString currentTargetUrl() const;
    void uploadOnline();
    void sendUploadRequest(const QString& url, const QByteArray& payload, const QString& bearerToken,
                           const core::Voucher& targetVoucher, bool isEinvoice, bool isEwb);
    void saveAndOpenPortal(const QString& portalUrl);

    storage::CompanySession* m_session;
    QNetworkAccessManager* m_net = nullptr;
    QVector<core::Voucher> m_invoices;

    QComboBox* m_targetCombo = nullptr;
    QComboBox* m_voucherCombo = nullptr;
    QLineEdit* m_authUrl = nullptr;
    QLineEdit* m_gstr1Url = nullptr;
    QLineEdit* m_gstr3bUrl = nullptr;
    QLineEdit* m_einvUrl = nullptr;
    QLineEdit* m_ewbUrl = nullptr;
    QLineEdit* m_clientId = nullptr;
    QLineEdit* m_clientSecret = nullptr;
    QLineEdit* m_apiUser = nullptr;
    QLineEdit* m_apiPass = nullptr;
    QPushButton* m_uploadBtn = nullptr;
    QTextEdit* m_preview = nullptr;
    QTextEdit* m_log = nullptr;
};
