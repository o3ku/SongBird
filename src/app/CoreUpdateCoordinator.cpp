#include "app/CoreUpdateCoordinator.h"
#include "app/UiThreadInvocation.h"
#include "common/BackgroundThreadLaunch.h"

#include <utility>

#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <QWidget>

namespace {

void appendResult(
    const std::function<void(const OperationResult&)>& appendResult,
    const OperationResult& result)
{
    if (appendResult) {
        appendResult(result);
    }
}

void appendLog(const std::function<void(const QString&)>& appendLog, const QString& message)
{
    if (appendLog) {
        appendLog(message);
    }
}

} // namespace

CoreUpdateCoordinator::CoreUpdateCoordinator(Dependencies dependencies, QObject* parent)
    : QObject(parent)
    , deps_(std::move(dependencies))
{
    if (!deps_.resolveRuntimeCoreType) {
        deps_.resolveRuntimeCoreType = [](CoreType coreType) {
            return ::resolveRuntimeCoreType(coreType);
        };
    }
    if (!deps_.updateRunner) {
        deps_.updateRunner = [](
                                 CoreType coreType,
                                 const CoreUpdateConfig& config,
                                 const QString& installDirectory,
                                 const CoreUpdateService::UpdateOptions& options) {
            CoreUpdateService coreUpdateService;
            return coreUpdateService.update(coreType, config, installDirectory, options);
        };
    }
}

void CoreUpdateCoordinator::updateCore(const Request& request)
{
    if (deps_.backgroundTasks == nullptr || fallbackUiContext() == nullptr) {
        return;
    }

    const auto notifyCompletion = [&request](const OperationResult& result) {
        if (request.completionObserver) {
            request.completionObserver(result);
        }
    };

    const BackgroundTaskCoordinator::Token token =
        deps_.backgroundTasks->tryBeginUserTask(BackgroundTaskCoordinator::Kind::CoreUpdate);
    if (!token.isValid()) {
        return;
    }

    const CoreType coreType = deps_.resolveRuntimeCoreType(static_cast<CoreType>(request.coreTypeValue));
    const QString title = QCoreApplication::translate("AppBootstrap", "Install / Update %1 Core")
                              .arg(coreTypeDisplayName(coreType));
    const QString installDirectory =
        deps_.resolveCoreInstallDirectory ? deps_.resolveCoreInstallDirectory(coreType) : QString();
    const CoreUpdateConfig workerConfig =
        deps_.makeWorkerConfig ? deps_.makeWorkerConfig() : CoreUpdateConfig{};
    const bool shouldRestartRunningCore =
        deps_.shouldStopRunningCoreForUpdate && deps_.shouldStopRunningCoreForUpdate(coreType);
    QPointer<QObject> progressContextGuard(request.progressContext != nullptr
            ? request.progressContext
            : fallbackUiContext());
    QPointer<QWidget> dialogParentGuard(request.dialogParent != nullptr
            ? request.dialogParent
            : fallbackDialogParent());

    QWidget* messageParent = dialogParentGuard.isNull() ? fallbackDialogParent() : dialogParentGuard.data();
    const QString prompt = QCoreApplication::translate(
                               "CoreUpdateService",
                               "Install / Update %1?\nThe running core will be stopped before installation if needed.")
                               .arg(coreTypeDisplayName(coreType));
    const bool confirmed = request.skipConfirmation
        || (deps_.confirmUpdate && deps_.confirmUpdate(messageParent, title, prompt));
    if (!confirmed) {
        if (deps_.backgroundTasks->isCurrent(token)) {
            deps_.backgroundTasks->finish(token);
        }
        const OperationResult result = OperationResult::ok(
            QCoreApplication::translate("AppBootstrap", "%1 update was canceled.")
                .arg(coreTypeDisplayName(coreType)));
        appendResult(deps_.appendResult, result);
        notifyCompletion(result);
        return;
    }

    if (shouldRestartRunningCore) {
        const QString message = QCoreApplication::translate(
            "AppBootstrap",
            "Stopping the running core before installing the update.");
        appendResult(deps_.appendResult, OperationResult::ok(message));
        pendingCoreUpdate_.store(
            coreType,
            request.startAfterSuccess,
            request.skipLocalVersionCheck,
            progressContextGuard,
            dialogParentGuard,
            request.progressObserver,
            request.downloadProgressObserver,
            request.completionObserver,
            token);
        if (deps_.stopForCoreUpdate) {
            deps_.stopForCoreUpdate();
        }
        return;
    }

    startCoreUpdateWorker(
        token,
        coreType,
        workerConfig,
        installDirectory,
        title,
        false,
        request.startAfterSuccess,
        request.skipLocalVersionCheck,
        progressContextGuard,
        dialogParentGuard,
        request.progressObserver,
        request.downloadProgressObserver,
        request.completionObserver);
}

