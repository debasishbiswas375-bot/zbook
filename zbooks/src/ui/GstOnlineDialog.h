#pragma once
#include <QDate>
#include <QDialog>
#include <QVector>
#include "core/Models.h"

namespace storage { class CompanySession; }
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLineEdit;
class QNetworkAccessManager;
class QPushButton;
class QTextEdit;

// Online upload & portal submission dialog for GSTR-1, GSTR-3B, e-Invoice (IRN), and e-Way Bill.
// Shows Period / Month selection + Username & Password upfront, keeping GSP endpoint URLs tucked
// under "Show Advanced GSP / IRP API Settings", with 1-click Govt. Portal JSON submission.
class GstOnlineDialog : public QDialog {
    Q_OBJECT
public:
    enum class Target { Gstr1 = 0, Gstr3b = 1, EInvoice = 2, EwayBill = 3 };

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
    void sendUploadRequest(const QString& url, const QByteArray& payload, const QString& bearerToken,
                           const core::Voucher& targetVoucher, bool isEinvoice, bool isEwb);
    void saveAndOpenPortal(const QString& portalUrl);

    storage::CompanySession* m_session;
    QNetworkAccessManager* m_net = nullptr;
    QVector<core::Voucher> m_invoices;

    QComboBox* m_targetCombo = nullptr;
    QComboBox* m_periodPreset = nullptr;
    QLineEdit* m_fromEdit = nullptr;
    QLineEdit* m_toEdit = nullptr;
    QComboBox* m_voucherCombo = nullptr;
    QLineEdit* m_apiUser = nullptr;
    QLineEdit* m_apiPass = nullptr;
    QCheckBox* m_showAdvChk = nullptr;
    QGroupBox* m_advBox = nullptr;
    QLineEdit* m_authUrl = nullptr;
    QLineEdit* m_gstr1Url = nullptr;
    QLineEdit* m_gstr3bUrl = nullptr;
    QLineEdit* m_einvUrl = nullptr;
    QLineEdit* m_ewbUrl = nullptr;
    QLineEdit* m_clientId = nullptr;
    QLineEdit* m_clientSecret = nullptr;
    QPushButton* m_uploadBtn = nullptr;
    QTextEdit* m_preview = nullptr;
    QTextEdit* m_log = nullptr;
};
