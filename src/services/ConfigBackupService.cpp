#include "services/ConfigBackupService.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStringList>
#include <QUuid>

#include <utility>

#include "common/AppPaths.h"
#include "persistence/JsonConfigRepository.h"
#include "persistence/JsonConfigStateSerialization.h"
#include "services/ConfigBackupStateDocument.h"

namespace {

OperationResult pruneBackupDirectory(const QString& directoryPath, int maxBackupFileCount)
{
    QDir directory(directoryPath);
    QFileInfoList backupFiles = directory.entryInfoList(
        QStringList{QStringLiteral("songbird_*.json")},
        QDir::Files | QDir::NoDotAndDotDot);
    if (backupFiles.size() <= maxBackupFileCount) {
        return OperationResult::ok(QString());
    }

    std::sort(backupFiles.begin(), backupFiles.end(), [](const QFileInfo& left, const QFileInfo& right) {
        if (left.lastModified() == right.lastModified()) {
            return left.fileName() > right.fileName();
        }
        return left.lastModified() > right.lastModified();
    });

    for (int i = maxBackupFileCount; i < backupFiles.size(); ++i) {
        if (!QFile::remove(backupFiles.at(i).absoluteFilePath())) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to remove an old backup file."));
        }
    }

    return OperationResult::ok(QString());
}

QString newestBackupPath(const QString& directoryPath)
{
    QDir directory(directoryPath);
    QFileInfoList backupFiles = directory.entryInfoList(
        QStringList{QStringLiteral("songbird_*.json")},
        QDir::Files | QDir::NoDotAndDotDot);
    if (backupFiles.isEmpty()) {
        return {};
    }
    std::sort(backupFiles.begin(), backupFiles.end(), [](const QFileInfo& left, const QFileInfo& right) {
        if (left.lastModified() == right.lastModified()) {
            return left.fileName() > right.fileName();
        }
        return left.lastModified() > right.lastModified();
    });
    return backupFiles.first().absoluteFilePath();
}

bool sameJsonDocument(const QString& leftPath, const QString& rightPath)
{
    const auto readObject = [](const QString& path, QJsonObject* object) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject()) {
            return false;
        }
        *object = document.object();
        return true;
    };
    QJsonObject left;
    QJsonObject right;
    return readObject(leftPath, &left) && readObject(rightPath, &right) && left == right;
}

} // namespace

ConfigBackupService::ConfigBackupService(QString configPath, QString runtimeStateDirectory)
    : configPath_(std::move(configPath))
    , runtimeStateDirectory_(std::move(runtimeStateDirectory))
{
}

QString ConfigBackupService::configPath() const
{
    return configPath_;
}

QString ConfigBackupService::backupDirectoryPath() const
{
    return backupDirectoryPathFor(configPath_);
}

QString ConfigBackupService::backupDirectoryPathFor(const QString& configPath)
{
    if (configPath.trimmed().isEmpty()) {
        return {};
    }

    return QFileInfo(configPath).dir().filePath(QStringLiteral("backups"));
}

OperationResult ConfigBackupService::backupCurrentConfig(const Config& fallbackConfig) const
{
    const QString directoryPath = backupDirectoryPath();
    if (directoryPath.trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Backup directory is unavailable."));
    }

    const QString previousNewest = newestBackupPath(directoryPath);
    const QString targetPath = QDir(directoryPath).filePath(buildBackupFileName());
    OperationResult result = backupToPath(targetPath, fallbackConfig);
    if (!result.success) {
        return result;
    }

    // Identical content must not consume a rotation slot: otherwise
    // launching repeatedly with a broken config fills all ten slots with
    // copies of the broken state and prunes the last good backup.
    if (!previousNewest.isEmpty() && previousNewest != targetPath
        && sameJsonDocument(previousNewest, targetPath)) {
        QFile::remove(targetPath);
        // A lowered keep-count still takes effect on this backup attempt,
        // even though no new file was written.
        const OperationResult pruneResult = pruneBackupDirectory(
            directoryPath, clampedAutoBackupCount(fallbackConfig.ui().autoBackupCount));
        if (!pruneResult.success) {
            return pruneResult;
        }
        return OperationResult::ok(QCoreApplication::translate(
            "ConfigBackupService", "Configuration unchanged since the last backup; no new backup written."));
    }

    const OperationResult pruneResult = pruneBackupDirectory(
        directoryPath, clampedAutoBackupCount(fallbackConfig.ui().autoBackupCount));
    if (!pruneResult.success) {
        return pruneResult;
    }

    return result;
}

