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
// stop that never reports back (the core exited between the decision and
// the stop request and no signal is coming), not a budget a healthy stop
// should approach. Giving up the wait does not give up the restart: it is
// queued behind the stop-completed signal, whenever that arrives.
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
        // The update was cancelled or is shutting down before anything was
        // stopped; the worker must not install.
        Aborted,
        // The user took the session back (manual stop, node switch, their
        // own restart) while the core was stopping for the install. The
        // worker must not install and finalize must not restart the core:
        // both would override what the user just asked for.
        Superseded,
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
    // The session reported the stop completed. Recorded even when the
    // worker already gave up waiting (cancelled, or the wait timed out), so
    // finalize can tell "restart now" from "queue the restart behind the
    // stop" -- restarting into a session that is still stopping is refused
    // as an overlapping start and the core stays down.
    std::atomic_bool stopCompleted{false};
    // The user superseded this run after it stopped the core: no install,
    // no restart, and a restart already queued behind the stop is dropped.
    std::atomic_bool superseded{false};
    // The restart finalize queued behind a stop that had not completed
    // yet: the log sentence and the overlay choice, recorded then so the
    // restart performed when the stop reports back is the one finalize
    // decided on. UI thread only (finalize writes, continue reads).
    QString queuedRestartLogMessage;
    bool queuedRestartShowOverlay = false;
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
    // A restart queued behind this stop is owed first: it belongs to the
    // stop that just completed, while a gate installed by a newer update
    // is still downloading (or waiting on a stop of its own, whose signal
    // is still to come).
    if (queuedRestartGate_ != nullptr) {
        const std::shared_ptr<InstallGate> installGate = queuedRestartGate_;
        queuedRestartGate_.reset();
        if (activeInstallGate_ == installGate) {
            activeInstallGate_.reset();
        }
        installGate->stopCompleted.store(true);
        if (!installGate->superseded.load() && !isShuttingDown()) {
            restartStoppedCore(installGate);
        }
        return;
    }

    // The session reports the core stopped. Release the worker waiting in
    // beforeInstall, if one is. A signal with no waiter is not dropped
    // entirely, though: when the worker already gave up waiting (cancelled,
    // or the wait timed out) the completion is recorded on the gate so
    // finalize restarts at once instead of queueing behind a stop that has
    // in fact finished. Only a gate that stopped a core records it -- a
    // stale signal during a later run's download must not mark that run's
    // stop completed before it was even requested -- and no semaphore
    // credit is left behind for a later run either way.
    if (activeInstallGate_ != nullptr && activeInstallGate_->stoppedForInstall.load()) {
        activeInstallGate_->stopCompleted.store(true);
        if (activeInstallGate_->waiting.exchange(false)) {
            activeInstallGate_->semaphore.release();
        }
    }
}