void CoreUpdateCoordinator::continuePendingCoreUpdate()
{
    if (fallbackUiContext() == nullptr || !pendingCoreUpdate_.isValid()) {
        return;
    }

    CoreUpdatePendingState::Snapshot pending = pendingCoreUpdate_.take();

    if (!isCurrent(pending.taskToken)) {
        return;
    }

    const QString title = QCoreApplication::translate("AppBootstrap", "Install / Update %1 Core")
                              .arg(coreTypeDisplayName(pending.coreType));
    const QString installDirectory =
        deps_.resolveCoreInstallDirectory ? deps_.resolveCoreInstallDirectory(pending.coreType) : QString();
    const CoreUpdateConfig workerConfig =
        deps_.makeWorkerConfig ? deps_.makeWorkerConfig() : CoreUpdateConfig{};

    startCoreUpdateWorker(
        pending.taskToken,
        pending.coreType,
        workerConfig,
        installDirectory,
        title,
        true,
        pending.startAfterSuccess,
        pending.skipLocalVersionCheck,
        pending.progressContext,
        pending.dialogParent,
        std::move(pending.progressObserver),
        std::move(pending.downloadProgressObserver),
        std::move(pending.completionObserver));
}

bool CoreUpdateCoordinator::hasPendingCoreUpdate() const
{
    return pendingCoreUpdate_.isValid();
}

void CoreUpdateCoordinator::requestCancel()
{
    if (cancelRequested_ != nullptr) {
        cancelRequested_->store(true);
    }
}

void CoreUpdateCoordinator::runCoreUpdateTask(
    BackgroundTaskCoordinator::Token token,
    CoreType coreType,
    CoreUpdateConfig workerConfig,
    QString installDirectory,
    QPointer<QObject> progressContextGuard,
    bool skipLocalVersionCheck,
    std::function<void(const QString&)> progressObserver,
    CoreUpdateService::DownloadProgressHandler downloadProgressObserver,
    std::shared_ptr<std::atomic_bool> cancelFlag,
    std::function<void(const OperationResult&)> completionObserver)
{
    const std::weak_ptr<char> lifetimeGuard = weakLifetimeGuard();

    const auto reportProgress = [this, progressContextGuard, progressObserver, token, lifetimeGuard](const QString& message) {
        if (message.trimmed().isEmpty()) {
            return;
        }

        QObject* uiTarget = progressContextGuard.isNull() ? fallbackUiContext() : progressContextGuard.data();
        invokeOnUiThread(uiTarget, [this, message, progressObserver, token, lifetimeGuard]() {
            if (lifetimeGuard.expired() || !isCurrent(token) || fallbackUiContext() == nullptr) {
                return;
            }

            appendLog(deps_.appendLog, message);
            if (progressObserver) {
                progressObserver(message);
            }
        });
    };

    CoreUpdateService::UpdateOptions updateOptions;
    updateOptions.progressHandler = reportProgress;
    // Byte-level progress drives an inline progress bar. It shares the reportProgress marshalling
    // rules (UI thread, live token, live lifetime guard) but is deliberately not appended to the
    // log: one line per network event would drown the real milestones.
    updateOptions.downloadProgress =
        [this, progressContextGuard, downloadProgressObserver, token, lifetimeGuard](
            qint64 bytesReceived, qint64 bytesTotal) {
            if (!downloadProgressObserver || bytesReceived < 0) {
                return;
            }

            QObject* uiTarget = progressContextGuard.isNull() ? fallbackUiContext() : progressContextGuard.data();
            invokeOnUiThread(uiTarget, [this, downloadProgressObserver, bytesReceived, bytesTotal, token, lifetimeGuard]() {
                if (lifetimeGuard.expired() || !isCurrent(token) || fallbackUiContext() == nullptr) {
                    return;
                }
                downloadProgressObserver(bytesReceived, bytesTotal);
            });
        };
    updateOptions.cancelCheck = [this, cancelFlag]() {
        // A user cancel is checked first: it is the one signal the coordinator owns
        // directly, and it must be honoured even if the thread was never asked to
        // interrupt (which is the normal case for a button press).
        if (cancelFlag != nullptr && cancelFlag->load()) {
            return true;
        }

        QThread* currentThread = QThread::currentThread();
        return isShuttingDown()
            || (currentThread != nullptr && currentThread->isInterruptionRequested());
    };
    updateOptions.skipLocalVersionCheck = skipLocalVersionCheck;

    const OperationResult result = deps_.updateRunner(
        coreType,
        workerConfig,
        installDirectory,
        updateOptions);

    QObject* uiTarget = progressContextGuard.isNull() ? fallbackUiContext() : progressContextGuard.data();
    invokeOnUiThread(uiTarget, [this, completionObserver, result, token, lifetimeGuard]() {
        if (lifetimeGuard.expired() || !isCurrent(token)) {
            return;
        }
        if (completionObserver) {
            completionObserver(result);
        }
    });
}

