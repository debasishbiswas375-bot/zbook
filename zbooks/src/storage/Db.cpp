#include "storage/Db.h"
#if __has_include(<sqlcipher/sqlite3.h>)
#  include <sqlcipher/sqlite3.h>   // vcpkg / Windows layout
#else
#  include <sqlite3.h>             // Linux/macOS: pkg-config adds the sqlcipher include dir
#endif

namespace storage {

QString Db::lastError() const { return m_db ? QString::fromUtf8(sqlite3_errmsg(m_db)) : QString(); }

bool Db::open(const QString& path, const QString& password, bool createIfMissing, QString* err) {
    close();
    const int flags = SQLITE_OPEN_READWRITE | (createIfMissing ? SQLITE_OPEN_CREATE : 0);
    if (sqlite3_open_v2(path.toUtf8().constData(), &m_db, flags, nullptr) != SQLITE_OK) {
        if (err) *err = QStringLiteral("Cannot open data file: ") + lastError();
        close();
        return false;
    }
    QString pw = password;
    pw.replace('\'', QStringLiteral("''"));
    if (!exec("PRAGMA key = '" + pw + "';", err)) { close(); return false; }

    // With a wrong key (or a damaged file) the first real read fails.
    if (!exec("SELECT count(*) FROM sqlite_master;")) {
        if (err) *err = QStringLiteral("Wrong password, or the data file is damaged.");
        close();
        return false;
    }
    // DELETE journal keeps the file self-contained after every commit (needed for checksums).
    return exec("PRAGMA foreign_keys = ON; PRAGMA journal_mode = DELETE; PRAGMA synchronous = FULL;", err);
}

void Db::close() {
    if (m_db) { sqlite3_close_v2(m_db); m_db = nullptr; }
}

bool Db::exec(const QString& sql, QString* err) {
    if (!m_db) { if (err) *err = QStringLiteral("Database is not open."); return false; }
    char* msg = nullptr;
    const int rc = sqlite3_exec(m_db, sql.toUtf8().constData(), nullptr, nullptr, &msg);
    if (rc != SQLITE_OK) {
        if (err) *err = msg ? QString::fromUtf8(msg) : lastError();
        sqlite3_free(msg);
        return false;
    }
    return true;
}

int Db::userVersion() {
    Stmt s(*this, "PRAGMA user_version");
    return s.step() ? int(s.int64(0)) : 0;
}

bool Db::setUserVersion(int v, QString* err) { return exec(QStringLiteral("PRAGMA user_version = %1").arg(v), err); }

bool Db::integrityOk() {
    { Stmt s(*this, "PRAGMA integrity_check"); if (!s.step() || s.text(0) != "ok") return false; }
    { Stmt s(*this, "PRAGMA cipher_integrity_check"); if (s.step()) return false; }   // any row = a bad page
    return true;
}

// ---------------- Stmt ----------------
Stmt::Stmt(Db& db, const char* sql) : m_db(db.handle()) {
    if (sqlite3_prepare_v2(m_db, sql, -1, &m_st, nullptr) != SQLITE_OK) m_st = nullptr;
}
Stmt::~Stmt() { if (m_st) sqlite3_finalize(m_st); }

Stmt& Stmt::bind(int i, const QString& v) {
    if (m_st) { const QByteArray b = v.toUtf8(); sqlite3_bind_text(m_st, i, b.constData(), b.size(), SQLITE_TRANSIENT); }
    return *this;
}
Stmt& Stmt::bind(int i, qint64 v) { if (m_st) sqlite3_bind_int64(m_st, i, v); return *this; }
Stmt& Stmt::bindNull(int i)       { if (m_st) sqlite3_bind_null(m_st, i);     return *this; }

bool Stmt::step() { return m_st && sqlite3_step(m_st) == SQLITE_ROW; }
bool Stmt::run()  { return m_st && sqlite3_step(m_st) == SQLITE_DONE; }

QString Stmt::text(int col) const {
    const unsigned char* t = sqlite3_column_text(m_st, col);
    return t ? QString::fromUtf8(reinterpret_cast<const char*>(t)) : QString();
}
qint64 Stmt::int64(int col) const { return sqlite3_column_int64(m_st, col); }
QString Stmt::error() const { return QString::fromUtf8(sqlite3_errmsg(m_db)); }

} // namespace storage
