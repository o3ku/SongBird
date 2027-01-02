#include <QtTest/QtTest>

#include <QMetaObject>
#include <QPair>

#include "appcore/BackgroundTaskCoordinator.h"
#include "app/CoreUpdateCoordinator.h"

class CoreUpdateCoordinatorTests : public QObject {
    Q_OBJECT

private slots:
    void canceledConfirmationFinishesTokenAndNotifiesCompletion();
    void runningCoreUpdateStopsOnlyAtInstallAndRestartsAfterSuccess();
    void runningCoreUpdateRestartsAfterSuccessEvenWhenCallerDidNotAskToStart();
    void runningCoreUpdateDoesNotStopWhenAlreadyUpToDate();
    void runningCoreUpdateDoesNotStopWhenDownloadFails();
    void runningCoreUpdateRestoresAfterInstallFailure();
    void coreStoppedDuringDownloadIsNotStoppedOrRestarted();
    void cancelDuringDownloadDoesNotStopTheCore();
    void cancelBeforeInstallDoesNotStopTheCore();
    void cancelWhileWaitingForStopRestartsTheCore();
    void timeoutWhileWaitingForStopQueuesRestartBehindTheStop();
    void supersedeWhileWaitingForStopInstallsAndRestartsNothing();
    void supersedeDropsARestartQueuedBehindTheStop();
    void updateDoesNotStartACoreThatWasNotRunning();
    void expiredLifetimeGuardDropsWorkerCallbacks();
    void downloadProgressObserverReceivesBytesFromUpdateRunner();
    void runningCoreUpdateKeepsDownloadProgressObserver();
    void requestCancelIsObservedByTheRunningWorker();
    void cancelCheckStaysFalseWithoutARequest();
};

namespace {

struct Harness {
    QObject uiContext;
    BackgroundTaskCoordinator backgroundTasks;
    std::shared_ptr<char> lifetimeGuard = std::make_shared<char>();
    bool confirm = true;
    bool shouldStopRunningCore = false;
    OperationResult updateResult = OperationResult::ok(QStringLiteral("updated"), true);
    int stopCount = 0;
    int runnerCount = 0;
    int completionCount = 0;
    int refreshCount = 0;
    QList<bool> enableSystemProxyCalls;
    QStringList logs;
    QList<OperationResult> appendedResults;
    QList<OperationResult> completions;
    QString installDirectory;
    CoreType runnerCoreType = CoreType::Unknown;
    bool runnerSkipLocalVersionCheck = false;
    bool runnerCheckPreRelease = false;
    bool runnerIgnoreGeoCore = false;
    QStringList progressMessages = {QStringLiteral("download")};
    // Byte-level progress events the injected runner reported through UpdateOptions.downloadProgress.
    QList<QPair<qint64, qint64>> downloadProgressEvents;
    // Runs inside the injected runner, so a test can press Cancel while the worker is live.
    std::function<void()> duringRunner;
    // Whether the injected runner reaches the install step. The real service
    // calls options.beforeInstall only after the version check, download and
    // checksum have all passed, so the already-up-to-date and download-failure
    // cases turn this off to mirror that timing.
    bool callBeforeInstall = true;
    int beforeInstallCount = 0;
    // When set, the runner honours cancelCheck after duringRunner() the way
    // the real service does mid-download: it returns cancelled without ever
    // reaching beforeInstall.
    bool runnerHonoursCancel = false;
    // Set by the test once the coordinator exists, so the stop dependency can
    // play the session reporting the core stopped.
    CoreUpdateCoordinator* coordinator = nullptr;
    // Replaces the default "core stopped at once" report when a test needs
    // the stop to complete later (or never, to cancel during the wait).
    std::function<void()> onStopForCoreUpdate;
    bool pendingDuringStop = false;
    // Shortens the stop wait so the timeout path is reachable in a test.
    int stopWaitTimeoutMs = 0;
    // What options.cancelCheck() answered after duringRunner() ran.
    bool cancelCheckAfterRunner = false;