void CoreUpdateCoordinator::finalizeCoreUpdate(
    BackgroundTaskCoordinator::Token token,
    const QString& title,
    const OperationResult& result,
    bool stoppedForInstall,
    bool startAfterSuccess,
    QPointer<QWidget> dialogParentGuard,
    const std::function<void(const OperationResult&)>& completionObserver)
{
    if (!isCurrent(token)) {
        return;
    }

    deps_.backgroundTasks->finish(token);
    pendingCoreUpdate_.clearIfGeneration(token.generation);
    if (isShuttingDown()) {
        return;
    }

    if (result.success && deps_.refreshExistingCoreTypes) {
        deps_.refreshExistingCoreTypes();
    }
    if (completionObserver) {
        completionObserver(result);
    }

    if (stoppedForInstall) {
        // We stopped a core that was running, so putting it back is not the
        // caller's choice to make: every production caller passes
        // startAfterSuccess=false (it only governs starting a core that was
        // not running), and honouring it here turned a successful update --
        // and an "already up to date" answer, which also arrives after the
        // stop -- into a silent stop plus a saved system-proxy mode of Off.
        // Success and failure therefore both restart what was running,
        // exactly as the failure path always did. requiresRestart only
        // picks the log sentence: an up-to-date core was not updated, but
        // it was still stopped by us and still has to come back.
        if (result.success) {
            const QString message = result.requiresRestart
                ? QCoreApplication::translate(
                      "AppBootstrap",
                      "Restarting the updated core...")
                : QCoreApplication::translate(
                      "AppBootstrap",
                      "Restarting the core...");
            if (fallbackUiContext() != nullptr) {
                appendLog(deps_.appendLog, message);
            }
            if (deps_.enableSystemProxy) {
                deps_.enableSystemProxy(true);
            }
        } else {
            const QString message = QCoreApplication::translate(
                "AppBootstrap",
                "Update failed. Restoring the previous running core...");
            if (fallbackUiContext() != nullptr) {
                appendLog(deps_.appendLog, message);
            }
            if (deps_.enableSystemProxy) {
                deps_.enableSystemProxy(false);
            }
        }
    }

    if (!stoppedForInstall && startAfterSuccess && result.success) {
        const QString message = QCoreApplication::translate(
            "AppBootstrap",
            "Starting the downloaded core...");
        if (fallbackUiContext() != nullptr) {
            appendLog(deps_.appendLog, message);
        }
        if (deps_.enableSystemProxy) {
            deps_.enableSystemProxy(true);
        }
    }

    if (fallbackUiContext() == nullptr || result.message.trimmed().isEmpty()) {
        return;
    }

    QWidget* messageParent = dialogParentGuard.isNull() ? fallbackDialogParent() : dialogParentGuard.data();
    if (deps_.showOperationMessage) {
        deps_.showOperationMessage(title, result, messageParent);
    }
}