void CoreUpdateCoordinator::supersedePendingCoreUpdate()
{
    // A restart queued behind the stop is dropped outright: performing it
    // when the stop completes would restart the core the user just stopped
    // (or undo the switch they just made).
    if (queuedRestartGate_ != nullptr) {
        queuedRestartGate_->superseded.store(true);
        if (activeInstallGate_ == queuedRestartGate_) {
            activeInstallGate_.reset();
        }
        queuedRestartGate_.reset();
    }

    // A run that has not stopped anything yet needs no invalidation: the
    // install-time decision re-reads the session state, so a core the user
    // stopped during the download is simply not stopped (or restarted) by
    // the update. A run that did stop the core is invalidated whether the
    // worker is still waiting for the stop, has given up waiting, or is
    // already installing -- finalize reads the flag and does not restart.
    if (activeInstallGate_ == nullptr || !activeInstallGate_->stoppedForInstall.load()) {
        return;
    }
    activeInstallGate_->superseded.store(true);
    if (activeInstallGate_->waiting.exchange(false)) {
        // Wake the worker now instead of leaving it to the stop wait's
        // timeout: the resume signal it was waiting for is never coming,
        // because the user's stop/switch replaced the post-stop action
        // that would have sent it.
        activeInstallGate_->decision.store(InstallGate::Decision::Superseded);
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

        const int stopWaitTimeoutMs = deps_.stopWaitTimeoutMs > 0
            ? deps_.stopWaitTimeoutMs
            : kStopWaitTimeoutMs;
        QElapsedTimer waitTimer;
        waitTimer.start();
        while (!installGate->semaphore.tryAcquire(1, kStopWaitPollMs)) {
            if (cancelRequested()) {
                // The core was stopped for this install and the stop may
                // still be in flight. Finalize queues the restart behind
                // the stop-completed signal instead of restarting into a
                // session that is still stopping, where the start would be
                // refused as overlapping and the core would stay down.
                installGate->waiting.store(false);
                return cancelledResult();
            }
            if (waitTimer.elapsed() >= stopWaitTimeoutMs) {
                // Same queueing as the cancel above: the install is given
                // up, but the core this run stopped still comes back once
                // the stop reports back, however late that is.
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

        if (installGate->decision.load() == InstallGate::Decision::Aborted
            || installGate->decision.load() == InstallGate::Decision::Superseded) {
            // Superseded reports as cancelled: the user took the session
            // back, so the update did not install and will not restart
            // anything. Nothing has been overwritten yet.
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
    if (isShuttingDown()) {
        if (activeInstallGate_ == installGate) {
            activeInstallGate_.reset();
        }
        if (queuedRestartGate_ == installGate) {
            queuedRestartGate_.reset();
        }
        return;
    }

    const bool stoppedForInstall = installGate != nullptr && installGate->stoppedForInstall.load();
    const bool superseded = installGate != nullptr && installGate->superseded.load();

    if (result.success && deps_.refreshExistingCoreTypes) {
        deps_.refreshExistingCoreTypes();
    }
    if (completionObserver) {
        completionObserver(result);
    }

    if (stoppedForInstall && !superseded) {
        // We stopped a core that was running, so putting it back is not the
        // caller's choice to make: every production caller passes
        // startAfterSuccess=false (it only governs starting a core that was
        // not running), and honouring it here turned a successful update
        // into a silent stop plus a saved system-proxy mode of Off.
        // Success and failure therefore both restart what was running.
        // requiresRestart only picks the log sentence. The one exception is
        // a superseded run, handled by the condition above: the user
        // stopped or switched the core themselves, and restarting it would
        // override that.
        installGate->queuedRestartLogMessage = result.success
            ? (result.requiresRestart
                   ? QCoreApplication::translate(
                         "AppBootstrap",
                         "Restarting the updated core...")
                   : QCoreApplication::translate(
                         "AppBootstrap",
                         "Restarting the core..."))
            : QCoreApplication::translate(
                  "AppBootstrap",
                  "Update failed. Restoring the previous running core...");
        installGate->queuedRestartShowOverlay = result.success;
        if (installGate->stopCompleted.load()) {
            if (activeInstallGate_ == installGate) {
                activeInstallGate_.reset();
            }
            restartStoppedCore(installGate);
        } else {
            // The worker gave up waiting for the stop (cancelled, or the
            // wait timed out) and the stop is still in flight. Restarting
            // now would be refused as an overlapping start while the
            // session is stopping, and nothing would retry it -- the core
            // would stay down. Queue the restart behind the
            // stop-completed signal instead; continuePendingCoreUpdate()
            // performs it, and a manual stop/switch in the meantime drops
            // it through supersedePendingCoreUpdate(). The gate stays
            // reachable as both the active and the queued gate until then,
            // so either signal finds it.
            queuedRestartGate_ = installGate;
        }
    } else if (activeInstallGate_ == installGate) {
        activeInstallGate_.reset();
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

void CoreUpdateCoordinator::restartStoppedCore(
    const std::shared_ptr<InstallGate>& installGate)
{
    if (fallbackUiContext() != nullptr) {
        appendLog(deps_.appendLog, installGate->queuedRestartLogMessage);
    }
    if (deps_.enableSystemProxy) {
        deps_.enableSystemProxy(installGate->queuedRestartShowOverlay);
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