QDateTime ConfigBackupService::latestBackupModified() const
{
    const QString newest = newestBackupPath(backupDirectoryPath());
    return newest.isEmpty() ? QDateTime() : QFileInfo(newest).lastModified();
}

OperationResult ConfigBackupService::restoreFromPath(const QString& backupPath) const
{
    if (configPath_.trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Configuration path is unavailable."));
    }

    const QString sourcePath = QFileInfo(backupPath).absoluteFilePath();
    QFile sourceFile(sourcePath);
    if (!sourceFile.exists()) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Backup file does not exist."));
    }
    if (!sourceFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to open the selected backup file."));
    }

    const QJsonDocument document = QJsonDocument::fromJson(sourceFile.readAll());
    if (!document.isObject()) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to parse the selected backup file."));
    }

    QJsonObject primaryRoot = document.object();
    // An empty or content-free file parses fine but restoring it would
    // silently wipe every server and subscription. Refuse it here, at
    // the service gate every restore path goes through.
    if (primaryRoot.value(QStringLiteral("servers")).toArray().isEmpty()
        && primaryRoot.value(QStringLiteral("subscriptions")).toArray().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate(
            "ConfigBackupService",
            "The selected backup contains no servers or subscriptions and was not restored."));
    }
    QJsonObject stateRoot = ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);
    const bool backupCarriesState = !stateRoot.isEmpty();
    if (backupCarriesState) {
        // The backup carries no snapshot or session state, and the restore
        // save below replaces the state files wholesale: keep this
        // machine's current values so the restore does not destroy the
        // captured proxy settings or end the live session's resume state.
        // A backup carrying no state at all takes the carry-over path
        // below instead, which preserves the whole current state.
        ConfigBackupStateDocument::preserveMachineLocalState(
            stateRoot,
            ConfigBackupStateDocument::mergedStateDocumentFor(
                configPath_, runtimeStateDirectory_));
    }

    const QFileInfo targetFileInfo(configPath_);
    if (!targetFileInfo.dir().exists() && !QDir().mkpath(targetFileInfo.dir().absolutePath())) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to create the configuration directory."));
    }

    // Restore through JsonConfigRepository, not whole-file overwrite:
    // its save takes the config file lock, so a background subscription
    // save cannot interleave with the restore write. The backup's
    // merged state document is staged beside the staging config in the
    // legacy whole-document form, which load() still reads, so it
    // reconstructs the full Config (state fields included); the staging
    // repository's runtime directory is the config directory, so the load
    // cannot pick up the real runtime state. The restoring repository
    // never loaded, so its save is authoritative rather than a three-way
    // merge against the pre-restore config, and it re-splits the state
    // into the beside-config user state file and the runtime state file.
    // The staging name is unique to this restore. It used to be one fixed
    // path, which made residue dangerous in both directions: a crash
    // mid-restore left staging files that the next restore silently
    // loaded as its own (a backup carrying no state inherited the dead
    // restore's favorites and snapshots, because the staging state file
    // was only written when the backup had state), and two restores
    // running at once staged over each other. A unique name isolates
    // this restore from both, and the fixed-name residue older builds
    // may have left is removed up front so it cannot accumulate or be
    // mistaken for a config. Residue from a crashed restore of this
    // build is inert by the same token: nothing ever reads a staging
    // name it did not just mint.
    const QString legacyStagingPath = targetFileInfo.dir().filePath(
        QStringLiteral(".songbird-restore-staging.json"));
    QFile::remove(legacyStagingPath);
    QFile::remove(ConfigBackupStateDocument::stateConfigPathFor(
        legacyStagingPath, AppPaths::localDataDirectory()));
    QFile::remove(ConfigBackupStateDocument::stateConfigPathFor(
        legacyStagingPath, targetFileInfo.dir().absolutePath()));
    QFile::remove(ConfigBackupStateDocument::runtimeStateConfigPathFor(
        legacyStagingPath, targetFileInfo.dir().absolutePath()));
    const QString stagingPath = targetFileInfo.dir().filePath(
        QStringLiteral(".songbird-restore-staging-%1.json")
            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    const QString stagingStatePath = ConfigBackupStateDocument::stateConfigPathFor(
        stagingPath, targetFileInfo.dir().absolutePath());
    const QString stagingRuntimeStatePath = ConfigBackupStateDocument::runtimeStateConfigPathFor(
        stagingPath, targetFileInfo.dir().absolutePath());
    const auto cleanupStaging = [&]() {
        QFile::remove(stagingPath);
        QFile::remove(stagingStatePath);
        QFile::remove(stagingRuntimeStatePath);
    };
    cleanupStaging();
    OperationResult staged = ConfigBackupStateDocument::writeJsonObject(stagingPath, primaryRoot);
    if (staged.success && !stateRoot.isEmpty()) {
        staged = ConfigBackupStateDocument::writeJsonObject(stagingStatePath, stateRoot);
    }
    if (!staged.success) {
        cleanupStaging();
        return OperationResult::fail(QStringLiteral("%1 %2").arg(
            QCoreApplication::translate("ConfigBackupService", "Failed to stage the restored configuration file."),
            staged.message));
    }

    JsonConfigRepository stagingRepository(stagingPath, targetFileInfo.dir().absolutePath());
    Config restoredConfig = stagingRepository.load();
    const QString loadError = stagingRepository.lastLoadError().trimmed();
    cleanupStaging();
    if (!loadError.isEmpty()) {
        return OperationResult::fail(loadError);
    }
    if (restoredConfig.collection().servers.isEmpty()
        && restoredConfig.collection().subscriptions.isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate(
            "ConfigBackupService",
            "The selected backup contains no servers or subscriptions and was not restored."));
    }

    if (!backupCarriesState) {
        // A backup with no state at all (written by a build that did not
        // embed it, or trimmed by hand) says nothing about favorites,
        // interface state or proxy snapshots -- it must not be read as
        // "clear them all". The save below is authoritative, so without
        // this carry-over restoring such a backup deleted the current
        // user and runtime state files. Carry the current state over
        // instead: per-server fields land only on servers the backup
        // also has (matched by indexId in the state reader), while the
        // interface state and snapshots carry whole. A current config
        // that fails to load carries nothing: its state may still be
        // readable, but guessing at a half-loaded config is how the
        // state got deleted in the first place.
        JsonConfigRepository currentRepository(configPath_, runtimeStateDirectory_);
        const Config currentConfig = currentRepository.load();
        if (currentRepository.lastLoadError().trimmed().isEmpty()) {
            QJsonObject currentStateRoot;
            JsonConfigStateSerialization::write(currentStateRoot, currentConfig);
            JsonConfigStateSerialization::read(currentStateRoot, restoredConfig);
        }
    }

    JsonConfigRepository repository(configPath_, runtimeStateDirectory_);
    if (!repository.save(restoredConfig)) {
        const QString saveError = repository.lastSaveError().trimmed();
        return OperationResult::fail(saveError.isEmpty()
            ? QCoreApplication::translate("ConfigBackupService", "Failed to commit the restored configuration file.")
            : saveError);
    }

    return OperationResult::ok(QCoreApplication::translate("ConfigBackupService", "Configuration restored from %1.").arg(QDir::toNativeSeparators(sourcePath)));
}

