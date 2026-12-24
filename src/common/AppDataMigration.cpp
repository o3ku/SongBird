#include "common/AppDataMigration.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

bool sameDirectory(const QString& left, const QString& right)
{
    return QDir::cleanPath(left).compare(QDir::cleanPath(right), Qt::CaseInsensitive) == 0;
}

// A free target path for `sourcePath` inside `targetDirectory`: the plain name when
// it is free, otherwise "<base>.legacy-<yyyyMMdd>.<suffix>" (numbered if even that
// is taken). Sets *conflict when the plain name was already occupied.
QString freeTargetPath(const QString& sourcePath, const QString& targetDirectory, bool* conflict)
{
    const QFileInfo sourceInfo(sourcePath);
    const QString plain = QDir(targetDirectory).filePath(sourceInfo.fileName());
    *conflict = QFileInfo::exists(plain);
    if (!*conflict) {
        return plain;
    }

    const QString dated = QStringLiteral("%1.legacy-%2")
                              .arg(sourceInfo.completeBaseName(),
                                   QDate::currentDate().toString(QStringLiteral("yyyyMMdd")));
    const QString suffix = sourceInfo.suffix();
    for (int attempt = 1;; ++attempt) {
        QString name = attempt == 1 ? dated : QStringLiteral("%1-%2").arg(dated).arg(attempt);
        if (!suffix.isEmpty()) {
            name += QLatin1Char('.') + suffix;
        }
        const QString candidate = QDir(targetDirectory).filePath(name);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
}

bool moveFile(const QString& sourcePath, const QString& targetPath)
{
    if (QFile::rename(sourcePath, targetPath)) {
        return true;
    }

    // Rename fails across filesystems; copy-then-remove is the fallback, and the
    // source is only removed once the copy is complete.
    if (!QFile::copy(sourcePath, targetPath)) {
        return false;
    }
    return QFile::remove(sourcePath);
}

void migrateFile(
    const QString& sourcePath,
    const QString& targetDirectory,
    AppDataMigration::Result* result)
{
    if (!QFileInfo::exists(sourcePath)) {
        return;
    }
    if (!QDir().mkpath(targetDirectory)) {
        return;
    }

    bool conflict = false;
    const QString targetPath = freeTargetPath(sourcePath, targetDirectory, &conflict);
    if (moveFile(sourcePath, targetPath)) {
        ++result->movedFiles;
        if (conflict) {
            ++result->keptConflicts;
        }
    }
}

} // namespace

namespace AppDataMigration {

Result migrateLegacyAppData(const QString& legacyDirectory, const QString& currentDirectory)
{
    Result result;
    if (legacyDirectory.trimmed().isEmpty() || currentDirectory.trimmed().isEmpty()
        || sameDirectory(legacyDirectory, currentDirectory)) {
        return result;
    }

    const QDir legacy(legacyDirectory);
    if (!legacy.exists()) {
        return result;
    }

    const QString legacyLogs = legacy.filePath(QStringLiteral("logs"));
    const QString currentLogs = QDir(currentDirectory).filePath(QStringLiteral("logs"));
    const QStringList logNames = QDir(legacyLogs).entryList(QDir::Files, QDir::Name);
    for (const QString& name : logNames) {
        migrateFile(QDir(legacyLogs).filePath(name), currentLogs, &result);
    }

    migrateFile(legacy.filePath(QStringLiteral("shutdown-hang.log")), currentDirectory, &result);

    // Only ever rmdir, never removeRecursively: a legacy directory that still holds
    // something (an unknown file, a log that would not move) stays for the next start.
    QDir().rmdir(legacyLogs);
    result.legacyDirectoryRemoved = QDir().rmdir(legacyDirectory);
    return result;
}

} // namespace AppDataMigration
