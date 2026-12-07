#include "storage/ManifestStore.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace storage {

namespace {

bool parseLegacyJson(const QByteArray& raw, CompanyManifest* m) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) return false;
    const QJsonObject o = doc.object();
    m->companyId = o["companyId"].toString();
    m->companyName = o["companyName"].toString();
    m->formatVersion = o["formatVersion"].toInt(1);
    m->createdUtc = o["createdUtc"].toString();
    m->dirty = o["dirty"].toBool(false);
    for (const QJsonValue& v : o["files"].toArray()) {
        const QJsonObject fo = v.toObject();
        m->files.push_back({fo["name"].toString(), fo["sha256"].toString(), fo["schemaVersion"].toInt(1)});
    }
    return true;
}

} // namespace

bool ManifestStore::createSchema(QString* err) {
    return m_db.exec("CREATE TABLE IF NOT EXISTS meta(k TEXT PRIMARY KEY, v TEXT NOT NULL);"
                     "CREATE TABLE IF NOT EXISTS files(ord INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE,"
                     "                                sha256 TEXT NOT NULL, schema_version INTEGER NOT NULL);", err)
        && m_db.setUserVersion(1, err);
}

bool ManifestStore::open(const QString& dir, const QString& password, bool create, CompanyManifest* out, QString* err) {
    const QString path = QDir(dir).filePath(CompanyFolder::manifestFileName());
    if (create) return m_db.open(path, password, true, err) && createSchema(err);

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err) *err = QStringLiteral("This is not a ZBooks company folder (company.zmeta not found).");
        return false;
    }
    const QByteArray head = f.read(1);
    if (head == "{") {                                    // older build: plain JSON manifest -> upgrade to encrypted
        const QByteArray raw = head + f.readAll();
        f.close();
        CompanyManifest legacy;
        if (!parseLegacyJson(raw, &legacy)) { if (err) *err = QStringLiteral("The company manifest is damaged."); return false; }
        // The password can only be checked against an encrypted file: use the first data file for that.
        Db probe;
        const QString first = legacy.files.isEmpty() ? QString() : QDir(dir).filePath(legacy.files[0].name);
        if (first.isEmpty() || !probe.open(first, password, false, err)) return false;
        probe.close();
        if (!QFile::remove(path)) { if (err) *err = QStringLiteral("Could not upgrade the company manifest."); return false; }
        QString e;
        if (!m_db.open(path, password, true, &e) || !createSchema(&e) || !write(legacy, &e)) {
            m_db.close();
            QFile::remove(path);
            QFile restore(path);                          // put the old file back: nothing is lost
            if (restore.open(QIODevice::WriteOnly)) restore.write(raw);
            if (err) *err = QStringLiteral("Could not upgrade the company manifest: ") + e;
            return false;
        }
        if (out) *out = legacy;
        return true;
    }
    f.close();
    if (!m_db.open(path, password, false, err)) return false;
    return read(out, err);
}

bool ManifestStore::read(CompanyManifest* out, QString* err) {
    CompanyManifest m;
    {
        Stmt st(m_db, "SELECT k,v FROM meta");
        while (st.step()) {
            const QString k = st.text(0), v = st.text(1);
            if (k == "companyId") m.companyId = v;
            else if (k == "companyName") m.companyName = v;
            else if (k == "formatVersion") m.formatVersion = v.toInt();
            else if (k == "createdUtc") m.createdUtc = v;
            else if (k == "dirty") m.dirty = (v == "1");
        }
    }
    {
        Stmt st(m_db, "SELECT name,sha256,schema_version FROM files ORDER BY ord");
        while (st.step()) m.files.push_back({st.text(0), st.text(1), int(st.int64(2))});
    }
    if (m.formatVersion > CompanyFolder::kFormatVersion) {
        if (err) *err = QStringLiteral("This company was created by a newer version of ZBooks. Please update the software.");
        return false;
    }
    if (out) *out = m;
    return true;
}

bool ManifestStore::write(const CompanyManifest& m, QString* err) {
    if (!m_db.begin(err)) return false;
    bool ok = m_db.exec("DELETE FROM meta; DELETE FROM files;", err);
    auto put = [&](const char* k, const QString& v) {
        if (!ok) return;
        Stmt st(m_db, "INSERT INTO meta(k,v) VALUES(?1,?2)");
        st.bind(1, QString::fromLatin1(k)).bind(2, v);
        if (!st.run()) { ok = false; if (err) *err = st.error(); }
    };
    put("companyId", m.companyId);
    put("companyName", m.companyName);
    put("formatVersion", QString::number(m.formatVersion));
    put("createdUtc", m.createdUtc);
    put("dirty", m.dirty ? "1" : "0");
    int ord = 0;
    for (const FileEntry& e : m.files) {
        if (!ok) break;
        Stmt st(m_db, "INSERT INTO files(ord,name,sha256,schema_version) VALUES(?1,?2,?3,?4)");
        st.bind(1, qint64(++ord)).bind(2, e.name).bind(3, e.sha256).bind(4, qint64(e.schemaVersion));
        if (!st.run()) { ok = false; if (err) *err = st.error(); }
    }
    if (ok) ok = m_db.commit(err);
    if (!ok) m_db.rollback();
    return ok;
}

} // namespace storage
