#pragma once
#include <QString>
#include <QVector>

namespace storage {

struct FileEntry {
    QString name;              // e.g. "masters.zdb"
    QString sha256;            // checksum, to detect tampering / corruption
    int     schemaVersion = 1; // per-file schema version (used by migrations)
};

struct CompanyManifest {
    QString companyId;
    QString companyName;
    int     formatVersion = 1; // overall company-folder version
    QString createdUtc;
    bool    dirty = false;     // true while a write is in progress (crash detection)
    QVector<FileEntry> files;
};

// Low-level helpers for the company folder. Most code should use CompanySession instead.
//   MyCompany/
//     company.zmeta   encrypted manifest (file list + checksums), see ManifestStore
//     masters.zdb     encrypted: groups, ledgers
//     attach/         attachments
//     backup/<time>/  automatic copies made before any upgrade
class CompanyFolder {
public:
    static constexpr int kFormatVersion = 1;
    static QString manifestFileName() { return QStringLiteral("company.zmeta"); }

    static QString safeFolderName(const QString& companyName);
    static QString fileSha256(const QString& path);
    static bool backupFolder(const QString& dir, const CompanyManifest& m, QString* err);
    // Copies the whole company folder (except its automatic backup/ folder) for a manual backup.
    static bool copyFolder(const QString& from, const QString& to, QString* err);
};

} // namespace storage
