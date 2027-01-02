#include <QtTest/QtTest>

#include <QPair>

#include "appcore/BackgroundTaskCoordinator.h"
#include "app/CoreUpdateCoordinator.h"

class CoreUpdateCoordinatorTests : public QObject {
    Q_OBJECT

private slots:
    void canceledConfirmationFinishesTokenAndNotifiesCompletion();
    void runningCoreUpdateIsStoredPendingAndContinuesAfterStop();
    void runningCoreUpdateRestartsAfterSuccessEvenWhenCallerDidNotAskToStart();
    void runningCoreUpdateRestartsWhenAlreadyUpToDate();
    void runningCoreUpdateRestoresAfterFailure();
    void updateDoesNotStartACoreThatWasNotRunning();
    void expiredLifetimeGuardDropsWorkerCallbacks();
    void downloadProgressObserverReceivesBytesFromUpdateRunner();
    void pendingCoreUpdateKeepsDownloadProgressObserver();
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
        deps.stopForCoreUpdate = [this]() { ++stopCount; };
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
            return updateResult;
        };
        deps.startBackgroundTask = [](std::function<void()> task) { task(); };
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

void CoreUpdateCoordinatorTests::runningCoreUpdateIsStoredPendingAndContinuesAfterStop()
{
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    CoreUpdateCoordinator::Request request = harness.request();
    request.startAfterSuccess = true;
    request.skipLocalVersionCheck = true;

    coordinator.updateCore(request);

    QCOMPARE(harness.backgroundTasks.isKindActive(BackgroundTaskCoordinator::Kind::CoreUpdate), true);
    QCOMPARE(coordinator.hasPendingCoreUpdate(), true);
    QCOMPARE(harness.stopCount, 1);
    QCOMPARE(harness.runnerCount, 0);

    coordinator.continuePendingCoreUpdate();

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

    coordinator.updateCore(harness.request());
    coordinator.continuePendingCoreUpdate();

    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({true}));
    QVERIFY(harness.logs.contains(QStringLiteral("Restarting the updated core...")));
}

void CoreUpdateCoordinatorTests::runningCoreUpdateRestartsWhenAlreadyUpToDate()
{
    // "Already up to date" is a success with requiresRestart=false, and it
    // is only known after the running core was stopped for the install.
    // The core still has to come back; nothing about the answer says the
    // user wanted the proxy off.
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.updateResult = OperationResult::ok(QStringLiteral("Xray is already up to date: v1."));
    CoreUpdateCoordinator coordinator(harness.dependencies());

    coordinator.updateCore(harness.request());
    coordinator.continuePendingCoreUpdate();

    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({true}));
    QVERIFY(harness.logs.contains(QStringLiteral("Restarting the core...")));
}

void CoreUpdateCoordinatorTests::runningCoreUpdateRestoresAfterFailure()
{
    // The counterpart the success cases must stay symmetric with: a failed
    // update of a running core restarts the previous core.
    Harness harness;
    harness.shouldStopRunningCore = true;
    harness.updateResult = OperationResult::fail(QStringLiteral("download failed"));
    CoreUpdateCoordinator coordinator(harness.dependencies());

    coordinator.updateCore(harness.request());
    coordinator.continuePendingCoreUpdate();

    QCOMPARE(harness.enableSystemProxyCalls, QList<bool>({false}));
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

void CoreUpdateCoordinatorTests::pendingCoreUpdateKeepsDownloadProgressObserver()
{
    Harness harness;
    harness.shouldStopRunningCore = true;
    CoreUpdateCoordinator coordinator(harness.dependencies());
    CoreUpdateCoordinator::Request request = harness.request();
    request.startAfterSuccess = true;
    request.downloadProgressObserver = [&harness](qint64 bytesReceived, qint64 bytesTotal) {
        harness.downloadProgressEvents.append({bytesReceived, bytesTotal});
    };

    coordinator.updateCore(request);

    // The runner has not started yet, so no bytes have been reported while the update is parked.
    QCOMPARE(harness.runnerCount, 0);
    QCOMPARE(harness.downloadProgressEvents.size(), 0);

    coordinator.continuePendingCoreUpdate();

    // The observer captured before the hand-off must survive the pending store, otherwise the
    // resumed download would update the log but leave the progress bar frozen.
    QCOMPARE(harness.runnerCount, 1);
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
