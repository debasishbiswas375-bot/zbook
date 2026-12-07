#pragma once
#include <QString>
#include <QtGlobal>

struct sqlite3;
struct sqlite3_stmt;

namespace storage {

// Thin RAII wrapper over an encrypted (SQLCipher) database file.
class Db {
public:
    Db() = default;
    ~Db() { close(); }
    Db(const Db&) = delete;
    Db& operator=(const Db&) = delete;

    // Opens (or creates) the file and unlocks it with the password.
    // Fails with a clear message on a wrong password or a damaged file.
    bool open(const QString& path, const QString& password, bool createIfMissing, QString* err);
    void close();
    bool isOpen() const { return m_db != nullptr; }

    bool exec(const QString& sql, QString* err = nullptr);
    bool begin(QString* err = nullptr)    { return exec("BEGIN IMMEDIATE", err); }
    bool commit(QString* err = nullptr)   { return exec("COMMIT", err); }
    bool rollback()                       { return exec("ROLLBACK"); }

    int  userVersion();                              // schema version stored inside the file
    bool setUserVersion(int v, QString* err = nullptr);
    bool integrityOk();                              // structural + encryption-page check

    QString lastError() const;
    sqlite3* handle() const { return m_db; }

private:
    sqlite3* m_db = nullptr;
};

// Prepared statement. Parameters are 1-based (?1, ?2 ...), columns are 0-based.
class Stmt {
public:
    Stmt(Db& db, const char* sql);
    ~Stmt();
    Stmt(const Stmt&) = delete;
    Stmt& operator=(const Stmt&) = delete;

    bool ok() const { return m_st != nullptr; }
    Stmt& bind(int i, const QString& v);
    Stmt& bind(int i, qint64 v);
    Stmt& bindNull(int i);
    bool step();      // true when a row is available
    bool run();       // for INSERT/UPDATE: true when finished without error
    QString text(int col) const;
    qint64 int64(int col) const;
    QString error() const;

private:
    sqlite3* m_db;
    sqlite3_stmt* m_st = nullptr;
};

} // namespace storage
