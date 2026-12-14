#pragma once
#include <QDate>
#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <memory>
#include "core/Repository.h"
#include "storage/CompanyFolder.h"
#include "storage/Db.h"
#include "storage/ManifestStore.h"

namespace storage {

class SqliteGroupRepository;
class SqliteLedgerRepository;
class SqliteStockGroupRepository;
class SqliteUnitRepository;
class SqliteStockItemRepository;
class SqliteGodownRepository;
class SqliteCostCentreRepository;
class SqliteEmployeeRepository;
class SqliteVoucherRepository;

// An open company: the unlocked data files plus the repositories the app talks to.
// Files: masters.zdb + one vouch_<FY>.zdb per financial year (created on first use).
// open() checks password, checksums, crash recovery, and runs backup + migrations.
class CompanySession {
public:
    static std::unique_ptr<CompanySession> create(const QString& dir, const QString& companyName,
                                                  const QString& password, QString* err);
    static std::unique_ptr<CompanySession> open(const QString& dir, const QString& password, QString* err);
    ~CompanySession();

    // Manual backup: copies the whole company folder (already encrypted) to `destDir`.
    bool backupTo(const QString& destDir, QString* err);

    const CompanyManifest& manifest() const { return m_manifest; }
    const QString& dir() const { return m_dir; }
    core::CompanyProfile profile();
    bool saveProfile(const core::CompanyProfile& p, QString* err);
    QString setting(const QString& key);
    bool setSetting(const QString& key, const QString& value, QString* err = nullptr);

    core::IGroupRepository&      groups();
    core::ILedgerRepository&     ledgers();
    core::IStockGroupRepository& stockGroups();
    core::IUnitRepository&       units();
    core::IStockItemRepository&  stockItems();
    core::IGodownRepository&     godowns();
    core::ICostCentreRepository& costCentres();
    core::IEmployeeRepository&   employees();
    core::IVoucherRepository&    vouchers();

    QVector<core::Payslip> listPayslips(const QDate& fyDate, const QString& monthYYYYMM);
    bool savePayslip(const QDate& fyDate, core::Payslip& slip, QString* err);

    // Financial-year voucher files.
    bool hasFinancialYear(const QDate& d) const;
    QStringList financialYears() const;                       // e.g. ["2025-26", "2026-27"]
    // Returns the voucher database for the year of `d`; creates the file if allowed.
    Db* voucherDb(const QDate& d, bool createIfMissing, QString* err);

    // For repositories: run `body` in one transaction on `db`, flagging the manifest "dirty"
    // around it and refreshing the file's checksum afterwards.
    Db& masters() { return m_masters; }
    bool transact(Db& db, const QString& fileName, const std::function<bool(QString*)>& body, QString* err);

    QDate periodFrom, periodTo;   // period shown by reports (F2 changes it); default = current financial year
    QDate lastVoucherDate;   // remembered so the next voucher starts on the same date (like Tally)

private:
    CompanySession();
    FileEntry* entry(const QString& name);
    void initRepos();

    QString m_dir;
    QString m_password;      // kept in memory only, to unlock new yearly files
    CompanyManifest m_manifest;
    ManifestStore m_meta;                                 // encrypted company.zmeta, kept open
    Db m_masters;
    std::map<QString, std::unique_ptr<Db>> m_vouchers;   // key = FY label
    std::unique_ptr<SqliteGroupRepository>      m_groups;
    std::unique_ptr<SqliteLedgerRepository>     m_ledgers;
    std::unique_ptr<SqliteStockGroupRepository> m_stockGroups;
    std::unique_ptr<SqliteUnitRepository>       m_units;
    std::unique_ptr<SqliteStockItemRepository>  m_stockItems;
    std::unique_ptr<SqliteGodownRepository>     m_godowns;
    std::unique_ptr<SqliteCostCentreRepository> m_costCentres;
    std::unique_ptr<SqliteEmployeeRepository>   m_employees;
    std::unique_ptr<SqliteVoucherRepository>    m_voucherRepo;
};

} // namespace storage
