#pragma once

#include <QDateTime>
#include <QString>

#include "common/OperationResult.h"
#include "domain/models/Config.h"

class ConfigBackupService {
public:
    // `runtimeStateDirectory` matches JsonConfigRepository's second argument: where the
    // runtime state file (proxy snapshots, testResult) lives, empty resolving to
    // AppPaths::runtimeDirectory() under the local data directory. The user state file
    // always sits beside the primary config, and the backups beside it too; only the
    // runtime state is machine-local. Tests and the repository's corrupt-primary
    // restore pass their runtime directory so a restore re-splits state into the same
    // runtime file the load reads back.
    explicit ConfigBackupService(QString configPath, QString runtimeStateDirectory = QString());

    QString configPath() const;
    QString backupDirectoryPath() const;
    // The one true spelling of "where do backups live", shared with callers that
    // only need the directory (subscription raw backups) and have no service instance.
    static QString backupDirectoryPathFor(const QString& configPath);
    OperationResult backupCurrentConfig(const Config& fallbackConfig) const;
    // Modification time of the newest backup, invalid when none exists yet.
    QDateTime latestBackupModified() const;
    OperationResult restoreFromPath(const QString& backupPath) const;

private:
    OperationResult backupToPath(const QString& targetPath, const Config& fallbackConfig) const;
    static QString buildBackupFileName();

    QString configPath_;
    QString runtimeStateDirectory_;
};
