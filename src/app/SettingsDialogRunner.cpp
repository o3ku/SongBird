#include "app/SettingsDialogRunner.h"

#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <QVector>

#include "common/BackgroundThreadLaunch.h"
#include "runtime/ProtocolCoreCompat.h"
#include "ui/dialogs/SettingsDialog.h"

SettingsDialogRunner::SettingsDialogRunner(
    QWidget* parent,
    TrackThreadFn trackThread,
    DetectCoreVersionFn detectCoreVersion,
    HandleCoreDownloadFn handleCoreDownload,
    CancelCoreDownloadFn cancelCoreDownload,
    BackupNowFn backupNow,
    BackupInfoFn backupInfo)
    : parent_(parent)
    , trackThread_(std::move(trackThread))
    , detectCoreVersion_(std::move(detectCoreVersion))
    , handleCoreDownload_(std::move(handleCoreDownload))
    , cancelCoreDownload_(std::move(cancelCoreDownload))
    , backupNow_(std::move(backupNow))
    , backupInfo_(std::move(backupInfo))
{
}

SettingsDialogRunner::Result SettingsDialogRunner::exec(
    const Config& config,
    int initialTab,
    const QList<CoreType>& existingCoreTypes,
    const std::weak_ptr<char>& lifetimeGuard) const
{
    // Version probes are not joined when the dialog closes: a stuck probe
    // froze the GUI in the join loop. The lifetime/dialog guards make a
    // late result a no-op, and the tracker owns the threads.
    Result result;

    SettingsDialog dialog(parent_);
    QPointer<SettingsDialog> dialogGuard(&dialog);
    dialog.selectTab(initialTab);
    dialog.setConfig(config);
    if (backupInfo_) {
        const QPair<QString, QDateTime> info = backupInfo_();
        dialog.setBackupInfo(info.first, info.second);
    }
    QObject::connect(&dialog, &SettingsDialog::backupNowRequested, &dialog, [this, dialogGuard]() {
        if (dialogGuard.isNull() || !backupNow_) {
            return;
        }
        const OperationResult result = backupNow_();
        dialogGuard->showBackupResult(result.message);
        if (backupInfo_) {
            const QPair<QString, QDateTime> info = backupInfo_();
            dialogGuard->setBackupInfo(info.first, info.second);
        }
    });
    dialog.setExistingCoreTypes(existingCoreTypes);

    for (const CoreType coreType : availableCoreTypes()) {
        QThread* thread = launchBackgroundThread(
            [coreType, dialogGuard, lifetimeGuard, detectCoreVersion = detectCoreVersion_]() {
                if (lifetimeGuard.expired()) {
                    return;
                }

                const QString version = detectCoreVersion(coreType);
                if (!dialogGuard.isNull()) {
                    QMetaObject::invokeMethod(dialogGuard.data(), [dialogGuard, coreType, version]() {
                        if (!dialogGuard.isNull()) {
                            dialogGuard->setCoreVersion(coreType, version);
                        }
                    }, Qt::QueuedConnection);
                }
            },
            [this](QThread* worker) { trackThread_(worker); });
        thread->start();
    }

    QObject::connect(&dialog, &SettingsDialog::coreDownloadRequested, &dialog, [this, dialogGuard](int coreTypeValue) {
        if (dialogGuard.isNull()) {
            return;
        }
        handleCoreDownload_(static_cast<CoreType>(coreTypeValue), dialogGuard);
    });

    QObject::connect(&dialog, &SettingsDialog::coreUpdateCancelRequested, &dialog, [this, dialogGuard](int coreTypeValue) {
        if (dialogGuard.isNull()) {
            return;
        }

        // Grey the button out immediately: the worker only notices the flag at its next
        // cancellation point, and a second press before that would be a no-op.
        dialogGuard->markCoreUpdateCancelRequested(static_cast<CoreType>(coreTypeValue));
        if (cancelCoreDownload_) {
            cancelCoreDownload_();
        }
    });

    if (dialog.exec() != QDialog::Accepted) {
        return result;
    }

    if (dialog.wasRestoreBackupRequested()) {
        result.outcome = Outcome::RestoreBackup;
        return result;
    }

    if (dialog.wasUpdateSubRequested()) {
        result.outcome = Outcome::UpdateSubscriptions;
        result.config = dialog.config();
        result.selectedSubscriptionIds = dialog.selectedSubIds();
        return result;
    }

    result.outcome = Outcome::Save;
    result.config = dialog.config();
    return result;
}
