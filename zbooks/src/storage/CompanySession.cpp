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
    auto asBool = [](const QString& v, bool def) {
        if (v == "1" || v.compare("true", Qt::CaseInsensitive) == 0 || v.compare("Yes", Qt::CaseInsensitive) == 0) return true;
        if (v == "0" || v.compare("false", Qt::CaseInsensitive) == 0 || v.compare("No", Qt::CaseInsensitive) == 0) return false;
        return def;
    };
    Stmt st(m_masters, "SELECT key, value FROM company_settings");
    while (st.step()) {
        const QString k = st.text(0);
        const QString v = st.text(1);
        if (k == "gstin") p.gstin = v;
        else if (k == "state_name") p.stateName = v;
        else if (k == "address") p.address = v;
        else if (k == "company_pincode") p.pincode = v;
        else if (k == "gsp_auth_url") p.gspAuthUrl = v;
        else if (k == "gsp_einv_url") p.gspEinvoiceUrl = v;
        else if (k == "gsp_einv_cancel_url") p.gspEinvCancelUrl = v;
        else if (k == "gsp_ewb_url") p.gspEwbUrl = v;
        else if (k == "gsp_ewb_irn_url") p.gspEwbByIrnUrl = v;
        else if (k == "gsp_ewb_veh_url") p.gspEwbVehUrl = v;
        else if (k == "gsp_ewb_ext_url") p.gspEwbExtUrl = v;
        else if (k == "gsp_ewb_cancel_url") p.gspEwbCancelUrl = v;
        else if (k == "gsp_gstr1_url") p.gspGstr1Url = v;
        else if (k == "gsp_gstr2_url") p.gspGstr2Url = v;
        else if (k == "gsp_gstr3b_url") p.gspGstr3bUrl = v;
        else if (k == "gsp_client_id") p.gspClientId = v;
        else if (k == "gsp_client_secret") p.gspClientSecret = v;
        else if (k == "gsp_username") p.gspUsername = v;
        else if (k == "gsp_password") p.gspPassword = v;
        else if (k == "f11_accounts") p.featAccounts = asBool(v, true);
        else if (k == "f11_billwise") p.featBillWise = asBool(v, true);
        else if (k == "f11_cost") p.featCostCentres = asBool(v, true);
        else if (k == "f11_interest") p.featInterest = asBool(v, true);
        else if (k == "f11_inventory") p.featInventory = asBool(v, true);
        else if (k == "f11_acc_inv") p.featIntegrateAccInv = asBool(v, true);
        else if (k == "f11_godowns") p.featGodowns = asBool(v, true);
        else if (k == "f11_batches") p.featBatches = asBool(v, true);
        else if (k == "f11_orders") p.featOrders = asBool(v, true);
        else if (k == "f11_disc") p.featDiscountCol = asBool(v, true);
        else if (k == "f11_gst") p.featGst = asBool(v, true);
        else if (k == "f11_gst_reg") p.gstRegType = v.isEmpty() ? QStringLiteral("Regular") : v;
        else if (k == "f11_einv") p.featEinvoice = asBool(v, true);
        else if (k == "f11_ewb") p.featEwb = asBool(v, true);
        else if (k == "f11_tds") p.featTds = asBool(v, true);
        else if (k == "f11_payroll") p.featPayroll = asBool(v, true);
        else if (k == "f12_v_bal") p.cfgShowBalances = asBool(v, true);
        else if (k == "f12_v_disc") p.cfgShowDiscount = asBool(v, true);
        else if (k == "f12_v_ref") p.cfgShowRef = asBool(v, true);
        else if (k == "f12_v_sup") p.cfgShowSupply = asBool(v, true);
        else if (k == "f12_v_nar") p.cfgShowNarration = asBool(v, true);
        else if (k == "f12_v_skipdt") p.cfgSkipDate = asBool(v, false);
        else if (k == "f12_v_side") p.cfgShowSideList = asBool(v, true);
        else if (k == "f12_v_negcash") p.cfgWarnNegCash = asBool(v, true);
        else if (k == "f12_v_autogst") p.cfgAutoGst = asBool(v, true);
        else if (k == "f12_r_open") p.repShowOpening = asBool(v, true);
        else if (k == "f12_r_txns") p.repShowTxns = asBool(v, true);
        else if (k == "f12_r_close") p.repShowClosing = asBool(v, true);
        else if (k == "f12_r_zero") p.repShowZero = asBool(v, false);
        else if (k == "f12_r_scale") p.repScale = v.toInt();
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
        auto bstr = [](bool b) { return b ? QStringLiteral("1") : QStringLiteral("0"); };
        return put("gstin", p.gstin.toUpper()) && put("state_name", p.stateName) && put("address", p.address) &&
               put("company_pincode", p.pincode) &&
               put("gsp_auth_url", p.gspAuthUrl) && put("gsp_einv_url", p.gspEinvoiceUrl) &&
               put("gsp_einv_cancel_url", p.gspEinvCancelUrl) &&
               put("gsp_ewb_url", p.gspEwbUrl) && put("gsp_ewb_irn_url", p.gspEwbByIrnUrl) &&
               put("gsp_ewb_veh_url", p.gspEwbVehUrl) && put("gsp_ewb_ext_url", p.gspEwbExtUrl) &&
               put("gsp_ewb_cancel_url", p.gspEwbCancelUrl) &&
               put("gsp_gstr1_url", p.gspGstr1Url) && put("gsp_gstr2_url", p.gspGstr2Url) &&
               put("gsp_gstr3b_url", p.gspGstr3bUrl) && put("gsp_client_id", p.gspClientId) &&
               put("gsp_client_secret", p.gspClientSecret) && put("gsp_username", p.gspUsername) &&
               put("gsp_password", p.gspPassword) &&
               put("f11_accounts", bstr(p.featAccounts)) && put("f11_billwise", bstr(p.featBillWise)) &&
               put("f11_cost", bstr(p.featCostCentres)) && put("f11_interest", bstr(p.featInterest)) &&
               put("f11_inventory", bstr(p.featInventory)) && put("f11_acc_inv", bstr(p.featIntegrateAccInv)) &&
               put("f11_godowns", bstr(p.featGodowns)) && put("f11_batches", bstr(p.featBatches)) &&
               put("f11_orders", bstr(p.featOrders)) && put("f11_disc", bstr(p.featDiscountCol)) &&
               put("f11_gst", bstr(p.featGst)) && put("f11_gst_reg", p.gstRegType) &&
               put("f11_einv", bstr(p.featEinvoice)) && put("f11_ewb", bstr(p.featEwb)) &&
               put("f11_tds", bstr(p.featTds)) && put("f11_payroll", bstr(p.featPayroll)) &&
               put("f12_v_bal", bstr(p.cfgShowBalances)) && put("f12_v_disc", bstr(p.cfgShowDiscount)) &&
               put("f12_v_ref", bstr(p.cfgShowRef)) && put("f12_v_sup", bstr(p.cfgShowSupply)) &&
               put("f12_v_nar", bstr(p.cfgShowNarration)) && put("f12_v_skipdt", bstr(p.cfgSkipDate)) &&
               put("f12_v_side", bstr(p.cfgShowSideList)) && put("f12_v_negcash", bstr(p.cfgWarnNegCash)) &&
               put("f12_v_autogst", bstr(p.cfgAutoGst)) &&
               put("f12_r_open", bstr(p.repShowOpening)) && put("f12_r_txns", bstr(p.repShowTxns)) &&
               put("f12_r_close", bstr(p.repShowClosing)) && put("f12_r_zero", bstr(p.repShowZero)) &&
               put("f12_r_scale", QString::number(p.repScale));
    }, err);
}

QString CompanySession::setting(const QString& key) {
    Stmt st(m_masters, "SELECT value FROM company_settings WHERE key=?1");
    st.bind(1, key);
    return st.step() ? st.text(0) : QString();
}

bool CompanySession::setSetting(const QString& key, const QString& value, QString* err) {
    return transact(m_masters, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt st(m_masters, "INSERT INTO company_settings(key,value) VALUES(?1,?2) "
                           "ON CONFLICT(key) DO UPDATE SET value=excluded.value");
        st.bind(1, key).bind(2, value);
        if (!st.run()) { if (e) *e = st.error(); return false; }
        return true;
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
