#pragma once

#include <functional>
#include <memory>

#include <QDateTime>
#include <QList>
#include <QPair>
#include <QPointer>
#include <QString>

#include "common/OperationResult.h"
#include "domain/models/Config.h"

class QThread;
class QWidget;
class SettingsDialog;

class SettingsDialogRunner
{
public:
    enum class Outcome {
        Cancelled,
        RestoreBackup,
        UpdateSubscriptions,
        Save
    };

    struct Result {
        Outcome outcome = Outcome::Cancelled;
        Config config;
        // Ids, not rows: "Update Selected" is a request to update the subscriptions the user was
        // looking at, and the rows that held them can be reordered before the dialog is accepted.
        QStringList selectedSubscriptionIds;
    };

    using TrackThreadFn = std::function<void(QThread*)>;
    using DetectCoreVersionFn = std::function<QString(CoreType)>;
    using HandleCoreDownloadFn = std::function<void(CoreType, QPointer<SettingsDialog>)>;
    // Asks the in-flight core update for the dialog to stop.
    using CancelCoreDownloadFn = std::function<void()>;
    // Manual config backup from the General page; backs up the last saved
    // configuration. BackupInfoFn feeds the directory/latest-time line.
    using BackupNowFn = std::function<OperationResult()>;
    using BackupInfoFn = std::function<QPair<QString, QDateTime>()>;

    SettingsDialogRunner(
        QWidget* parent,
        TrackThreadFn trackThread,
        DetectCoreVersionFn detectCoreVersion,
        HandleCoreDownloadFn handleCoreDownload,
        CancelCoreDownloadFn cancelCoreDownload = {},
        BackupNowFn backupNow = {},
        BackupInfoFn backupInfo = {});

    Result exec(
        const Config& config,
        int initialTab,
        const QList<CoreType>& existingCoreTypes,
        const std::weak_ptr<char>& lifetimeGuard) const;

private:
    QWidget* parent_ = nullptr;
    TrackThreadFn trackThread_;
    DetectCoreVersionFn detectCoreVersion_;
    HandleCoreDownloadFn handleCoreDownload_;
    CancelCoreDownloadFn cancelCoreDownload_;
    BackupNowFn backupNow_;
    BackupInfoFn backupInfo_;
};
