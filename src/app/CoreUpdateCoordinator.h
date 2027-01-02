#pragma once

#include <atomic>
#include <functional>
#include <memory>

#include <QObject>
#include <QPointer>
#include <QString>

#include "appcore/BackgroundTaskCoordinator.h"
#include "common/OperationResult.h"
#include "domain/models/VmessItem.h"
#include "services/CoreUpdateService.h"

class QThread;
class QWidget;

class CoreUpdateCoordinator : public QObject {
    Q_OBJECT

public:
    struct Request {
        int coreTypeValue = static_cast<int>(CoreType::Unknown);
        bool startAfterSuccess = false;
        QObject* progressContext = nullptr;
        QWidget* dialogParent = nullptr;
        bool skipConfirmation = false;
        bool skipLocalVersionCheck = false;
        std::function<void(const QString&)> progressObserver;
        // Raw byte-level download progress for an inline progress bar. Marshalled to the UI thread
        // exactly like progressObserver before it is invoked.
        CoreUpdateService::DownloadProgressHandler downloadProgressObserver;
        std::function<void(const OperationResult&)> completionObserver;
    };

    struct Dependencies {
        BackgroundTaskCoordinator* backgroundTasks = nullptr;
        std::weak_ptr<char> lifetimeGuard;

        std::function<bool()> isShuttingDown;
        std::function<QObject*()> defaultProgressContext;
        std::function<QWidget*()> defaultDialogParent;
        std::function<QObject*()> uiContext;

        std::function<CoreType(CoreType)> resolveRuntimeCoreType;
        std::function<QString(CoreType)> resolveCoreInstallDirectory;
        std::function<CoreUpdateConfig()> makeWorkerConfig;
        std::function<bool(CoreType)> shouldStopRunningCoreForUpdate;

        std::function<bool(QWidget*, const QString&, const QString&)> confirmUpdate;
        std::function<void(const OperationResult&)> appendResult;
        std::function<void(const QString&)> appendLog;
        std::function<void(const QString&, const OperationResult&, QWidget*)> showOperationMessage;

        std::function<void()> stopForCoreUpdate;
        std::function<void(bool)> enableSystemProxy;
        std::function<void()> refreshExistingCoreTypes;
        std::function<void(QThread*)> trackBackgroundThread;

        std::function<OperationResult(
            CoreType,
            const CoreUpdateConfig&,
            const QString&,
            const CoreUpdateService::UpdateOptions&)>
            updateRunner;
        std::function<void(std::function<void()>)> startBackgroundTask;
        // How long the worker waits for the core it stopped for the install
        // to report stopped. Zero keeps the production backstop; tests
        // shorten it so the timeout path is reachable without waiting it
        // out. Last field on purpose: the production wiring initialises
        // this struct positionally.
        int stopWaitTimeoutMs = 0;
    };

    explicit CoreUpdateCoordinator(Dependencies dependencies, QObject* parent = nullptr);

    void updateCore(const Request& request);
    // The session reports the core stopped for the install. Releases the
    // worker waiting to install, or -- when the worker already gave up
    // waiting (cancelled, or the wait timed out) and the restart was queued
    // behind the stop -- performs that queued restart now that the stop has
    // actually completed.
    void continuePendingCoreUpdate();
    // The user took the session back while an update had stopped (or was
    // stopping) the core for its install: a manual stop, a node switch, a
    // restart of their own. The gate is invalidated -- the install does not
    // proceed and the core is not restarted by the update, because either
    // would override the stop/switch the user just asked for. Safe to call
    // when nothing is pending.
    void supersedePendingCoreUpdate();

    // Asks the in-flight update to stop. The worker polls this through
    // CoreUpdateService's cancelCheck, so the request is honoured at the next
    // cancellation point (network read, helper process, install step) rather than
    // killing the thread outright. Safe to call when nothing is running.
    void requestCancel();

    bool hasPendingCoreUpdate() const;

private:
    // Shared between the UI thread (which decides, at install time, whether the
    // running core must stop and later releases the gate when the session
    // reports it stopped) and the update worker (which blocks in
    // beforeInstall until the gate opens). Defined in the .cpp.
    struct InstallGate;

    void runCoreUpdateTask(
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
        std::function<void(const OperationResult&)> completionObserver);
    void finalizeCoreUpdate(
        BackgroundTaskCoordinator::Token token,
        const QString& title,
        const OperationResult& result,
        const std::shared_ptr<InstallGate>& installGate,
        bool startAfterSuccess,
        QPointer<QWidget> dialogParentGuard,
        const std::function<void(const OperationResult&)>& completionObserver);
    void startCoreUpdateWorker(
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
        std::function<void(const OperationResult&)> completionObserver);

    // Logs and performs the restart of a core this run stopped for the
    // install, with the overlay choice finalize recorded on the gate.
    void restartStoppedCore(const std::shared_ptr<InstallGate>& installGate);

    QObject* fallbackUiContext() const;
    QWidget* fallbackDialogParent() const;
    bool isCurrent(const BackgroundTaskCoordinator::Token& token) const;
    bool isShuttingDown() const;
    std::weak_ptr<char> weakLifetimeGuard() const;

    Dependencies deps_;
    // The in-flight run's install gate, so continuePendingCoreUpdate() (the
    // session's "core stopped" signal) can release the waiting worker and
    // hasPendingCoreUpdate() can report the wait. Cleared by finalize; the
    // worker keeps its own shared_ptr, so clearing never strands it.
    std::shared_ptr<InstallGate> activeInstallGate_;
    // A restart owed to a core that was stopped for an install whose worker
    // stopped waiting before the stop completed (cancelled, or the wait
    // timed out). Restarting at finalize time would be refused as an
    // overlapping start while the session is still stopping, and the core
    // would stay down; the restart is therefore queued here and performed
    // by continuePendingCoreUpdate() when the stop reports back. Kept apart
    // from activeInstallGate_ because the background task is already
    // finished by then, so a new update may install its own gate while this
    // restart is still owed -- the stop-completed signal belongs to the
    // queued restart first.
    std::shared_ptr<InstallGate> queuedRestartGate_;
    // Set by requestCancel() and read by the worker's cancelCheck. A shared_ptr so the
    // worker keeps it alive after the coordinator's own reset, and so a stale flag from a
    // finished run cannot cancel the next one.
    std::shared_ptr<std::atomic_bool> cancelRequested_;
};
