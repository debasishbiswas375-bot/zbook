#include "storage/CompanyFolder.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace storage {

QString CompanyFolder::safeFolderName(const QString& name) {
    QString out;
    for (const QChar c : name.trimmed())
        out += (c.isLetterOrNumber() || c == ' ' || c == '-' || c == '_') ? c : QChar('_');
    return out.isEmpty() ? QStringLiteral("Company") : out;
}

QString CompanyFolder::fileSha256(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    return QString::fromLatin1(h.result().toHex());
}

bool CompanyFolder::backupFolder(const QString& dir, const CompanyManifest& m, QString* err) {
    QDir root(dir);
    const QString rel = "backup/" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    if (!root.mkpath(rel)) { if (err) *err = QStringLiteral("Could not create the backup folder."); return false; }
    QStringList names{manifestFileName()};
    for (const FileEntry& e : m.files) names << e.name;
    for (const QString& n : names) {
        if (!QFile::copy(root.filePath(n), root.filePath(rel + "/" + n))) {
            if (err) *err = QStringLiteral("Could not back up ") + n;
            return false;
        }
    }
    return true;
}

bool CompanyFolder::copyFolder(const QString& from, const QString& to, QString* err) {
    const QDir src(from);
    if (!QDir().mkpath(to)) { if (err) *err = QStringLiteral("Could not create ") + to; return false; }
    const auto entries = src.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& fi : entries) {
        if (fi.isDir()) {
            if (fi.fileName() == "backup") continue;
            if (!copyFolder(fi.absoluteFilePath(), QDir(to).filePath(fi.fileName()), err)) return false;
        } else if (!QFile::copy(fi.absoluteFilePath(), QDir(to).filePath(fi.fileName()))) {
            if (err) *err = QStringLiteral("Could not copy ") + fi.fileName();
            return false;
        }
    }
    return true;
}

} // namespace storage