    CoreUpdateCoordinator::Dependencies dependencies()
    {
        CoreUpdateCoordinator::Dependencies deps;
        deps.backgroundTasks = &backgroundTasks;
        deps.lifetimeGuard = lifetimeGuard;
        deps.isShuttingDown = []() { return false; };
        deps.defaultProgressContext = [this]() -> QObject* { return &uiContext; };
        deps.defaultDialogParent = []() -> QWidget* { return nullptr; };
        deps.uiContext = [this]() -> QObject* { return &uiContext; };
        deps.resolveRuntimeCoreType = [](CoreType coreType) { return ::resolveRuntimeCoreType(coreType); };
        deps.resolveCoreInstallDirectory = [this](CoreType coreType) {
            installDirectory = QStringLiteral("install-%1").arg(coreTypeDisplayName(coreType));
            return installDirectory;
        };
        deps.makeWorkerConfig = []() {
            CoreUpdateConfig config;
            config.checkPreReleaseUpdate = true;
            config.ignoreGeoUpdateCore = true;
            return config;
        };
        deps.shouldStopRunningCoreForUpdate = [this](CoreType) { return shouldStopRunningCore; };
        deps.confirmUpdate = [this](QWidget*, const QString&, const QString&) { return confirm; };
        deps.appendResult = [this](const OperationResult& result) { appendedResults.append(result); };
        deps.appendLog = [this](const QString& message) { logs.append(message); };
        deps.showOperationMessage = [](const QString&, const OperationResult&, QWidget*) {};
        deps.stopForCoreUpdate = [this]() {
            ++stopCount;
            if (coordinator != nullptr) {
                pendingDuringStop = coordinator->hasPendingCoreUpdate();
            }
            if (onStopForCoreUpdate) {
                onStopForCoreUpdate();
            } else if (coordinator != nullptr) {
                coordinator->continuePendingCoreUpdate();
            }
        };
        deps.enableSystemProxy = [this](bool showOverlay) { enableSystemProxyCalls.append(showOverlay); };
        deps.refreshExistingCoreTypes = [this]() { ++refreshCount; };
        deps.updateRunner = [this](
                                CoreType coreType,
                                const CoreUpdateConfig& config,
                                const QString&,
                                const CoreUpdateService::UpdateOptions& options) {
            ++runnerCount;
            runnerCoreType = coreType;
            runnerSkipLocalVersionCheck = options.skipLocalVersionCheck;
            runnerCheckPreRelease = config.checkPreReleaseUpdate;
            runnerIgnoreGeoCore = config.ignoreGeoUpdateCore;
            for (const QString& message : progressMessages) {
                if (options.progressHandler) {
                    options.progressHandler(message);
                }
            }
            if (options.downloadProgress) {
                options.downloadProgress(25, 100);
                options.downloadProgress(50, 100);
            }
            if (duringRunner) {
                duringRunner();
            }
            cancelCheckAfterRunner = options.cancelCheck ? options.cancelCheck() : false;
            if (runnerHonoursCancel && cancelCheckAfterRunner) {
                return OperationResult::cancel(QStringLiteral("download canceled"));
            }
            if (callBeforeInstall && options.beforeInstall) {
                ++beforeInstallCount;
                const OperationResult prepareResult = options.beforeInstall();
                if (!prepareResult.success) {
                    return prepareResult;
                }
            }
            return updateResult;
        };
        deps.startBackgroundTask = [](std::function<void()> task) { task(); };
        deps.stopWaitTimeoutMs = stopWaitTimeoutMs;
        return deps;
    }

    CoreUpdateCoordinator::Request request()
    {
        CoreUpdateCoordinator::Request request;
        request.coreTypeValue = static_cast<int>(CoreType::Xray);
        request.completionObserver = [this](const OperationResult& result) {
            ++completionCount;
            completions.append(result);
        };
        return request;
    }
};

} // namespace

void CoreUpdateCoordinatorTests::canceledConfirmationFinishesTokenAndNotifiesCompletion()
{
    Harness harness;
    harness.confirm = false;
    CoreUpdateCoordinator coordinator(harness.dependencies());

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.backgroundTasks.isActive(), false);
    QCOMPARE(harness.runnerCount, 0);
    QCOMPARE(harness.stopCount, 0);
    QCOMPARE(harness.completionCount, 1);
    QCOMPARE(harness.appendedResults.size(), 1);
    QCOMPARE(harness.appendedResults.first().success, true);
    QVERIFY(harness.appendedResults.first().message.contains(QStringLiteral("canceled")));
    QCOMPARE(coordinator.hasPendingCoreUpdate(), false);
}