OperationResult ConfigBackupService::backupToPath(const QString& targetPath, const Config& fallbackConfig) const
{
    if (targetPath.trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Backup target path is empty."));
    }

    const QFileInfo targetFileInfo(targetPath);
    if (!targetFileInfo.dir().exists() && !QDir().mkpath(targetFileInfo.dir().absolutePath())) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to create the backup directory."));
    }

    const QString sourcePath = QFileInfo(configPath_).absoluteFilePath();
    QFile sourceFile(sourcePath);
    if (sourceFile.exists()) {
        if (!sourceFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to open the configuration file for backup."));
        }

        const QJsonDocument document = QJsonDocument::fromJson(sourceFile.readAll());
        if (!document.isObject()) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to parse the configuration file for backup."));
        }

        QJsonObject backupRoot = document.object();
        ConfigBackupStateDocument::mergeStateIntoPrimary(
            backupRoot,
            ConfigBackupStateDocument::mergedStateDocumentFor(
                configPath_, runtimeStateDirectory_));
        const OperationResult backupWritten = ConfigBackupStateDocument::writeJsonObject(targetPath, backupRoot);
        if (!backupWritten.success) {
            return OperationResult::fail(
                QStringLiteral("%1 %2")
                    .arg(QCoreApplication::translate("ConfigBackupService", "Failed to write the backup file."),
                         backupWritten.message));
        }
    } else {
        // The temporary repository writes its runtime state beside the
        // temporary backup, not into the real runtime directory keyed by
        // a backup path nothing will ever load again.
        const QString targetDirectory = targetFileInfo.dir().absolutePath();
        const QStringList temporaryStatePaths{
            ConfigBackupStateDocument::stateConfigPathFor(targetPath, targetDirectory),
            ConfigBackupStateDocument::runtimeStateConfigPathFor(targetPath, targetDirectory)};
        const auto cleanupTemporaryState = [&temporaryStatePaths]() {
            bool removed = true;
            for (const QString& temporaryStatePath : temporaryStatePaths) {
                if (QFileInfo::exists(temporaryStatePath)
                    && !QFile::remove(temporaryStatePath)) {
                    removed = false;
                }
            }
            return removed;
        };
        // Residue from an earlier interrupted backup to this same target
        // name must not be merged into this backup as if it were the
        // fallback config's state, and the temporary state files match
        // the backup rotation pattern (songbird_*.json), so leaving one
        // behind would also let it be pruned or restored as a backup.
        // Clear them before and on every exit path below.
        cleanupTemporaryState();
        JsonConfigRepository backupRepository(targetPath, targetDirectory);
        if (!backupRepository.save(fallbackConfig)) {
            cleanupTemporaryState();
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to write the initial backup file."));
        }

        QJsonObject backupRoot = ConfigBackupStateDocument::readJsonObject(targetPath);
        ConfigBackupStateDocument::mergeStateIntoPrimary(
            backupRoot,
            ConfigBackupStateDocument::mergedStateDocumentFor(
                targetPath, targetDirectory, targetDirectory));
        const OperationResult finalized = ConfigBackupStateDocument::writeJsonObject(targetPath, backupRoot);
        if (!finalized.success) {
            cleanupTemporaryState();
            return OperationResult::fail(
                QStringLiteral("%1 %2")
                    .arg(QCoreApplication::translate("ConfigBackupService", "Failed to finalize the backup file."),
                         finalized.message));
        }
        if (!cleanupTemporaryState()) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to remove the temporary backup state file."));
        }
    }

    return OperationResult::ok(QCoreApplication::translate("ConfigBackupService", "Configuration backed up to %1.").arg(QDir::toNativeSeparators(targetPath)));
}

QString ConfigBackupService::buildBackupFileName()
{
    return QStringLiteral("songbird_%1.json")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy_MM_dd_HH_mm_ss_zzz")));
}

