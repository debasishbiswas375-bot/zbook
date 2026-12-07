#pragma once
#include <QString>
#include "storage/CompanyFolder.h"
#include "storage/Db.h"

namespace storage {

// company.zmeta is itself an encrypted (SQLCipher) file, protected by the same password, so the company
// name, file list and checksums are unreadable and tamper-proof too. Companies made by earlier builds with a
// plain-JSON manifest are upgraded automatically the first time they are opened with the right password.
class ManifestStore {
public:
    // create == false: open + read into *out. create == true: make a new, empty store.
    bool open(const QString& dir, const QString& password, bool create, CompanyManifest* out, QString* err);
    bool write(const CompanyManifest& m, QString* err);   // one transaction: all or nothing
    void close() { m_db.close(); }

private:
    bool read(CompanyManifest* out, QString* err);
    bool createSchema(QString* err);
    Db m_db;
};

} // namespace storage