void CoreUpdateCoordinatorTests::runningCoreUpdateStopsOnlyAtInstallAndRestartsAfterSuccess()
{
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    CoreUpdateCoordinator::Request request = harness.request();
    request.startAfterSuccess = true;
    request.skipLocalVersionCheck = true;
    int stopCountDuringDownload = -1;
    harness.duringRunner = [&harness, &stopCountDuringDownload]() {
        stopCountDuringDownload = harness.stopCount;
    };

    coordinator.updateCore(request);

    // The download ran with the core still up: the stop happened inside
    // beforeInstall, after duringRunner, and the gate reported itself
    // pending while the stop was in flight.
    QCOMPARE(stopCountDuringDownload, 0);
    QCOMPARE(harness.beforeInstallCount, 1);
    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(harness.pendingDuringStop, true);
    QCOMPARE(coordinator.hasPendingCoreUpdate(), false);
    QCOMPARE(harness.backgroundTasks.isActive(), false);
    QCOMPARE(harness.runnerCount, 1);
    QCOMPARE(harness.runnerCoreType, CoreType::Xray);
    QCOMPARE(harness.runnerSkipLocalVersionCheck, true);
    QCOMPARE(harness.runnerCheckPreRelease, true);
    QCOMPARE(harness.runnerIgnoreGeoCore, true);
    QCOMPARE(harness.completionCount, 1);
    QCOMPARE(harness.refreshCount, 1);
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({true}));
    QVERIFY(harness.logs.contains(QStringLiteral("Starting Xray update...")));
    QVERIFY(harness.logs.contains(QStringLiteral("download")));
    QVERIFY(harness.logs.contains(
        QStringLiteral("Stopping the running core before installing the update.")));
    QVERIFY(harness.logs.contains(QStringLiteral("Restarting the updated core...")));
}

void CoreUpdateCoordinatorTests::runningCoreUpdateRestartsAfterSuccessEvenWhenCallerDidNotAskToStart()
{
    // Every production caller passes startAfterSuccess=false. That flag used
    // to decide this branch too, so updating a running core stopped it,
    // saved the system-proxy mode as Off and never restarted anything.
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({true}));
    QVERIFY(harness.logs.contains(QStringLiteral("Restarting the updated core...")));
}

void CoreUpdateCoordinatorTests::runningCoreUpdateDoesNotStopWhenAlreadyUpToDate()
{
    // "Already up to date" is known from the version check, before
    // beforeInstall is ever called, so the running core is not interrupted
    // and nothing is restarted or written to the system-proxy mode.
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.callBeforeInstall = false;
    harness.updateResult = OperationResult::ok(QStringLiteral("Xray is already up to date: v1."));
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 0);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completionCount, 1);
}

void CoreUpdateCoordinatorTests::runningCoreUpdateDoesNotStopWhenDownloadFails()
{
    // Same timing as already-up-to-date: a failed download or checksum
    // returns before beforeInstall, so the core keeps running untouched.
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.callBeforeInstall = false;
    harness.updateResult = OperationResult::fail(QStringLiteral("download failed"));
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 0);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completionCount, 1);
}

void CoreUpdateCoordinatorTests::runningCoreUpdateRestoresAfterInstallFailure()
{
    // The counterpart the no-stop cases must stay symmetric with: once
    // beforeInstall stopped the core, a failed install restarts the
    // previous core.
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.updateResult = OperationResult::fail(QStringLiteral("install failed"));
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({false}));
    QVERIFY(harness.logs.contains(
        QStringLiteral("Update failed. Restoring the previous running core...")));
}

void CoreUpdateCoordinatorTests::coreStoppedDuringDownloadIsNotStoppedOrRestarted()
{
    // The stop decision is re-made at install time: a core the user stopped
    // (or switched away from, onto another core) during the download is not
    // stopped again and is not brought back by the update.
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.duringRunner = [&harness]() { harness.shouldStopRunningCore = false; };

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.beforeInstallCount, 1);
    QCOMPARE(harness.stopCount, 0);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completionCount, 1);
    QCOMPARE(harness.completions.first().success, true);
}

