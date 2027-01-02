#include "app/CoreUpdateCoordinator.h"
#include "app/UiThreadInvocation.h"
#include "common/BackgroundThreadLaunch.h"

#include <utility>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QSemaphore>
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

// How long the worker waits for the running core to stop once the install is
// ready. TUN cleanup alone can take ~32 s, so this is a backstop against a
// stop that never reports back (its cleanup failed, or the core exited
// between the decision and the stop request and no signal is coming), not a
// budget a healthy stop should approach.
constexpr int kStopWaitTimeoutMs = 120'000;
constexpr int kStopWaitPollMs = 50;

} // namespace

struct CoreUpdateCoordinator::InstallGate {
    enum class Decision {
        Undecided,
        // No running core uses the files being installed; install at once.
        ProceedWithoutStop,
        // The running core was asked to stop; the gate opens when the
        // session reports it stopped (continuePendingCoreUpdate()).
        WaitingForStop,
        // The update was cancelled, superseded or is shutting down; the
        // worker must not install and nothing was stopped for it.
        Aborted,
    };

    QSemaphore semaphore{0};
    std::atomic<Decision> decision{Decision::Undecided};
    // True only while WaitingForStop has not been released yet. The exchange
    // in continuePendingCoreUpdate() is what makes a late or duplicate
    // "core stopped" signal harmless: it can release the gate at most once,
    // and only a gate that is actually waiting.
    std::atomic_bool waiting{false};
    // Set when this run stopped a running core for the install, so finalize
    // knows the core has to come back whatever the install outcome was.
    std::atomic_bool stoppedForInstall{false};
};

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

    // The worker starts at once and the running core keeps serving through
    // the version check and the download. Whether it has to stop at all is
    // decided later, at install time (see the beforeInstall gate in
    // runCoreUpdateTask): an already-up-to-date answer, a failed download
    // or a checksum mismatch then never interrupts the proxy, and a core
    // the user stopped or switched away from during the download is not
    // stopped (or restarted) by us either.
    startCoreUpdateWorker(
        token,
        coreType,
        workerConfig,
        installDirectory,
        title,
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
    // The session reports the core stopped. Release the worker waiting in
    // beforeInstall, if one is: a signal with no waiter (the wait already
    // timed out or was cancelled, or no update is installing) is a no-op
    // and leaves no semaphore credit behind for a later run.
    if (activeInstallGate_ != nullptr && activeInstallGate_->waiting.exchange(false)) {
        activeInstallGate_->semaphore.release();
    }
}

