#include "services/ConfigBackupService.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <utility>

#include "common/AppPaths.h"
#include "common/JsonFile.h"
#include "persistence/JsonConfigRepository.h"
#include "services/ConfigBackupStateDocument.h"

namespace {

constexpr int kMaxBackupFileCount = 10;

OperationResult pruneBackupDirectory(const QString& directoryPath)
{
    QDir directory(directoryPath);
    QFileInfoList backupFiles = directory.entryInfoList(
        QStringList{QStringLiteral("songbird_*.json")},
        QDir::Files | QDir::NoDotAndDotDot);
    if (backupFiles.size() <= kMaxBackupFileCount) {
        return OperationResult::ok(QString());
    }

    std::sort(backupFiles.begin(), backupFiles.end(), [](const QFileInfo& left, const QFileInfo& right) {
        if (left.lastModified() == right.lastModified()) {
            return left.fileName() > right.fileName();
        }
        return left.lastModified() > right.lastModified();
    });

    for (int i = kMaxBackupFileCount; i < backupFiles.size(); ++i) {
        if (!QFile::remove(backupFiles.at(i).absoluteFilePath())) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to remove an old backup file."));
        }
    }

    return OperationResult::ok(QString());
}

} // namespace

ConfigBackupService::ConfigBackupService(QString configPath, QString stateDirectory)
    : configPath_(std::move(configPath))
    , stateDirectory_(stateDirectory.isEmpty() ? AppPaths::localDataDirectory()
                                               : std::move(stateDirectory))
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

    OperationResult result = backupToPath(QDir(directoryPath).filePath(buildBackupFileName()), fallbackConfig);
    if (!result.success) {
        return result;
    }

    const OperationResult pruneResult = pruneBackupDirectory(directoryPath);
    if (!pruneResult.success) {
        return pruneResult;
    }

    return result;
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
    QJsonObject stateRoot = ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);
    // The backup carries no snapshot or session state, and the state file is replaced
    // wholesale below: keep this machine's current values so the restore does not destroy
    // the captured system proxy settings or end the live session's resume state.
    ConfigBackupStateDocument::preserveMachineLocalState(
        stateRoot,
        ConfigBackupStateDocument::readJsonObject(
            ConfigBackupStateDocument::stateConfigPathFor(configPath_, stateDirectory_)));

    const QFileInfo targetFileInfo(configPath_);
    if (!targetFileInfo.dir().exists() && !QDir().mkpath(targetFileInfo.dir().absolutePath())) {
        return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to create the configuration directory."));
    }

    const JsonFile::WriteResult written = JsonFile::writeFileAtomically(
        configPath_,
        QJsonDocument(primaryRoot).toJson(QJsonDocument::Compact));
    if (!written.ok) {
        return OperationResult::fail(
            written.stage == JsonFile::WriteFailureStage::Open
                ? QCoreApplication::translate("ConfigBackupService", "Failed to open the configuration file for restore.")
                : QCoreApplication::translate("ConfigBackupService", "Failed to commit the restored configuration file."));
    }

    const QString statePath = ConfigBackupStateDocument::stateConfigPathFor(configPath_, stateDirectory_);
    if (stateRoot.isEmpty()) {
        if (QFileInfo::exists(statePath) && !QFile::remove(statePath)) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to remove the restored UI/runtime state file."));
        }
    } else {
        const OperationResult stateWritten = ConfigBackupStateDocument::writeJsonObject(statePath, stateRoot);
        if (!stateWritten.success) {
            return OperationResult::fail(
                QStringLiteral("%1 %2")
                    .arg(QCoreApplication::translate("ConfigBackupService", "Failed to restore the UI/runtime state file."),
                         stateWritten.message));
        }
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
            ConfigBackupStateDocument::readJsonObject(ConfigBackupStateDocument::stateConfigPathFor(configPath_, stateDirectory_)));
        const OperationResult backupWritten = ConfigBackupStateDocument::writeJsonObject(targetPath, backupRoot);
        if (!backupWritten.success) {
            return OperationResult::fail(
                QStringLiteral("%1 %2")
                    .arg(QCoreApplication::translate("ConfigBackupService", "Failed to write the backup file."),
                         backupWritten.message));
        }
    } else {
        JsonConfigRepository backupRepository(targetPath);
        if (!backupRepository.save(fallbackConfig)) {
            return OperationResult::fail(QCoreApplication::translate("ConfigBackupService", "Failed to write the initial backup file."));
        }

        QJsonObject backupRoot = ConfigBackupStateDocument::readJsonObject(targetPath);
        ConfigBackupStateDocument::mergeStateIntoPrimary(
            backupRoot,
            ConfigBackupStateDocument::readJsonObject(ConfigBackupStateDocument::stateConfigPathFor(targetPath, stateDirectory_)));
        const OperationResult finalized = ConfigBackupStateDocument::writeJsonObject(targetPath, backupRoot);
        if (!finalized.success) {
            return OperationResult::fail(
                QStringLiteral("%1 %2")
                    .arg(QCoreApplication::translate("ConfigBackupService", "Failed to finalize the backup file."),
                         finalized.message));
        }
        const QString targetStatePath = ConfigBackupStateDocument::stateConfigPathFor(targetPath, stateDirectory_);
        if (QFileInfo::exists(targetStatePath) && !QFile::remove(targetStatePath)) {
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