void CoreUpdateCoordinatorTests::cancelDuringDownloadDoesNotStopTheCore()
{
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.runnerHonoursCancel = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.duringRunner = [&coordinator]() { coordinator.requestCancel(); };

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.beforeInstallCount, 0);
    QCOMPARE(harness.stopCount, 0);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completions.first().cancelled, true);
}

void CoreUpdateCoordinatorTests::cancelBeforeInstallDoesNotStopTheCore()
{
    // Even if the service reaches beforeInstall with a cancel already
    // requested, the gate refuses before stopping anything.
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.duringRunner = [&coordinator]() { coordinator.requestCancel(); };

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.beforeInstallCount, 1);
    QCOMPARE(harness.stopCount, 0);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completions.first().cancelled, true);
}

void CoreUpdateCoordinatorTests::cancelWhileWaitingForStopRestartsTheCore()
{
    // The stop was requested but has not reported back when the user
    // cancels: the install must not proceed, and the core that was stopped
    // for it comes back -- but only once the stop completes. Restarting at
    // finalize time, into a session that is still stopping, is refused as
    // an overlapping start and the core stays down, so the restart is
    // queued behind the stop-completed signal. The synchronous runner
    // waits on the UI thread, so the queued cancel is delivered by the
    // wait's event pumping -- the same path that would deliver the
    // stop-completed signal.
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.onStopForCoreUpdate = [&coordinator]() {
        QMetaObject::invokeMethod(
            &coordinator,
            [&coordinator]() { coordinator.requestCancel(); },
            Qt::QueuedConnection);
    };

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(coordinator.hasPendingCoreUpdate(), false);
    // No restart yet: the stop has not reported back.
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completions.first().cancelled, true);

    // The stop reports back and the queued restart runs, exactly once; a
    // duplicate signal afterwards restarts nothing a second time.
    coordinator.continuePendingCoreUpdate();
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({false}));
    QVERIFY(harness.logs.contains(
        QStringLiteral("Update failed. Restoring the previous running core...")));
    coordinator.continuePendingCoreUpdate();
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({false}));
}

void CoreUpdateCoordinatorTests::timeoutWhileWaitingForStopQueuesRestartBehindTheStop()
{
    // The stop never reports back within the wait: the install is given up
    // as a timeout, but the core this run stopped is still owed its
    // restart. As with a cancel, the restart queues behind the
    // stop-completed signal instead of firing into the still-stopping
    // session, where it would be refused and lost.
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.stopWaitTimeoutMs = 120;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.onStopForCoreUpdate = []() {};

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(coordinator.hasPendingCoreUpdate(), false);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
    QCOMPARE(harness.completions.first().success, false);
    QVERIFY(harness.completions.first().message.contains(QStringLiteral("Timed out")));

    coordinator.continuePendingCoreUpdate();
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({false}));
    coordinator.continuePendingCoreUpdate();
    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({false}));
}

void CoreUpdateCoordinatorTests::supersedeWhileWaitingForStopInstallsAndRestartsNothing()
{
    // The user stops the core (or switches node) while the update is
    // waiting for its stop to complete. The gate is invalidated at once --
    // the worker does not sit out the stop-wait timeout for a resume signal
    // that is never coming -- the install does not proceed, and the core is
    // not restarted over the user's stop/switch.
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.onStopForCoreUpdate = [&coordinator]() {
        QMetaObject::invokeMethod(
            &coordinator,
            [&coordinator]() { coordinator.supersedePendingCoreUpdate(); },
            Qt::QueuedConnection);
    };

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(coordinator.hasPendingCoreUpdate(), false);
    QCOMPARE(harness.completions.first().cancelled, true);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());

    // The stop completing afterwards changes nothing: no queued restart
    // was left behind for it to perform.
    coordinator.continuePendingCoreUpdate();
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
}