bool CoreUpdateCoordinator::hasPendingCoreUpdate() const
{
    return activeInstallGate_ != nullptr && activeInstallGate_->waiting.load();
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
    std::shared_ptr<InstallGate> installGate,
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
    // The download is verified and the package is ready to install: only now
    // is the running core in the way. The decision is re-made on the UI
    // thread against the state at this moment -- the user may have stopped
    // the core, or switched to a node on another core (whose files do not
    // conflict), while the download ran -- and this worker blocks until the
    // core has actually stopped.
    updateOptions.beforeInstall = [this,
                                   coreType,
                                   progressContextGuard,
                                   cancelFlag,
                                   installGate,
                                   token,
                                   lifetimeGuard]() -> OperationResult {
        const auto cancelledResult = [coreType]() {
            return OperationResult::cancel(
                QCoreApplication::translate("AppBootstrap", "%1 update was canceled.")
                    .arg(coreTypeDisplayName(coreType)));
        };
        const auto cancelRequested = [this, cancelFlag]() {
            if (cancelFlag != nullptr && cancelFlag->load()) {
                return true;
            }
            QThread* currentThread = QThread::currentThread();
            return isShuttingDown()
                || (currentThread != nullptr && currentThread->isInterruptionRequested());
        };

        if (cancelRequested()) {
            return cancelledResult();
        }

        QObject* uiTarget = progressContextGuard.isNull() ? fallbackUiContext() : progressContextGuard.data();
        if (uiTarget == nullptr) {
            return cancelledResult();
        }
        const bool onUiThread = QThread::currentThread() == uiTarget->thread();

        invokeOnUiThread(uiTarget, [this, coreType, cancelFlag, installGate, token, lifetimeGuard]() {
            const bool aborted = lifetimeGuard.expired() || !isCurrent(token)
                || (cancelFlag != nullptr && cancelFlag->load()) || isShuttingDown();
            if (aborted) {
                installGate->decision.store(InstallGate::Decision::Aborted);
                installGate->semaphore.release();
                return;
            }

            const bool shouldStop = deps_.shouldStopRunningCoreForUpdate
                && deps_.shouldStopRunningCoreForUpdate(coreType);
            if (!shouldStop) {
                installGate->decision.store(InstallGate::Decision::ProceedWithoutStop);
                installGate->semaphore.release();
                return;
            }

            // waiting is set before the stop is requested: the session may
            // report the core stopped synchronously from inside
            // stopForCoreUpdate(), and that release must find the gate
            // waiting rather than be dropped as a signal with no waiter.
            installGate->stoppedForInstall.store(true);
            installGate->decision.store(InstallGate::Decision::WaitingForStop);
            installGate->waiting.store(true);
            appendLog(
                deps_.appendLog,
                QCoreApplication::translate(
                    "AppBootstrap",
                    "Stopping the running core before installing the update."));
            if (deps_.stopForCoreUpdate) {
                deps_.stopForCoreUpdate();
            }
        });

        QElapsedTimer waitTimer;
        waitTimer.start();
        while (!installGate->semaphore.tryAcquire(1, kStopWaitPollMs)) {
            if (cancelRequested()) {
                // If the core was already stopped for this install,
                // finalize restarts it; the stop-completed signal that may
                // still arrive afterwards finds no waiter and is dropped.
                installGate->waiting.store(false);
                return cancelledResult();
            }
            if (waitTimer.elapsed() >= kStopWaitTimeoutMs) {
                installGate->waiting.store(false);
                return OperationResult::fail(QCoreApplication::translate(
                    "AppBootstrap",
                    "Timed out waiting for the running core to stop before installing the update."));
            }
            if (onUiThread) {
                // A synchronous runner (tests) runs beforeInstall on the UI
                // thread itself; without pumping events the queued
                // stop-completed signal could never be delivered and the
                // wait would deadlock until the timeout. The worker thread
                // never does this.
                QCoreApplication::processEvents(QEventLoop::AllEvents, kStopWaitPollMs);
            }
        }

        if (installGate->decision.load() == InstallGate::Decision::Aborted) {
            return cancelledResult();
        }
        // A cancel that landed while the core was stopping still wins over
        // installing: nothing has been overwritten yet, and finalize
        // restarts the stopped core.
        if (cancelRequested()) {
            return cancelledResult();
        }
        return OperationResult::ok();
    };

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
    const std::shared_ptr<InstallGate>& installGate,
    bool startAfterSuccess,
    QPointer<QWidget> dialogParentGuard,
    const std::function<void(const OperationResult&)>& completionObserver)
{
    if (!isCurrent(token)) {
        return;
    }

    deps_.backgroundTasks->finish(token);
    if (activeInstallGate_ == installGate) {
        activeInstallGate_.reset();
    }
    if (isShuttingDown()) {
        return;
    }

    const bool stoppedForInstall = installGate != nullptr && installGate->stoppedForInstall.load();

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
        // not running), and honouring it here turned a successful update
        // into a silent stop plus a saved system-proxy mode of Off.
        // Success and failure therefore both restart what was running.
        // requiresRestart only picks the log sentence.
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

    // A new gate per run, created here on the UI thread: the worker blocks on
    // it in beforeInstall, continuePendingCoreUpdate() releases it, and
    // finalize reads whether this run stopped a core. A stale gate from a
    // finished run is never reused, so its semaphore cannot carry credit
    // into this run.
    const auto installGate = std::make_shared<InstallGate>();
    activeInstallGate_ = installGate;

    auto task = [this,
                 coreType,
                 workerConfig,
                 installDirectory = std::move(installDirectory),
                 title = std::move(title),
                 startAfterSuccess,
                 skipLocalVersionCheck,
                 progressContextGuard,
                 dialogParentGuard,
                 progressObserver = std::move(progressObserver),
                 downloadProgressObserver = std::move(downloadProgressObserver),
                 completionObserver = std::move(completionObserver),
                 cancelFlag,
                 installGate,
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
            installGate,
            [this, title, installGate, startAfterSuccess, dialogParentGuard, completionObserver, token, lifetimeGuard](const OperationResult& result) {
                if (lifetimeGuard.expired() || !isCurrent(token)) {
                    return;
                }
                finalizeCoreUpdate(
                    token,
                    title,
                    result,
                    installGate,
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
