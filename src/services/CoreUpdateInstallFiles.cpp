#include "services/CoreUpdateInstallFiles.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryDir>

#include <algorithm>

#include "common/JsonFile.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/ICoreBackend.h"

namespace {

bool containsWildcard(const QString& value)
{
    return value.contains(QChar('*')) || value.contains(QChar('?'));
}

bool isGeoDataFile(const QString& fileName)
{
    const QString normalized = fileName.trimmed().toLower();
    return normalized.startsWith(QStringLiteral("geo")) && normalized.endsWith(QStringLiteral(".dat"));
}

// Whether the archive marked this entry executable.
//
// The permission bits rather than QFileInfo::isExecutable(), which on Windows answers from the file
// extension and would call an extensionless core executable while calling a ".exe" one the same.
// Windows carries no executable bit at all, so this is false there by construction and the caller's
// markExecutable() is a no-op -- which is the correct behaviour rather than an accident.
bool hasExecutableBit(const QFileInfo& fileInfo)
{
    const QFile::Permissions permissions = fileInfo.permissions();
    return permissions.testFlag(QFileDevice::ExeOwner)
        || permissions.testFlag(QFileDevice::ExeGroup)
        || permissions.testFlag(QFileDevice::ExeOther);
}

QString resolveExtractionRoot(const QString& extractionDirectory)
{
    QDir dir(extractionDirectory);
    if (!dir.exists()) {
        return extractionDirectory;
    }

    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Readable);
    const QFileInfoList directories = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (files.isEmpty() && directories.size() == 1) {
        return directories.constFirst().absoluteFilePath();
    }

    return extractionDirectory;
}

} // namespace

QString CoreUpdateInstallFiles::findFirstExistingFile(const QString& directoryPath, const QStringList& patterns)
{
    for (const QString& pattern : patterns) {
        const QString absolutePattern = QDir(directoryPath).filePath(pattern);
        const QFileInfo info(absolutePattern);
        if (!containsWildcard(info.fileName())) {
            if (QFileInfo::exists(absolutePattern)) {
                return QDir::toNativeSeparators(QFileInfo(absolutePattern).absoluteFilePath());
            }
            continue;
        }

        QDir dir(info.path());
        if (!dir.exists()) {
            continue;
        }

        const QFileInfoList matches = dir.entryInfoList(
            QStringList{info.fileName()},
            QDir::Files | QDir::NoSymLinks | QDir::Readable,
            QDir::Name | QDir::IgnoreCase);
        if (!matches.isEmpty()) {
            return QDir::toNativeSeparators(matches.constFirst().absoluteFilePath());
        }
    }

    return {};
}

bool CoreUpdateInstallFiles::hasAnyInstalledCore(const QString& targetDirectory)
{
    for (const ICoreBackend* backend : coreBackends()) {
        if (backend == nullptr || backend->executableNames().isEmpty()) {
            continue;
        }

        if (!findFirstExistingFile(targetDirectory, backend->executableNames()).isEmpty()) {
            return true;
        }
    }

    return false;
}

OperationResult CoreUpdateInstallFiles::writeBytesToFile(const QString& filePath, const QByteArray& content)
{
    const QFileInfo fileInfo(filePath);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return OperationResult::fail(
            QCoreApplication::translate("CoreUpdateService", "Failed to create the target directory for %1.")
                .arg(QDir::toNativeSeparators(filePath)));
    }

    const JsonFile::WriteResult written = JsonFile::writeFileAtomically(filePath, content);
    if (!written.ok) {
        const QString path = QDir::toNativeSeparators(filePath);
        switch (written.stage) {
        case JsonFile::WriteFailureStage::Open:
            return OperationResult::fail(
                QCoreApplication::translate("CoreUpdateService", "Failed to open %1 for writing.").arg(path));
        case JsonFile::WriteFailureStage::Write:
            return OperationResult::fail(
                QCoreApplication::translate("CoreUpdateService", "Failed to write %1.").arg(path));
        case JsonFile::WriteFailureStage::Commit:
            return OperationResult::fail(
                QCoreApplication::translate("CoreUpdateService", "Failed to save %1.").arg(path));
        case JsonFile::WriteFailureStage::None:
            break;
        }
        return OperationResult::fail(
            QCoreApplication::translate("CoreUpdateService", "Failed to save %1.").arg(path));
    }

    return OperationResult::ok();
}

void CoreUpdateInstallFiles::markExecutable(const QString& filePath)
{
    QFile::setPermissions(
        filePath,
        QFile::permissions(filePath)
            | QFileDevice::ExeOwner
            | QFileDevice::ExeGroup
            | QFileDevice::ExeOther);
}