void CoreUpdateCoordinator::startCoreUpdateWorker(
    BackgroundTaskCoordinator::Token token,
    CoreType coreType,
    CoreUpdateConfig workerConfig,
    QString installDirectory,
    QString title,
    bool stoppedForInstall,
    bool startAfterSuccess,
    bool skipLocalVersionCheck,
    QPointer<QObject> progressContextGuard,
    QPointer<QWidget> dialogParentGuard,
    std::function<void(const QString&)> progressObserver,
    CoreUpdateService::DownloadProgressHandler downloadProgressObserver,
    std::function<void(const OperationResult&)> completionObserver)
{
    const QString startupMessage = QCoreApplication::translate("AppBootstrap", "Starting %1 update...")
                                       .arg(coreTypeDisplayName(coreType));
    appendLog(deps_.appendLog, startupMessage);

    const std::weak_ptr<char> lifetimeGuard = weakLifetimeGuard();

    // A new flag per run: a cancel that arrived for a previous attempt must not
    // abort this one, and the worker outlives the coordinator's member reset.
    const auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    cancelRequested_ = cancelFlag;

    auto task = [this,
                 coreType,
                 workerConfig,
                 installDirectory = std::move(installDirectory),
                 title = std::move(title),
                 stoppedForInstall,
                 startAfterSuccess,
                 skipLocalVersionCheck,
                 progressContextGuard,
                 dialogParentGuard,
                 progressObserver = std::move(progressObserver),
                 downloadProgressObserver = std::move(downloadProgressObserver),
                 completionObserver = std::move(completionObserver),
                 cancelFlag,
                 token,
                 lifetimeGuard]() {
        if (lifetimeGuard.expired()) {
            return;
        }
        runCoreUpdateTask(
            token,
            coreType,
            workerConfig,
            installDirectory,
            progressContextGuard,
            skipLocalVersionCheck,
            progressObserver,
            downloadProgressObserver,
            cancelFlag,
            [this, title, stoppedForInstall, startAfterSuccess, dialogParentGuard, completionObserver, token, lifetimeGuard](const OperationResult& result) {
                if (lifetimeGuard.expired() || !isCurrent(token)) {
                    return;
                }
                finalizeCoreUpdate(
                    token,
                    title,
                    result,
                    stoppedForInstall,
                    startAfterSuccess,
                    dialogParentGuard,
                    completionObserver);
            });
    };

    if (deps_.startBackgroundTask) {
        deps_.startBackgroundTask(std::move(task));
        return;
    }

    QThread* thread = launchBackgroundThread(std::move(task), deps_.trackBackgroundThread);
    thread->start();
}

QObject* CoreUpdateCoordinator::fallbackUiContext() const
{
    if (deps_.uiContext) {
        return deps_.uiContext();
    }
    if (deps_.defaultProgressContext) {
        return deps_.defaultProgressContext();
    }
    return nullptr;
}

QWidget* CoreUpdateCoordinator::fallbackDialogParent() const
{
    return deps_.defaultDialogParent ? deps_.defaultDialogParent() : nullptr;
}

bool CoreUpdateCoordinator::isCurrent(const BackgroundTaskCoordinator::Token& token) const
{
    return deps_.backgroundTasks != nullptr && deps_.backgroundTasks->isCurrent(token);
}

bool CoreUpdateCoordinator::isShuttingDown() const
{
    return deps_.isShuttingDown && deps_.isShuttingDown();
}

std::weak_ptr<char> CoreUpdateCoordinator::weakLifetimeGuard() const
{
    return deps_.lifetimeGuard;
}
