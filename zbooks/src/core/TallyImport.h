#pragma once
#include <QByteArray>
#include <QDate>
#include <QString>
#include <QStringList>

namespace storage { class CompanySession; }

namespace core {

struct TallyImportResult {
    int ledgersImported = 0;
    int unitsImported = 0;
    int stockGroupsImported = 0;
    int stockItemsImported = 0;
    int vouchersImported = 0;
    int vouchersSkipped = 0;
    QStringList warnings;
};

// Imports TallyPrime / Tally.ERP 9 XML data (List of Accounts, Export Masters,
// Day Book / Vouchers, or Stock Summary report XML like StkSum.xml) into an open CompanySession.
TallyImportResult importTallyXml(storage::CompanySession& session, const QByteArray& rawXml);

// Extracts company names from TallyPrime XML Collection response (GetLoadedCompanies / Company On Disk).
QStringList parseTallyCompanyListXml(const QByteArray& rawXml);

// Best-effort read of the display company name from a TallyPrime .1800 folder (CmpSave.1800 / Company.1800).
QString readTallyCompanyName(const QString& companyDirPath);

// Builds TallyPrime HTTP XML request payloads for localhost:9000.
QByteArray tallyLoadedCompaniesRequestXml();
QByteArray tallyMastersRequestXml(const QString& companyName, const QString& accountType = QStringLiteral("All Masters"));
QByteArray tallyDayBookRequestXml(const QString& companyName, const QDate& from, const QDate& to);

} // namespace core