OperationResult CoreUpdateInstallFiles::copyExtractedFiles(
    const QString& extractionDirectory,
    const QString& targetDirectory,
    bool ignoreGeoFiles)
{
    struct Entry {
        QString sourcePath;
        QString relativePath;
        QString targetPath;
        bool executable = false;
        // Rollback state, filled by the backup pass before anything is
        // overwritten: where the previous bytes were parked, or that the
        // target did not exist and a rollback deletes it instead.
        bool targetExisted = false;
        QString backupPath;
        QFile::Permissions targetPermissions;
    };

    const QString sourceRoot = resolveExtractionRoot(extractionDirectory);
    QList<Entry> entries;
    QDirIterator iterator(sourceRoot, QDir::Files | QDir::NoSymLinks | QDir::Readable, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString sourcePath = iterator.next();
        const QFileInfo sourceInfo(sourcePath);
        if (ignoreGeoFiles && isGeoDataFile(sourceInfo.fileName())) {
            continue;
        }

        Entry entry;
        entry.sourcePath = sourcePath;
        entry.relativePath = QDir(sourceRoot).relativeFilePath(sourcePath);
        entry.targetPath = QDir(targetDirectory).filePath(entry.relativePath);
        entry.executable = hasExecutableBit(sourceInfo);
        entries.append(entry);
    }
    // A fixed order, so an install (and its rollback) does not depend on the
    // filesystem's directory order.
    std::sort(entries.begin(), entries.end(), [](const Entry& left, const Entry& right) {
        return left.relativePath < right.relativePath;
    });

    // Back up every target that is about to be overwritten before writing
    // any of them. Each single write is atomic (QSaveFile), but a package is
    // several files: without this, a failure on the third file left the
    // first two new and the rest old -- a mixed install the restart then
    // tried to run. Backups are files in a temporary directory, not memory:
    // geo databases in the same package can be tens of megabytes. A backup
    // that cannot be made aborts the install before anything is touched,
    // because installing without a way back is the failure being fixed.
    QTemporaryDir backupDirectory;
    if (!entries.isEmpty() && !backupDirectory.isValid()) {
        return OperationResult::fail(QCoreApplication::translate(
            "CoreUpdateService", "Failed to create a backup directory for the update."));
    }
    for (int index = 0; index < entries.size(); ++index) {
        Entry& entry = entries[index];
        const QFileInfo targetInfo(entry.targetPath);
        entry.targetExisted = targetInfo.exists();
        if (!entry.targetExisted) {
            continue;
        }
        entry.targetPermissions = QFile::permissions(entry.targetPath);
        entry.backupPath = QDir(backupDirectory.path()).filePath(QString::number(index));
        // QFile::copy of a directory succeeds (empty file) on macOS, so a
        // non-file target must fail the backup explicitly on every platform.
        if (!targetInfo.isFile() || !QFile::copy(entry.targetPath, entry.backupPath)) {
            return OperationResult::fail(
                QCoreApplication::translate(
                    "CoreUpdateService", "Failed to back up %1 before installing the update.")
                    .arg(QDir::toNativeSeparators(entry.targetPath)));
        }
    }

    // Best effort by necessity: the original failure is the one reported,
    // and a rollback write that also fails leaves that file as the failed
    // install left it rather than masking why the install failed.
    const auto rollback = [&entries](int lastAttemptedIndex) {
        for (int index = lastAttemptedIndex; index >= 0; --index) {
            const Entry& entry = entries.at(index);
            if (!entry.targetExisted) {
                QFile::remove(entry.targetPath);
                continue;
            }
            QFile backupFile(entry.backupPath);
            if (backupFile.open(QIODevice::ReadOnly)) {
                const OperationResult restored = writeBytesToFile(entry.targetPath, backupFile.readAll());
                if (restored.success) {
                    QFile::setPermissions(entry.targetPath, entry.targetPermissions);
                }
            }
        }
    };

    for (int index = 0; index < entries.size(); ++index) {
        const Entry& entry = entries.at(index);

        QFile sourceFile(entry.sourcePath);
        if (!sourceFile.open(QIODevice::ReadOnly)) {
            rollback(index - 1);
            return OperationResult::fail(
                QCoreApplication::translate("CoreUpdateService", "Failed to open %1 for reading.")
                    .arg(QDir::toNativeSeparators(entry.sourcePath)));
        }

        const OperationResult writeResult = writeBytesToFile(entry.targetPath, sourceFile.readAll());
        if (!writeResult.success) {
            // The failed write itself is atomic, so its target still holds
            // the old bytes (or still does not exist); only the files
            // before it need putting back.
            rollback(index - 1);
            return writeResult;
        }

        // The executable bit travels with the archive, not with the bytes: an Xray or mihomo .zip
        // and a sing-box .tar.gz both mark the core executable, and writeBytesToFile would drop
        // that on the floor and leave a core macOS refuses to start.
        if (entry.executable) {
            markExecutable(entry.targetPath);
        }
    }

    return OperationResult::ok();
}