void CoreUpdateCoordinatorTests::supersedeDropsARestartQueuedBehindTheStop()
{
    // The cancel queued a restart behind the still-running stop; the user
    // then stops the core themselves. Their stop is the last word: the
    // queued restart is dropped, and the stop completing does not bring
    // the core back.
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    harness.onStopForCoreUpdate = [&coordinator]() {
        QMetaObject::invokeMethod(
            &coordinator,
            [&coordinator]() { coordinator.requestCancel(); },
            Qt::QueuedConnection);
    };

    coordinator.updateCore(harness.request());
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());

    coordinator.supersedePendingCoreUpdate();
    coordinator.continuePendingCoreUpdate();
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
}

void CoreUpdateCoordinatorTests::updateDoesNotStartACoreThatWasNotRunning()
{
    // The other side of the flag: with nothing running before the update
    // and no caller asking for a start, a successful update starts nothing.
    Harness harness;
    CoreUpdateCoordinator coordinator(harness.dependencies());

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.runnerCount, 1);
    QVERIFY(harness.enableSystemProxyCalls.isEmpty());
}

void CoreUpdateCoordinatorTests::expiredLifetimeGuardDropsWorkerCallbacks()
{
    Harness harness;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.lifetimeGuard.reset();

    CoreUpdateCoordinator::Request request = harness.request();
    request.skipConfirmation = true;
    coordinator.updateCore(request);

    QCOMPARE(harness.runnerCount, 0);
    QCOMPARE(harness.completionCount, 0);
    QCOMPARE(harness.backgroundTasks.isKindActive(BackgroundTaskCoordinator::Kind::CoreUpdate), true);
}

void CoreUpdateCoordinatorTests::downloadProgressObserverReceivesBytesFromUpdateRunner()
{
    Harness harness;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    CoreUpdateCoordinator::Request request = harness.request();
    request.downloadProgressObserver = [&harness](qint64 bytesReceived, qint64 bytesTotal) {
        harness.downloadProgressEvents.append({bytesReceived, bytesTotal});
    };

    coordinator.updateCore(request);

    QCOMPARE(harness.runnerCount, 1);
    QCOMPARE(harness.downloadProgressEvents.size(), 2);
    QCOMPARE(harness.downloadProgressEvents.at(0), (QPair<qint64, qint64>(25, 100)));
    QCOMPARE(harness.downloadProgressEvents.at(1), (QPair<qint64, qint64>(50, 100)));
    QCOMPARE(harness.completionCount, 1);
    QCOMPARE(harness.backgroundTasks.isActive(), false);
}

void CoreUpdateCoordinatorTests::runningCoreUpdateKeepsDownloadProgressObserver()
{
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    harness.coordinator = &coordinator;
    CoreUpdateCoordinator::Request request = harness.request();
    request.startAfterSuccess = true;
    request.downloadProgressObserver = [&harness](qint64 bytesReceived, qint64 bytesTotal) {
        harness.downloadProgressEvents.append({bytesReceived, bytesTotal});
    };

    coordinator.updateCore(request);

    // Byte progress is reported during the download, while the core is
    // still running; the stop at install time must not lose the observer.
    QCOMPARE(harness.runnerCount, 1);
    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(harness.downloadProgressEvents.size(), 2);
    QCOMPARE(harness.downloadProgressEvents.at(1), (QPair<qint64, qint64>(50, 100)));
    QCOMPARE(harness.completionCount, 1);
}

void CoreUpdateCoordinatorTests::requestCancelIsObservedByTheRunningWorker()
{
    Harness harness;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    // Cancel lands while the runner is on the stack, which is exactly when the user can press it.
    harness.duringRunner = [&coordinator]() { coordinator.requestCancel(); };

    coordinator.updateCore(harness.request());

    QCOMPARE(harness.runnerCount, 1);
    // Without this the button would grey out and the download would keep going, which is the
    // failure the flag exists to prevent.
    QCOMPARE(harness.cancelCheckAfterRunner, true);
}

void CoreUpdateCoordinatorTests::cancelCheckStaysFalseWithoutARequest()
{
    Harness harness;
    CoreUpdateCoordinator coordinator(harness.dependencies());

    coordinator.updateCore(harness.request());

    // Counterpart to the test above: it must not pass just because cancelCheck always answers true.
    QCOMPARE(harness.runnerCount, 1);
    QCOMPARE(harness.cancelCheckAfterRunner, false);
}

QTEST_MAIN(CoreUpdateCoordinatorTests)

#include "CoreUpdateCoordinatorTests.moc"
