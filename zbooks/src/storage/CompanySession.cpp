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
core::IGodownRepository&     CompanySession::godowns()     { return *m_godowns; }
core::ICostCentreRepository& CompanySession::costCentres() { return *m_costCentres; }
core::IEmployeeRepository&   CompanySession::employees()   { return *m_employees; }
core::IVoucherRepository&    CompanySession::vouchers()    { return *m_voucherRepo; }

void CompanySession::initRepos() {
    m_groups      = std::make_unique<SqliteGroupRepository>(*this);
    m_ledgers     = std::make_unique<SqliteLedgerRepository>(*this);
    m_stockGroups = std::make_unique<SqliteStockGroupRepository>(*this);
    m_units       = std::make_unique<SqliteUnitRepository>(*this);
    m_stockItems  = std::make_unique<SqliteStockItemRepository>(*this);
    m_godowns     = std::make_unique<SqliteGodownRepository>(*this);
    m_costCentres = std::make_unique<SqliteCostCentreRepository>(*this);
    m_employees   = std::make_unique<SqliteEmployeeRepository>(*this);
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

core::CompanyProfile CompanySession::profile() {
    core::CompanyProfile p;
    Stmt st(m_masters, "SELECT key, value FROM company_settings");
    while (st.step()) {
        const QString k = st.text(0);
        const QString v = st.text(1);
        if (k == "gstin") p.gstin = v;
        else if (k == "state_name") p.stateName = v;
        else if (k == "address") p.address = v;
        else if (k == "gsp_auth_url") p.gspAuthUrl = v;
        else if (k == "gsp_einv_url") p.gspEinvoiceUrl = v;
        else if (k == "gsp_ewb_url") p.gspEwbUrl = v;
        else if (k == "gsp_gstr1_url") p.gspGstr1Url = v;
        else if (k == "gsp_gstr3b_url") p.gspGstr3bUrl = v;
        else if (k == "gsp_client_id") p.gspClientId = v;
        else if (k == "gsp_client_secret") p.gspClientSecret = v;
        else if (k == "gsp_username") p.gspUsername = v;
        else if (k == "gsp_password") p.gspPassword = v;
    }
    return p;
}

bool CompanySession::saveProfile(const core::CompanyProfile& p, QString* err) {
    return transact(m_masters, QStringLiteral("masters.zdb"), [&](QString* e) {
        auto put = [&](const char* k, const QString& val) {
            Stmt st(m_masters, "INSERT INTO company_settings(key,value) VALUES(?1,?2) "
                               "ON CONFLICT(key) DO UPDATE SET value=excluded.value");
            st.bind(1, QString::fromLatin1(k)).bind(2, val.trimmed());
            if (!st.run()) { if (e) *e = st.error(); return false; }
            return true;
        };
        return put("gstin", p.gstin.toUpper()) && put("state_name", p.stateName) && put("address", p.address) &&
               put("gsp_auth_url", p.gspAuthUrl) && put("gsp_einv_url", p.gspEinvoiceUrl) &&
               put("gsp_ewb_url", p.gspEwbUrl) && put("gsp_gstr1_url", p.gspGstr1Url) &&
               put("gsp_gstr3b_url", p.gspGstr3bUrl) && put("gsp_client_id", p.gspClientId) &&
               put("gsp_client_secret", p.gspClientSecret) && put("gsp_username", p.gspUsername) &&
               put("gsp_password", p.gspPassword);
    }, err);
}

QVector<core::Payslip> CompanySession::listPayslips(const QDate& fyDate, const QString& monthYYYYMM) {
    QVector<core::Payslip> out;
    Db* db = voucherDb(fyDate, false, nullptr);
    if (!db) return out;
    Stmt st(*db, "SELECT id,employee_id,month_ym,days_worked,total_days,basic_paise,hra_paise,allow_paise,pf_paise,pt_paise,tds_paise "
                 "FROM payslips WHERE (?1='' OR month_ym=?1) ORDER BY month_ym, employee_id");
    st.bind(1, monthYYYYMM);
    while (st.step()) {
        out.push_back({st.text(0), st.text(1), st.text(2), int(st.int64(3)), int(st.int64(4)),
                       st.int64(5), st.int64(6), st.int64(7), st.int64(8), st.int64(9), st.int64(10)});
    }
    return out;
}

bool CompanySession::savePayslip(const QDate& fyDate, core::Payslip& slip, QString* err) {
    Db* db = voucherDb(fyDate, true, err);
    if (!db) return false;
    if (slip.id.isEmpty()) slip.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString file = core::vouchersFileName(core::fyLabel(fyDate));
    return transact(*db, file, [&](QString* e) {
        Stmt up(*db, "INSERT INTO payslips(id,employee_id,month_ym,days_worked,total_days,basic_paise,hra_paise,allow_paise,pf_paise,pt_paise,tds_paise) "
                     "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11) "
                     "ON CONFLICT(employee_id,month_ym) DO UPDATE SET days_worked=excluded.days_worked, total_days=excluded.total_days, "
                     "basic_paise=excluded.basic_paise, hra_paise=excluded.hra_paise, allow_paise=excluded.allow_paise, "
                     "pf_paise=excluded.pf_paise, pt_paise=excluded.pt_paise, tds_paise=excluded.tds_paise");
        up.bind(1, slip.id).bind(2, slip.employeeId).bind(3, slip.monthYYYYMM)
          .bind(4, qint64(slip.daysWorked)).bind(5, qint64(slip.totalDays))
          .bind(6, qint64(slip.basicEarned)).bind(7, qint64(slip.hra)).bind(8, qint64(slip.allowances))
          .bind(9, qint64(slip.pfDeducted)).bind(10, qint64(slip.ptDeducted)).bind(11, qint64(slip.tdsDeducted));
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

} // namespace storage
