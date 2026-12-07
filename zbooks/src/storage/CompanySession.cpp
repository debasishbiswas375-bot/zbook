#include "storage/CompanySession.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QUuid>
#include "core/FinancialYear.h"
#include "storage/MastersSchema.h"
#include "storage/SqliteRepositories.h"
#include "storage/VouchersSchema.h"

namespace storage {

namespace { const QString kMastersFile = QStringLiteral("masters.zdb"); }

CompanySession::CompanySession() = default;
CompanySession::~CompanySession() { m_vouchers.clear(); m_masters.close(); m_meta.close(); }

core::IGroupRepository&      CompanySession::groups()      { return *m_groups; }
core::ILedgerRepository&     CompanySession::ledgers()     { return *m_ledgers; }
core::IStockGroupRepository& CompanySession::stockGroups() { return *m_stockGroups; }
core::IUnitRepository&       CompanySession::units()       { return *m_units; }
core::IStockItemRepository&  CompanySession::stockItems()  { return *m_stockItems; }
core::IVoucherRepository&    CompanySession::vouchers()    { return *m_voucherRepo; }

void CompanySession::initRepos() {
    m_groups      = std::make_unique<SqliteGroupRepository>(*this);
    m_ledgers     = std::make_unique<SqliteLedgerRepository>(*this);
    m_stockGroups = std::make_unique<SqliteStockGroupRepository>(*this);
    m_units       = std::make_unique<SqliteUnitRepository>(*this);
    m_stockItems  = std::make_unique<SqliteStockItemRepository>(*this);
    m_voucherRepo = std::make_unique<SqliteVoucherRepository>(*this);
}

FileEntry* CompanySession::entry(const QString& name) {
    for (FileEntry& e : m_manifest.files) if (e.name == name) return &e;
    return nullptr;
}

bool CompanySession::hasFinancialYear(const QDate& d) const { return m_vouchers.count(core::fyLabel(d)) > 0; }

QStringList CompanySession::financialYears() const {
    QStringList out;
    for (const auto& kv : m_vouchers) out << kv.first;
    return out;
}

std::unique_ptr<CompanySession> CompanySession::create(const QString& dir, const QString& name,
                                                       const QString& password, QString* err) {
    auto fail = [&](const QString& msg) -> std::unique_ptr<CompanySession> { if (err) *err = msg; return nullptr; };
    if (name.trimmed().isEmpty()) return fail(QStringLiteral("Company name cannot be empty."));
    if (password.size() < 6)      return fail(QStringLiteral("Password must be at least 6 characters."));

    QDir d(dir);
    if (d.exists() && !d.isEmpty()) return fail(QStringLiteral("That folder already exists and is not empty."));
    if (!d.mkpath(".") || !d.mkpath("attach")) return fail(QStringLiteral("Could not create the company folder."));

    std::unique_ptr<CompanySession> s(new CompanySession);
    s->m_dir = dir;
    s->m_password = password;
    s->m_manifest.companyId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    s->m_manifest.companyName = name.trimmed();
    s->m_manifest.formatVersion = CompanyFolder::kFormatVersion;
    s->m_manifest.createdUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    QString e;
    const QString path = d.filePath(kMastersFile);
    bool ok = s->m_meta.open(dir, password, true, nullptr, &e)
           && s->m_masters.open(path, password, true, &e)
           && masters::migrate(s->m_masters, &e)
           && masters::seedDefaults(s->m_masters, &e);
    if (ok) {
        s->m_manifest.files.push_back({kMastersFile, CompanyFolder::fileSha256(path), masters::kLatestVersion});
        ok = s->m_meta.write(s->m_manifest, &e);
    }
    if (!ok) {                       // leave nothing half-made behind
        s.reset();
        QDir(dir).removeRecursively();
        return fail(e);
    }
    s->initRepos();
    return s;
}

std::unique_ptr<CompanySession> CompanySession::open(const QString& dir, const QString& password, QString* err) {
    auto fail = [&](const QString& msg) -> std::unique_ptr<CompanySession> { if (err) *err = msg; return nullptr; };

    std::unique_ptr<CompanySession> s(new CompanySession);
    s->m_dir = dir;
    s->m_password = password;
    QString e;
    if (!s->m_meta.open(dir, password, false, &s->m_manifest, &e)) return fail(e);
    if (!s->entry(kMastersFile))
        return fail(QStringLiteral("The manifest does not list masters.zdb - the company folder is damaged."));

    bool changed = false, backedUp = false;
    for (FileEntry& fe : s->m_manifest.files) {     // masters.zdb first, then each financial year
        const bool isMasters = (fe.name == kMastersFile);
        const QString fy = core::fyFromFileName(fe.name);
        if (!isMasters && fy.isEmpty()) return fail(QStringLiteral("Unknown data file in manifest: ") + fe.name);

        const QString path = QDir(dir).filePath(fe.name);
        if (!QFile::exists(path)) return fail(QStringLiteral("Missing file: ") + fe.name);

        // Checksum differs: tampering/damage, OR the app was killed between a commit and the manifest
        // update. The "dirty" flag tells the two apart.
        const bool mismatch = CompanyFolder::fileSha256(path) != fe.sha256;
        if (mismatch && !s->m_manifest.dirty)
            return fail(fe.name + QStringLiteral(" was changed or is damaged (checksum mismatch). Restore it from a backup."));

        Db* db = isMasters ? &s->m_masters
                           : s->m_vouchers.emplace(fy, std::make_unique<Db>()).first->second.get();
        if (!db->open(path, password, false, &e)) return fail(e);
        if (mismatch && !db->integrityOk())
            return fail(fe.name + QStringLiteral(" failed its integrity check after an unexpected shutdown. Restore it from a backup."));

        const int latest = isMasters ? masters::kLatestVersion : vouchers::kLatestVersion;
        const int version = db->userVersion();
        if (version > latest)
            return fail(fe.name + QStringLiteral(" was created by a newer version of ZBooks. Please update the software."));

        bool migrated = false;
        if (version < latest) {
            if (!backedUp) {
                if (!CompanyFolder::backupFolder(dir, s->m_manifest, &e)) return fail(QStringLiteral("Could not back up before upgrading: ") + e);
                backedUp = true;
            }
            const bool ok = isMasters ? masters::migrate(*db, &e) : vouchers::migrate(*db, &e);
            if (!ok) return fail(QStringLiteral("Upgrade failed; your data is unchanged and a backup is in the backup folder. ") + e);
            migrated = true;
        }
        if (mismatch || migrated || fe.schemaVersion != latest) {
            fe.schemaVersion = latest;
            fe.sha256 = CompanyFolder::fileSha256(path);
            changed = true;
        }
    }
    if (changed || s->m_manifest.dirty) {
        s->m_manifest.dirty = false;
        if (!s->m_meta.write(s->m_manifest, &e)) return fail(e);
    }
    s->initRepos();
    return s;
}

Db* CompanySession::voucherDb(const QDate& d, bool createIfMissing, QString* err) {
    const QString fy = core::fyLabel(d);
    const auto it = m_vouchers.find(fy);
    if (it != m_vouchers.end()) return it->second.get();
    if (!createIfMissing) return nullptr;

    const QString file = core::vouchersFileName(fy);
    const QString path = QDir(m_dir).filePath(file);
    const bool existed = QFile::exists(path);
    auto db = std::make_unique<Db>();
    if (!db->open(path, m_password, true, err) || !vouchers::migrate(*db, err)) {
        db->close();
        if (!existed) QFile::remove(path);
        return nullptr;
    }
    // File first, manifest second: a crash in between leaves only an unlisted (harmless) empty file.
    m_manifest.files.push_back({file, CompanyFolder::fileSha256(path), vouchers::kLatestVersion});
    if (!m_meta.write(m_manifest, err)) {
        m_manifest.files.pop_back();
        db->close();
        return nullptr;
    }
    Db* raw = db.get();
    m_vouchers.emplace(fy, std::move(db));
    return raw;
}

bool CompanySession::transact(Db& db, const QString& fileName, const std::function<bool(QString*)>& body, QString* err) {
    FileEntry* fe = entry(fileName);
    if (!fe) { if (err) *err = QStringLiteral("Unknown data file: ") + fileName; return false; }

    // 1) mark dirty on disk BEFORE touching the data file
    m_manifest.dirty = true;
    if (!m_meta.write(m_manifest, err)) { m_manifest.dirty = false; return false; }

    // 2) all-or-nothing change
    bool ok = db.begin(err) && body(err);
    if (ok) ok = db.commit(err);
    if (!ok) db.rollback();

    // 3) refresh checksum + clear the flag. If this step is lost (crash), the next open sees
    //    dirty + mismatch, runs the integrity check, and repairs the manifest itself.
    fe = entry(fileName);
    fe->sha256 = CompanyFolder::fileSha256(QDir(m_dir).filePath(fileName));
    m_manifest.dirty = false;
    QString ignored;
    m_meta.write(m_manifest, &ignored);
    return ok;
}

bool CompanySession::backupTo(const QString& destDir, QString* err) {
    if (QDir(destDir).exists() && !QDir(destDir).isEmpty()) {
        if (err) *err = QStringLiteral("The backup folder already exists and is not empty.");
        return false;
    }
    return CompanyFolder::copyFolder(m_dir, destDir, err);
}

} // namespace storage
