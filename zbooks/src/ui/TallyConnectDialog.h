#pragma once
#include <QDialog>
#include <functional>
#include "core/TallyImport.h"

namespace storage { class CompanySession; }
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QPushButton;
class QTabWidget;
class QTextEdit;

// Connects ZBooks to TallyPrime via:
// 1. Live TallyPrime XML/HTTP server (http://localhost:9000) when Tally is running.
// 2. Folder scan (e.g. D:\AAA) + Tally XML file import (Masters, Day Book, or Stock Summary XML).
class TallyConnectDialog : public QDialog {
    Q_OBJECT
public:
    explicit TallyConnectDialog(storage::CompanySession* session, QWidget* parent = nullptr,
                                const QString& initialDir = QString(),
                                const QString& initialTallyCompany = QString());

signals:
    void companyCreatedOrUpdated();

private:
    void testConnection();
    void syncLive();
    void scanFolder();
    void importSelectedXml();
    void browseAndImportXml();
    void importXmlPayload(const QByteArray& xml, const QString& sourceLabel);
    void postTallyXml(const QString& url, const QByteArray& body,
                      std::function<void(const QByteArray&, const QString&)> onDone);
    void appendSummary(const QString& source, const core::TallyImportResult& r);

    storage::CompanySession* m_session = nullptr;
    QNetworkAccessManager* m_net = nullptr;
    QTabWidget* m_tabs = nullptr;

    // Live Sync tab
    QLineEdit* m_urlEdit = nullptr;
    QComboBox* m_companyCombo = nullptr;
    QLineEdit* m_fromDate = nullptr;
    QLineEdit* m_toDate = nullptr;
    QCheckBox* m_chkMasters = nullptr;
    QCheckBox* m_chkVouchers = nullptr;
    QPushButton* m_syncBtn = nullptr;
    QLabel* m_liveStatus = nullptr;

    // Folder / XML tab
    QLineEdit* m_folderEdit = nullptr;
    QListWidget* m_tallyDirsList = nullptr;
    QListWidget* m_xmlFilesList = nullptr;

    QTextEdit* m_log = nullptr;
};
