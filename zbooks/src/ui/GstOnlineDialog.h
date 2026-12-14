#pragma once
#include <QDate>
#include <QDialog>
#include <QVector>
#include "core/Models.h"

namespace storage { class CompanySession; }
class QComboBox;
class QLineEdit;
class QNetworkAccessManager;
class QPushButton;
class QTextEdit;

// Online GST / e-Invoice / e-Way Bill upload dialog.
// Tab 1 shows only Upload Type, Return Period/Month, Invoice, Username, and Password.
// Without a licensed third-party GSP endpoint (optional Tab 3), clicking Upload Online saves
// the generated JSON automatically, copies Username to clipboard, and opens the Govt. portal.
class GstOnlineDialog : public QDialog {
    Q_OBJECT
public:
    enum class Target {
        Gstr1 = 0, Gstr3b = 1, EInvoice = 2, EwayBill = 3,
        EwbByIrn = 4, CancelIrn = 5, UpdateVehicle = 6, ExtendEwb = 7, CancelEwb = 8
    };

    explicit GstOnlineDialog(storage::CompanySession* session, Target initialTarget = Target::Gstr1,
                             const QString& voucherId = QString(), QWidget* parent = nullptr);

signals:
    void voucherUpdated();

private:
    void selectedRange(QDate* fromOut, QDate* toOut) const;
    void onPeriodPresetChanged();
    void loadVouchers();
    void saveApiConfig();
    void refreshPayloadPreview();
    QByteArray currentPayloadJson(core::Voucher* selectedVoucherOut = nullptr) const;
    QString currentTargetUrl() const;
    void uploadOnline();
    void sendUploadRequest(const QString& url, const QByteArray& payload, const QByteArray& bearerToken,
                           const core::Voucher& targetVoucher, Target tgt);
    void saveAndOpenPortal(bool autoSaveToDocs, const QString& portalUrl);

    storage::CompanySession* m_session;
    QNetworkAccessManager* m_net = nullptr;
    QVector<core::Voucher> m_invoices;

    QComboBox* m_targetCombo = nullptr;
    QComboBox* m_periodPreset = nullptr;
    QLineEdit* m_fromEdit = nullptr;
    QLineEdit* m_toEdit = nullptr;
    QComboBox* m_voucherCombo = nullptr;
    QLineEdit* m_extraParam1 = nullptr;
    QLineEdit* m_extraParam2 = nullptr;
    QComboBox* m_reasonCombo = nullptr;
    QLineEdit* m_apiUser = nullptr;
    QLineEdit* m_apiPass = nullptr;
    QLineEdit* m_authUrl = nullptr;
    QLineEdit* m_gstr1Url = nullptr;
    QLineEdit* m_gstr3bUrl = nullptr;
    QLineEdit* m_einvUrl = nullptr;
    QLineEdit* m_einvCancelUrl = nullptr;
    QLineEdit* m_ewbUrl = nullptr;
    QLineEdit* m_ewbIrnUrl = nullptr;
    QLineEdit* m_ewbVehUrl = nullptr;
    QLineEdit* m_ewbExtUrl = nullptr;
    QLineEdit* m_ewbCancelUrl = nullptr;
    QLineEdit* m_clientId = nullptr;
    QLineEdit* m_clientSecret = nullptr;
    QPushButton* m_uploadBtn = nullptr;
    QTextEdit* m_preview = nullptr;
    QTextEdit* m_log = nullptr;
};
