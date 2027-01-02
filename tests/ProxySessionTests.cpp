#include <QtTest>

#include <QEvent>
#include <QFile>
#include <QHash>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "app/DefaultServerSwitchCoordinator.h"
#include "app/SessionFailureFallbackCoordinator.h"
#include "appcore/BackgroundTaskCoordinator.h"
#include "appcore/CoreStartupChecklist.h"
#include "appcore/OutboundLivenessProbeService.h"
#include "appcore/OutboundLocationProbeService.h"
#include "appcore/ProxySession.h"
#include "common/LocalPortConflictCheck.h"
#include "runtime/ClientConfigWriter.h"
#include "runtime/CoreInfo.h"
#include "runtime/ICoreProcessHost.h"

class ProxySessionTests : public QObject
{
    Q_OBJECT

private slots:
    void startFailsWhenNoActiveServer();
    void startFailsWhenLocalPortIsOccupied();
    void startFailsWhenHttpInboundPortIsOccupied();
    void startFailsWhenLocationProbePortIsOccupied();
    void groupStartWritesAutoSelectConfigAndReachesProxying();
    void groupStartFailsWhenTheGroupHasNoEmbeddableMember();
    void groupStartEmitsTargetUnavailableWhenTheCoreCannotBuildTheGroup();
    void groupStartCapsTheAutoSelectGroupAndLogsTheTruncation();
    void groupStartReachesProxyingWhenTheCurrentNodeIsOutsideTheGroup();
    void groupStartLaunchesTheCoreOfTheReAnchoredMember();
    void groupStartFiltersForeignMembersBeforeTheCap();
    void aSpentGroupTargetTravelsInItsOneFailedEvent();
    void groupStartOnALegacyOtherTargetActivatesTheCurrentNode();
    void hostSpentTargetOnADirectStartOffersOnlyLeavingGroupMode();
    void hostQueuedGroupSwitchFailingSynchronouslyHasOneFallback();
    void hostQueuedNodeSwitchFailingSynchronouslyHasOneFallback();
    void hostAsyncGroupFailureAutoSwitchesOnly();
    void hostRestartIntoASpentTargetOffersOnlyLeavingGroupMode();
    void startReachesProxyingWhenCoreListensAndLocationResolves();
    void startFailsWhenTheOutboundNeverAnswers();
    void skipOutboundCheckAppliesTheProxyWithoutProbing();
    void gateFailureWithNoLocalConnectivityAppliesTheProxyAnyway();
    void waivedWarningRetractionClearsExitUnverified();
    // ...and the retraction clears only the waived sentence. A node warning that replaced it
    // on the status bar is still true and must survive the retraction.
    void waivedWarningRetractionLeavesANodeWarningThatReplacedIt();
    void theGateResultAndTheActivationIdReachTheLog();
    void anUnresolvableLocationDoesNotFailTheStartup();
    void stopDuringHeldOutboundCheckIgnoresLateResult();
    void stopDuringHeldLocationProbeIgnoresLateLocation();
    void failedLocationProbeDoesNotOverwriteHealthWarning();
    void startCancelsBackgroundTasksOnce();
    void tunCleanupResumeDoesNotCancelBackgroundTasksAgain();
    void checklistOverlayCanBeRequestedDuringActivation();
    void serverWarningIsOwnedBySession();
    void startFailureCanRequestManualVerificationWarning();
    void stopForwardsToCoreHosts();
    void coreRunningReflectsProcessStateBeforeActive();
    void restartDoesNothingWhenCoreStopped();
    void switchServerEmitsResumeOnceAfterStopped();
    void switchServerDoesNothingWhenCoreStopped();
    void stopForCoreUpdateEmitsResumeOnceAfterStopped();
    void stopForCoreUpdateDoesNothingWhenCoreStopped();
    void stopCancelsPendingServerSwitchResume();
    void stopCancelsPendingCoreUpdateResume();
    void switchSupersedesPendingCoreUpdateStop();
    void coreUpdateResumeIsSentWhenTunCleanupFails();
    void stopCancelsPendingRestartResume();
    void stopCancelsARestartScheduledAfterTheCoreExited();
    void stopDuringTunCleanupCancelsStartupResume();
    void startDuringTunCleanupRecoversInsteadOfSticking();
    void stopClearsAdoptedManagedSystemProxy();
    void stopForCoreUpdateKeepsManagedProxyFlagWhenTheClearFails();
    void stopRestoresThroughTheCapturedSnapshotWhenWired();
    void stopOnAnIdleSessionLeavesAnUnownedProxyAlone();
    void plainStopForgetsOwnershipEvenWhenTheUndoWriteFails();
    void plainStopClearsAVisibleChecklistOverlay();
    void immediateStopStaysSingleLayeredWhenTheRestoreFails();
    void stopEmitsUndoFailedAndDoesNotRetryTheRegistryWrite();
    void stopEmitsUndoFailedWhenTheClearBranchFails();
    void failedStartupForgetsOwnershipEvenWhenTheClearFails();
    void aDeadCoreForgetsOwnershipWithoutClearingTheSnapshot();
    void aDeadCoreForgetsOwnershipEvenWhenTheUndoWriteFails();
    void aSpentRestartBudgetOnTheMainCoreAnnouncesOneEvent();
    void aSpentRestartBudgetOnTheAuxiliaryCoreAnnouncesOneEvent();
    void aSpentRestartBudgetOnTheAuxiliaryCoreForgetsOwnershipOnce();
    void aSpentMainCoreRestartBudgetStopsTheTunSidecar();
    void auxiliaryCrashWarnsThatTunTrafficIsDown();
    void auxiliaryDeathRestartsOnlyTheSidecarAndClearsWarning();
    void aFailedStartTearsDownBeforeTheHostReplaysSoTheNewSidecarSurvives();
    void auxiliaryRecoveryBudgetExhaustionEscalates();
    void stopDuringAuxiliaryRecoveryCancelsRestart();
    void theDeadCoreForgetNeverWritesToADestroyedSession();
    void aManualStartAfterASpentBudgetEarnsTheBudgetBack();
    void theRestartTimersContinuationKeepsTheBudgetItIsSpending();

    void healthWatchWarnsAfterTwoConsecutiveFailedProbes();
    void healthWatchToleratesASingleFailedProbe();
    void healthWatchClearsTheWarningWhenTheNodeAnswersAgain();
    void healthWatchDoesNotRunWithoutAnInjectedCheck();
    void healthWatchStopsWhenTheSessionStops();

    void aNormalStartDoesNotRunTheCoreConfigCheck();
    void aCoreThatExitsBeforeReadyWithARejectedConfigFailsTheStartup();
    void aCoreThatExitsBeforeReadyWithAValidConfigIsRestartedAsBefore();
    void anExitAfterTheSessionIsUpDoesNotRunTheConfigCheck();
    void theActivationTimingLineReachesTheLog();
    void checklistClearGiveUpsReachTheLogOnce();
};

namespace {

class FakeCoreProcessHost final : public MainCoreHostBase
{
public:
    // The defaults come from MainCoreHostBase, not from this override: a start the session issues
    // with only the callbacks has to land here, and a copy of the defaults on this signature would
    // bind at whatever static type the call site happens to see.
    OperationResult start(
        const CoreInfo& coreInfo,
        const QString& configFilePath,
        std::function<void(const QString&)> outputReceived,
        StartedCallback started,
        StartFailedCallback startFailed,
        ExitedCallback exited) override
    {
        Q_UNUSED(configFilePath)
        lastCoreInfo = coreInfo;
        outputReceived_ = std::move(outputReceived);
        startedCallback_ = std::move(started);
        startFailedCallback_ = std::move(startFailed);
        exitedCallback_ = std::move(exited);
        ++startCount;
        running = true;
        return OperationResult::ok(QStringLiteral("started"));
    }

    OperationResult stop(bool immediate = false) override
    {
        ++stopCount;
        lastImmediate = immediate;
        running = false;
        if (emitExitOnStop && exitedCallback_) {
            exitedCallback_(0, QProcess::NormalExit, true);
        }
        return OperationResult::ok(QStringLiteral("stopped"));
    }

    OperationResult reload() override
    {
        ++reloadCount;
        return OperationResult::ok(QStringLiteral("reloaded"));
    }

    bool isRunning() const override
    {
        return running;
    }

    bool running = false;
    CoreInfo lastCoreInfo;
    int startCount = 0;
    int stopCount = 0;
    int reloadCount = 0;
    bool lastImmediate = false;
    bool emitExitOnStop = false;

    // The real host reports readiness from its own thread; the fake only records the
    // callback so a test can decide when the core "comes up".
    void triggerStarted(const QString& message = QStringLiteral("started"))
    {
        if (startedCallback_) {
            startedCallback_(message);
        }
    }

    void triggerExited(bool stopRequested = true, QProcess::ExitStatus status = QProcess::NormalExit)
    {
        if (exitedCallback_) {
            exitedCallback_(0, status, stopRequested);
        }
    }

    void setExitedCallback(ExitedCallback exited)
    {
        exitedCallback_ = std::move(exited);
    }

    // A launched process that reports it never came up (the real host's errorOccurred before
    // started): the asynchronous failure of an activation that was already in flight.
    void triggerStartFailed(const QString& message = QStringLiteral("core failed to start"))
    {
        running = false;
        if (startFailedCallback_) {
            startFailedCallback_(message);
        }
    }

private:
    std::function<void(const QString&)> outputReceived_;
    StartedCallback startedCallback_;
    StartFailedCallback startFailedCallback_;
    ExitedCallback exitedCallback_;
};

// What the fake proxy does with a request it has fully received. The default answers it, which is
// what the startup path needs: the probes hardcode QNetworkProxy::HttpProxy, so plain http://
// requests reach the proxy in absolute form and get a status line back. Dropping the connection
// instead produces an EOF with no status line -- how a middlebox that resets plain HTTP behaves --
// which is how the gate's failing branch is reached without waiting out a probe timeout.
enum class FakeProxyAnswer {
    Payload,
    DropConnection
};

// Stands in for the core's local http inbound. It follows the same layout rules as the fake in
// OutboundLocationProbeServiceTests: the server is declared last and torn down in the destructor
// body, so a socket deleted by ~QTcpServer still finds a live hash when its disconnected handler
// runs. The https:// hosts only need to be refused quickly so they do not hold a probe open.
class FakeHttpProxyServer
{
public:
    explicit FakeHttpProxyServer(
        QByteArray payload,
        FakeProxyAnswer answer = FakeProxyAnswer::Payload)
        : payload_(std::move(payload))
        , answer_(answer)
    {
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this]() {
            while (QTcpSocket* socket = server_.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() {
                    respond(socket);
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket, [this, socket]() {
                    requests_.remove(socket);
                    answered_.remove(socket);
                    heldPlainReplies_.remove(socket);
                    socket->deleteLater();
                });
            }
        });
    }

    ~FakeHttpProxyServer()
    {
        // Tear the sockets down here rather than letting ~QTcpServer do it after this destructor
        // body has run: deleting them now happens while the hash and set above are still alive, and
        // unhooking their signals first means none of the handlers above can run at all.
        server_.close();
        const QList<QTcpSocket*> sockets = server_.findChildren<QTcpSocket*>();
        for (QTcpSocket* socket : sockets) {
            socket->disconnect();
            delete socket;
        }
    }

    FakeHttpProxyServer(const FakeHttpProxyServer&) = delete;
    FakeHttpProxyServer& operator=(const FakeHttpProxyServer&) = delete;

    bool listen()
    {
        return server_.listen(QHostAddress::LocalHost, 0);
    }

    int port() const
    {
        return server_.serverPort();
    }

    bool holdPlainReplies = false;

    int heldPlainReplyCount() const
    {
        return heldPlainReplies_.size();
    }

    int heldGeoReplyCount() const
    {
        int count = 0;
        for (QTcpSocket* socket : heldPlainReplies_) {
            const QByteArray request = requests_.value(socket);
            if (request.startsWith("GET http://ip-api.com/")
                || request.startsWith("GET http://ipwho.is/")) {
                ++count;
            }
        }
        return count;
    }

    void releasePlainReplies()
    {
        holdPlainReplies = false;
        QList<QPointer<QTcpSocket>> sockets;
        for (QTcpSocket* socket : heldPlainReplies_) {
            sockets.append(QPointer<QTcpSocket>(socket));
        }
        heldPlainReplies_.clear();
        for (const QPointer<QTcpSocket>& socket : sockets) {
            if (socket && socket->state() == QAbstractSocket::ConnectedState) {
                replyToPlainRequest(socket.data());
            }
        }
    }

private:
    void respond(QTcpSocket* socket)
    {
        if (answered_.contains(socket)) {
            return;
        }

        requests_[socket].append(socket->readAll());
        const QByteArray& request = requests_[socket];
        if (!request.contains("\r\n\r\n")) {
            return; // header not complete yet
        }
        answered_.insert(socket);

        if (request.startsWith("CONNECT ")) {
            // CONNECT 永不 hold，TLS 请求仍快速失败，避免把探测拖到 deadline。
            if (answer_ == FakeProxyAnswer::Payload) {
                socket->write("HTTP/1.1 200 Connection Established\r\n\r\n");
                socket->flush();
            }
            socket->disconnectFromHost();
            return;
        }

        if (holdPlainReplies) {
            heldPlainReplies_.insert(socket);
            return;
        }
        replyToPlainRequest(socket);
    }

    void replyToPlainRequest(QTcpSocket* socket)
    {
        if (answer_ == FakeProxyAnswer::DropConnection) {
            socket->disconnectFromHost();
            return;
        }

        QByteArray response = "HTTP/1.1 200 OK\r\n";
        response += "Content-Type: application/json\r\n";
        response += "Content-Length: " + QByteArray::number(payload_.size()) + "\r\n";
        response += "Connection: close\r\n\r\n";
        response += payload_;
        socket->write(response);
        socket->flush();
        socket->disconnectFromHost();
    }

    // Declared before server_ on purpose: members are destroyed in reverse order, so server_ goes
    // first and the sockets it deletes still find a live hash when their disconnected handler runs.
    // The other way round the handler walks a destroyed QHash -- a crash this pattern has hit before
    // when a test ended while a request was still unanswered.
    QByteArray payload_;
    FakeProxyAnswer answer_ = FakeProxyAnswer::Payload;
    QHash<QTcpSocket*, QByteArray> requests_;
    QSet<QTcpSocket*> answered_;
    QSet<QTcpSocket*> heldPlainReplies_;
    QTcpServer server_;
};

// 取消后的探测回调静默返回；记录投递到会话的 MetaCall，避免把 stop 自身的状态信号
// 或服务端写完响应误当成后台完成。只在请求已 hold 且 stop 返回后安装。
class SessionQueuedCallbackSpy final : public QObject
{
public:
    explicit SessionQueuedCallbackSpy(QObject* session)
    {
        session->installEventFilter(this);
    }

    int count() const
    {
        return count_;
    }

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::MetaCall) {
            ++count_;
        }
        return false;
    }

private:
    int count_ = 0;
};

QByteArray locationProbePayload()
{
    return QByteArrayLiteral(
        R"({"status":"success","country":"Japan","countryCode":"JP","city":"Tokyo","query":"203.0.113.9"})");
}

struct ProxySessionHarness final
    : public IRuntimeProfileResolver
    , public IRuntimeEnvironment
    , public IProxyActivationCoordinator
{
    explicit ProxySessionHarness(
        QByteArray proxyPayload = locationProbePayload(),
        FakeProxyAnswer proxyAnswer = FakeProxyAnswer::Payload)
        : proxyServer(std::move(proxyPayload), proxyAnswer)
        , configWriter(tempDir.path())
    {
        session = std::make_unique<ProxySession>(ProxySession::Dependencies{
            mainCore,
            auxiliaryCore,
            configWriter,
            locationProbe,
            livenessProbe,
            backgroundTasks,
            *this,
            *this,
            *this
        });
        // The unproxied cross-check the gate consults only after it has failed. Scripted rather than
        // left to the real probe: that one walks the public internet, so an unscripted test would
        // have its outcome decided by whichever network the machine running it happens to have.
        // The default answers "yes, this machine is fine", which is the assumption every case
        // written before the fail-open branch already made -- the node is the one at fault.
        session->setDirectConnectivityCheck([this](int) {
            directConnectivityCheckCount.fetch_add(1);
            return directConnectivityAvailable.load();
        });
        // The start tests stand up a fake proxy on the config's own ports, so the real
        // loopback bind probe would report the harness's own listener as a conflict.
        // Conflict tests override this per test with the real probe.
        session->setLocalPortAvailabilityCheck([](int) { return true; });
    }

    std::optional<VmessItem> resolveActiveServer() const override
    {
        return activeServer;
    }

    QList<VmessItem> resolveGroupServers(const QString&) const override
    {
        return groupServers;
    }

    CoreType resolveLaunchCoreType(const VmessItem& server) const override
    {
        return ::resolveRuntimeCoreType(server.coreType);
    }

    CoreInfo resolveCoreInfo(const VmessItem& server) const override
    {
        return coreInfoByType.isEmpty()
            ? coreInfo
            : coreInfoByType.value(resolveLaunchCoreType(server));
    }

    QString resolveRuntimeConfigPath(const VmessItem&) const override
    {
        return tempDir.filePath(QStringLiteral("runtime.json"));
    }

    QStringList resolveCoreCandidates(CoreType) const override
    {
        return {};
    }

    QString locateFirstExistingFile(const QStringList&) const override
    {
        return locatedCoreProgram;
    }

    QString currentIndexId() const override
    {
        return currentServerIndexId;
    }

    CoreType resolveRuntimeCoreType(CoreType type) const override
    {
        return ::resolveRuntimeCoreType(type);
    }

    QString resolveCoreInstallDirectory(CoreType) const override
    {
        return tempDir.path();
    }

    void cleanupPortProcesses() override
    {
    }

    OperationResult removeStaleTunAdapter() override
    {
        ++tunCleanupCount;
        if (tunCleanupDelayMs > 0) {
            QThread::msleep(tunCleanupDelayMs);
        }
        return tunCleanupResult;
    }

    bool skipCoreChecks() const override
    {
        return skipCoreChecksValue;
    }

    bool isWindowsPlatform() const override
    {
        return windowsPlatform;
    }

    bool isProcessElevated() const override
    {
        return true;
    }

    void cancelBackgroundTasksForStartup() override
    {
        ++cancelBackgroundTaskCount;
    }

    void refreshExistingCoreTypes() override
    {
        ++refreshExistingCoreTypesCount;
    }

    bool isSystemProxyEnabled() const override
    {
        return systemProxyEnabled;
    }


    // The snapshot trio, defaulted to the "host does not manage the system proxy" shape the
    // interface documents. Wiring them on in a test is the app's shape.
    SystemProxySnapshot capturedSystemProxySnapshot() const override
    {
        return snapshotsWired ? snapshot : SystemProxySnapshot{};
    }

    SystemProxySnapshot ensureSystemProxySnapshotCaptured() override
    {
        if (snapshotsWired && !snapshot.valid) {
            // Stands in for the registry read: the user's proxy as it looked before this session
            // wrote anything.
            snapshot = SystemProxySnapshot{};
            snapshot.valid = true;
            snapshot.enabled = true;
            snapshot.server = QStringLiteral("user-proxy.example:8080");
        }
        return capturedSystemProxySnapshot();
    }

    bool restoreSystemProxySnapshot(const SystemProxySnapshot& toRestore) override
    {
        if (!snapshotsWired) {
            return true;
        }
        ++restoreCount;
        lastRestoredServer = toRestore.server.value_or(QString());
        if (restoreSucceeds) {
            snapshot = SystemProxySnapshot{};
        }
        return restoreSucceeds;
    }
    bool updateSystemProxyMode(SystemProxyMode mode) override
    {
        ++proxyUpdateCount;
        lastProxyMode = mode;
        if (proxyUpdateSucceeds) {
            systemProxyEnabled = expectedSystemProxyEnabled(mode);
        }
        return proxyUpdateSucceeds;
    }

    // A server and request that let start() run the real startup branch instead of
    // bailing out early: an installed core executable, a local listener the port probe
    // can reach, an outbound that answers both the reachability gate and the location
    // probe, and a system-proxy mode that keeps the session active once the core is up.
    VmessItem launchableServer() const
    {
        VmessItem server;
        server.indexId = QStringLiteral("server-1");
        server.configType = ConfigType::VMess;
        server.coreType = CoreType::SingBox;
        server.address = QStringLiteral("example.com");
        server.port = 443;
        server.id = QStringLiteral("11111111-1111-1111-1111-111111111111");
        server.security = QStringLiteral("auto");
        return server;
    }

    ProxySession::StartRequest launchableRequest() const
    {
        ProxySession::StartRequest request;
        request.config = Config{};
        // The listening probe and both outbound probes must reach the same fake proxy, so the
        // dedicated probe port is pinned to it rather than left to localPort + 103.
        request.config.localPort = proxyServer.port();
        request.config.localLocationProbePort = proxyServer.port();
        request.config.sysProxyType = static_cast<int>(SystemProxyMode::ForcedChange);
        // "Global" carries no geosite/geoip rule, so the generated sing-box config has no
        // remote rule_set and startup does not divert into the rule-set download.
        request.config.collection().routingModeId = QStringLiteral("builtin:global");
        return request;
    }

    QTemporaryDir tempDir;
    // Group-activation members the resolver answers with; empty unless a test sets it.
    QList<VmessItem> groupServers;
    FakeHttpProxyServer proxyServer;
    FakeCoreProcessHost mainCore;
    FakeCoreProcessHost auxiliaryCore;
    ClientConfigWriter configWriter;
    OutboundLocationProbeService locationProbe;
    OutboundLivenessProbeService livenessProbe;
    BackgroundTaskCoordinator backgroundTasks;
    std::unique_ptr<ProxySession> session;
    std::optional<VmessItem> activeServer;
    CoreInfo coreInfo;
    // What locateFirstExistingFile answers; empty unless a test drives the
    // TUN sidecar, whose program is resolved through it.
    QString locatedCoreProgram;
    // When set, resolveCoreInfo answers per launch core (the server's coreType) instead of the
    // single coreInfo above -- what a test needs to see which core a start actually launches.
    QMap<CoreType, CoreInfo> coreInfoByType;
    QString currentServerIndexId;
    bool systemProxyEnabled = false;
    // True for every test written before the config check moved off the start path; the
    // early-exit diagnostic tests turn it off to run the (scripted) check.
    bool skipCoreChecksValue = true;
    bool proxyUpdateSucceeds = true;
    int proxyUpdateCount = 0;
    int cancelBackgroundTaskCount = 0;
    int refreshExistingCoreTypesCount = 0;
    std::atomic_int tunCleanupCount = 0;
    int tunCleanupDelayMs = 0;
    OperationResult tunCleanupResult = OperationResult::ok(QStringLiteral("tun cleanup skipped"));
    // The TUN-after-stop cleanup only runs on Windows; a test that drives it
    // flips this on once the session is up, so the startup path is unchanged.
    bool windowsPlatform = false;
    SystemProxyMode lastProxyMode = SystemProxyMode::ForcedClear;
    // Snapshot-trio state; snapshotsWired stays false unless a test asks for the wired host.
    bool snapshotsWired = false;
    bool restoreSucceeds = true;
    int restoreCount = 0;
    QString lastRestoredServer;
    SystemProxySnapshot snapshot;
    // Read on the worker thread the gate runs on, so both are atomic; the count is also the proof
    // that the cross-check is consulted on the failure path and nowhere else.
    std::atomic_bool directConnectivityAvailable{true};
    std::atomic_int directConnectivityCheckCount{0};
};

// Large enough that the scripted probe never recovers on its own, so a test that wants a lasting
// outage does not have to pick a number that depends on how many probes happen to run.
constexpr int kScriptAlwaysFails = 1000000;

// A scripted stand-in for the injected availability probe. Probes fail while
// `failuresRemaining` is positive and succeed afterwards, which is how the watch's whole
// tolerate-then-warn-then-clear sequence is driven without a real node. Both counters are atomic
// because the probe runs on a worker thread while the test reads them from the main one.
struct ScriptedAvailability {
    std::atomic_int calls{0};
    std::atomic_int failuresRemaining{0};
};

ProxySession::AvailabilityCheck makeScriptedCheck(const std::shared_ptr<ScriptedAvailability>& script)
{
    return [script](const Config&) {
        script->calls.fetch_add(1);
        return script->failuresRemaining.fetch_sub(1) > 0
            ? OperationResult::fail(QStringLiteral("Availability check: -1 ms"))
            : OperationResult::ok(QStringLiteral("Availability check: 12 ms"));
    };
}

// One free loopback port number: bound and released, the same shape as
// ProxySession::pickFreeLoopbackPort. A caller that needs the port held keeps its own
// QTcpServer listening on it.
int takeFreeLoopbackPort()
{
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost, 0)) {
        return 0;
    }
    return probe.serverPort();
}

// Drives the session through the real startup cascade to Proxying, the only phase the health watch
// runs in. Returns false instead of asserting so the caller can QVERIFY2 it with a message: the
// QTest macros need to `return` from the test function and cannot be used from here.
bool driveToProxying(ProxySessionHarness& harness)
{
    if (!harness.tempDir.isValid() || !harness.proxyServer.listen()) {
        return false;
    }
    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    return QTest::qWaitFor(
        [&harness]() { return harness.session->phase() == ProxySession::Phase::Proxying; },
        5000);
}

// Drives an Xray + TUN session to Proxying, so the sing-box sidecar was
// really launched by the startup path and its launch target is recorded.
bool driveToProxyingWithAuxiliary(ProxySessionHarness& harness)
{
    if (!harness.tempDir.isValid() || !harness.proxyServer.listen()) {
        return false;
    }
    harness.coreInfo.type = CoreType::Xray;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("xray.exe"));
    harness.locatedCoreProgram = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    // Xray startup validates its geo databases before launching; placeholder
    // files keep the activation off the download-and-resume path.
    for (const QString& geoFile : {QStringLiteral("geoip.dat"), QStringLiteral("geosite.dat")}) {
        QFile file(harness.tempDir.filePath(geoFile));
        if (!file.open(QIODevice::WriteOnly) || file.write("geo") != 3) {
            return false;
        }
    }
    harness.activeServer = harness.launchableServer();
    harness.activeServer->coreType = CoreType::Xray;
    harness.currentServerIndexId = harness.activeServer->indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.tun().tunModeItem.enableTun = true;
    // VMess defaults to sing-box, which needs no sidecar; pin it to Xray so
    // the TUN compatibility relay is part of the activation.
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)});
    request.existingCoreTypes = {CoreType::Xray, CoreType::SingBox};
    harness.session->start(request);
    // TUN cleanup is asynchronous, so the cores launch after start() returns;
    // report the main core up only once it has actually been started.
    if (!QTest::qWaitFor([&harness]() { return harness.mainCore.startCount == 1; }, 5000)) {
        return false;
    }
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    return QTest::qWaitFor(
               [&harness]() { return harness.session->phase() == ProxySession::Phase::Proxying; },
               5000)
        && harness.auxiliaryCore.startCount == 1;
}

// The same stand-up as driveToProxyingWithAuxiliary, stopped one step earlier: the main core
// has been launched (its fake start() ran) and the TUN sidecar is up, but the core has not yet
// reported "started". For cases that make the main core fail from exactly that point.
bool driveToTunSidecarStarted(ProxySessionHarness& harness)
{
    if (!harness.tempDir.isValid() || !harness.proxyServer.listen()) {
        return false;
    }
    harness.coreInfo.type = CoreType::Xray;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("xray.exe"));
    harness.locatedCoreProgram = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    for (const QString& geoFile : {QStringLiteral("geoip.dat"), QStringLiteral("geosite.dat")}) {
        QFile file(harness.tempDir.filePath(geoFile));
        if (!file.open(QIODevice::WriteOnly) || file.write("geo") != 3) {
            return false;
        }
    }
    harness.activeServer = harness.launchableServer();
    harness.activeServer->coreType = CoreType::Xray;
    harness.currentServerIndexId = harness.activeServer->indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.tun().tunModeItem.enableTun = true;
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)});
    request.existingCoreTypes = {CoreType::Xray, CoreType::SingBox};
    harness.session->start(request);
    return QTest::qWaitFor([&harness]() { return harness.mainCore.startCount == 1; }, 5000)
        && harness.auxiliaryCore.startCount == 1;
}

QStringList logLines(const QSignalSpy& spy)
{
    QStringList lines;
    lines.reserve(spy.count());
    for (const QList<QVariant>& call : spy) {
        lines.append(call.at(0).toString());
    }
    return lines;
}

QString findLogLine(const QStringList& lines, const QString& needle)
{
    for (const QString& line : lines) {
        if (line.contains(needle)) {
            return line;
        }
    }
    return {};
}

} // namespace

void ProxySessionTests::startFailsWhenNoActiveServer()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    ProxySession::StartRequest request;
    request.config = Config{};
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(failedSpy.takeFirst().at(0).toString().contains(QStringLiteral("No active server")));
    QCOMPARE(harness.mainCore.startCount, 0);
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isActivationInProgress());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::startFailsWhenLocalPortIsOccupied()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QTcpServer occupant;
    QVERIFY(occupant.listen(QHostAddress::LocalHost, 0));
    const int occupiedPort = occupant.serverPort();

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.localPort = occupiedPort;
    request.config.localHttpPort = 0;
    request.config.localLocationProbePort = takeFreeLoopbackPort();
    QVERIFY(request.config.localLocationProbePort > 0);
    // The other two inbounds must be free, or the failure would name them instead.
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(occupiedPort + 1));
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(request.config.localLocationProbePort));

    harness.session->setLocalPortAvailabilityCheck(&LocalPortConflictCheck::isLocalTcpPortFree);

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    const QString message = failedSpy.takeFirst().at(0).toString();
    QVERIFY(message.contains(QString::number(occupiedPort)));
    QVERIFY(message.contains(QStringLiteral("SOCKS")));
    QCOMPARE(harness.mainCore.startCount, 0);
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isActivationInProgress());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::startFailsWhenHttpInboundPortIsOccupied()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QTcpServer occupant;
    QVERIFY(occupant.listen(QHostAddress::LocalHost, 0));
    const int occupiedPort = occupant.serverPort();

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.localPort = takeFreeLoopbackPort();
    QVERIFY(request.config.localPort > 0);
    request.config.localHttpPort = occupiedPort;
    request.config.localLocationProbePort = takeFreeLoopbackPort();
    QVERIFY(request.config.localLocationProbePort > 0);
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(request.config.localPort));
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(request.config.localLocationProbePort));

    harness.session->setLocalPortAvailabilityCheck(&LocalPortConflictCheck::isLocalTcpPortFree);

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    const QString message = failedSpy.takeFirst().at(0).toString();
    QVERIFY(message.contains(QString::number(occupiedPort)));
    QVERIFY(message.contains(QStringLiteral("HTTP")));
    QCOMPARE(harness.mainCore.startCount, 0);
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isActivationInProgress());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::startFailsWhenLocationProbePortIsOccupied()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QTcpServer occupant;
    QVERIFY(occupant.listen(QHostAddress::LocalHost, 0));
    const int occupiedPort = occupant.serverPort();

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.localPort = takeFreeLoopbackPort();
    QVERIFY(request.config.localPort > 0);
    request.config.localHttpPort = 0;
    request.config.localLocationProbePort = occupiedPort;
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(request.config.localPort));
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(request.config.localPort + 1));

    harness.session->setLocalPortAvailabilityCheck(&LocalPortConflictCheck::isLocalTcpPortFree);

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    const QString message = failedSpy.takeFirst().at(0).toString();
    QVERIFY(message.contains(QString::number(occupiedPort)));
    QVERIFY(message.contains(QStringLiteral("location probe")));
    QCOMPARE(harness.mainCore.startCount, 0);
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isActivationInProgress());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::groupStartWritesAutoSelectConfigAndReachesProxying()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    VmessItem first = harness.launchableServer();
    VmessItem second = harness.launchableServer();
    second.indexId = QStringLiteral("server-2");
    second.address = QStringLiteral("second.example.com");
    harness.groupServers = {first, second};
    harness.currentServerIndexId = first.indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);
    QCOMPARE(failedSpy.count(), 0);

    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));

    // The runtime config the core was handed carries the urltest group over the "proxy" tag.
    QFile runtimeConfig(harness.tempDir.filePath(QStringLiteral("runtime.json")));
    QVERIFY(runtimeConfig.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(runtimeConfig.readAll()).object();
    runtimeConfig.close();
    bool sawGroup = false;
    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();
    for (const QJsonValue& value : outbounds) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("tag")).toString() == QStringLiteral("proxy")) {
            sawGroup = true;
            QCOMPARE(outbound.value(QStringLiteral("type")).toString(), QStringLiteral("urltest"));
            QCOMPARE(outbound.value(QStringLiteral("outbounds")).toArray().size(), 2);
        }
    }
    QVERIFY(sawGroup);

    harness.session->stop(true);
}

// A restart restore (and a switch into a group the active node does not belong to) starts a
// group session while config.currentIndexId still names a node outside the group. The async
// staleness guards must compare against the session's own activation identity (the anchor),
// not the resolver's single-node id -- otherwise the core is stopped as "stale" right after
// its port opens.
void ProxySessionTests::groupStartReachesProxyingWhenTheCurrentNodeIsOutsideTheGroup()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    VmessItem first = harness.launchableServer();
    VmessItem second = harness.launchableServer();
    second.indexId = QStringLiteral("server-2");
    second.address = QStringLiteral("second.example.com");
    harness.groupServers = {first, second};
    harness.currentServerIndexId = QStringLiteral("node-outside-the-group");

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);
    QCOMPARE(failedSpy.count(), 0);

    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));

    harness.session->stop(true);
}
// The anchor is the current node, a VMess pinned to Xray (no auto-select group); the group's
// other members are Trojan on sing-box. The group re-anchors on the first Trojan member, and the
// core that starts has to be sing-box -- the core the urltest config is written for -- not the
// Xray the original anchor would have resolved to.
void ProxySessionTests::groupStartLaunchesTheCoreOfTheReAnchoredMember()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    CoreInfo xrayInfo;
    xrayInfo.type = CoreType::Xray;
    xrayInfo.program = harness.tempDir.filePath(QStringLiteral("xray.exe"));
    CoreInfo singBoxInfo;
    singBoxInfo.type = CoreType::SingBox;
    singBoxInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.coreInfoByType.insert(CoreType::Xray, xrayInfo);
    harness.coreInfoByType.insert(CoreType::SingBox, singBoxInfo);

    VmessItem xrayAnchor = harness.launchableServer();
    xrayAnchor.indexId = QStringLiteral("xray-anchor");
    xrayAnchor.coreType = CoreType::Xray;
    VmessItem trojan = harness.launchableServer();
    trojan.indexId = QStringLiteral("trojan-1");
    trojan.configType = ConfigType::Trojan;
    trojan.address = QStringLiteral("trojan.example.com");
    trojan.streamSecurity = QStringLiteral("tls");
    trojan.sni = trojan.address;
    harness.groupServers = {xrayAnchor, trojan};
    harness.currentServerIndexId = xrayAnchor.indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)});
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::Trojan), static_cast<int>(CoreType::SingBox)});

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);
    QCOMPARE(failedSpy.count(), 0);

    QCOMPARE(harness.mainCore.startCount, 1);
    QCOMPARE(static_cast<int>(harness.mainCore.lastCoreInfo.type), static_cast<int>(CoreType::SingBox));
    QCOMPARE(harness.mainCore.lastCoreInfo.program, singBoxInfo.program);

    QFile runtimeConfig(harness.tempDir.filePath(QStringLiteral("runtime.json")));
    QVERIFY(runtimeConfig.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(runtimeConfig.readAll()).object();
    runtimeConfig.close();
    bool sawGroup = false;
    for (const QJsonValue& value : root.value(QStringLiteral("outbounds")).toArray()) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("tag")).toString() == QStringLiteral("proxy")) {
            sawGroup = true;
            QCOMPARE(outbound.value(QStringLiteral("type")).toString(), QStringLiteral("urltest"));
            QCOMPARE(outbound.value(QStringLiteral("outbounds")).toArray().size(), 1);
        }
    }
    QVERIFY(sawGroup);

    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    harness.session->stop(true);
}

// The cap counts members that can run: five Xray-only members at the head of the group must not
// take five of the twenty places, leaving the core with fifteen.
void ProxySessionTests::groupStartFiltersForeignMembersBeforeTheCap()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    QList<VmessItem> members;
    for (int index = 0; index < 5; ++index) {
        VmessItem member = harness.launchableServer();
        member.indexId = QStringLiteral("xray-%1").arg(index);
        member.address = QStringLiteral("xray-%1.example.com").arg(index);
        member.coreType = CoreType::Xray;
        members.append(member);
    }
    for (int index = 0; index < 22; ++index) {
        VmessItem member = harness.launchableServer();
        member.indexId = QStringLiteral("trojan-%1").arg(index);
        member.configType = ConfigType::Trojan;
        member.address = QStringLiteral("trojan-%1.example.com").arg(index);
        member.streamSecurity = QStringLiteral("tls");
        member.sni = member.address;
        members.append(member);
    }
    harness.groupServers = members;
    harness.currentServerIndexId = members.constFirst().indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)});
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::Trojan), static_cast<int>(CoreType::SingBox)});

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);
    QCOMPARE(failedSpy.count(), 0);

    bool sawCapLine = false;
    for (const QList<QVariant>& arguments : logSpy) {
        if (arguments.at(0).toString().contains(QStringLiteral("has 22 server(s); the auto-select group is capped at 20"))) {
            sawCapLine = true;
        }
    }
    QVERIFY(sawCapLine);

    QFile runtimeConfig(harness.tempDir.filePath(QStringLiteral("runtime.json")));
    QVERIFY(runtimeConfig.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(runtimeConfig.readAll()).object();
    runtimeConfig.close();
    int memberOutbounds = 0;
    for (const QJsonValue& value : root.value(QStringLiteral("outbounds")).toArray()) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("tag")).toString().startsWith(QStringLiteral("member-"))) {
            ++memberOutbounds;
            QCOMPARE(outbound.value(QStringLiteral("type")).toString(), QStringLiteral("trojan"));
        }
    }
    QCOMPARE(memberOutbounds, 20);

    harness.session->stop(true);
}

// One failure, one event: a spent group target is not a second signal the host has to pair with
// failed() through state of its own, it is failed()'s own second argument -- and an ordinary
// failure carries an empty one.
void ProxySessionTests::aSpentGroupTargetTravelsInItsOneFailedEvent()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");

    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
    harness.session->start(request);
    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(failedSpy.at(0).at(1).toString(), QStringLiteral("US"));

    // An ordinary failure (no active server for a single-node start): no spent target.
    ProxySession::StartRequest singleNode = harness.launchableRequest();
    harness.session->start(singleNode);
    QCOMPARE(failedSpy.count(), 2);
    QVERIFY(failedSpy.at(1).at(0).toString().contains(QStringLiteral("No active server")));
    QVERIFY(failedSpy.at(1).at(1).toString().isEmpty());
}

void ProxySessionTests::groupStartFailsWhenTheGroupHasNoEmbeddableMember()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    // The target itself is spent, so the failure carries the leave-group-mode cue: the reason
    // text, and the location id it should spend.
    QCOMPARE(failedSpy.at(0).at(1).toString(), QStringLiteral("US"));
    QVERIFY2(failedSpy.at(0).at(0).toString().contains(QStringLiteral("no server this core can embed")),
        qPrintable(failedSpy.at(0).at(0).toString()));
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
    QCOMPARE(harness.mainCore.startCount, 0);
}

// The other "the target cannot run" class: the members exist, but the launch core cannot build
// an auto-select group for them (every protocol pinned to Xray, which has no group). Same cue
// as the empty group, from the writer's generation failure rather than the resolver's.
void ProxySessionTests::groupStartEmitsTargetUnavailableWhenTheCoreCannotBuildTheGroup()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    VmessItem first = harness.launchableServer();
    VmessItem second = harness.launchableServer();
    second.indexId = QStringLiteral("server-2");
    second.address = QStringLiteral("second.example.com");
    harness.groupServers = {first, second};
    harness.currentServerIndexId = first.indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");
    // Every protocol pinned to Xray: the writer's generation rejects the whole member set.
    request.config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess),
        static_cast<int>(CoreType::Xray)});

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(failedSpy.at(0).at(1).toString(), QStringLiteral("US"));
    QVERIFY2(failedSpy.at(0).at(0).toString().contains(QStringLiteral("Xray")),
        qPrintable(failedSpy.at(0).at(0).toString()));
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
    QCOMPARE(harness.mainCore.startCount, 0);
}

// The member cap is the session's runtime policy: a 25-server group embeds exactly 20 members
// (the anchor safe at the front), and the truncation is said out loud so the "20 node(s)"
// display never looks like the group's real size.
void ProxySessionTests::groupStartCapsTheAutoSelectGroupAndLogsTheTruncation()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));

    QList<VmessItem> members;
    for (int index = 0; index < 25; ++index) {
        VmessItem member = harness.launchableServer();
        member.indexId = QStringLiteral("server-%1").arg(index);
        member.address = QStringLiteral("server-%1.example.com").arg(index);
        members.append(member);
    }
    harness.groupServers = members;
    harness.currentServerIndexId = members.constFirst().indexId;

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.ui().activeLocationGroupId = QStringLiteral("US");

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    harness.session->start(request);

    bool sawCapLine = false;
    for (const QList<QVariant>& arguments : logSpy) {
        if (arguments.at(0).toString().contains(QStringLiteral("has 25 server(s); the auto-select group is capped at 20"))) {
            sawCapLine = true;
        }
    }
    QVERIFY2(sawCapLine, qPrintable(logSpy.isEmpty() ? QStringLiteral("(no log lines)") : logSpy.at(0).at(0).toString()));

    QFile runtimeConfig(harness.tempDir.filePath(QStringLiteral("runtime.json")));
    QVERIFY(runtimeConfig.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(runtimeConfig.readAll()).object();
    runtimeConfig.close();
    int memberOutbounds = 0;
    int groupOutboundCount = 0;
    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();
    for (const QJsonValue& value : outbounds) {
        const QJsonObject outbound = value.toObject();
        const QString tag = outbound.value(QStringLiteral("tag")).toString();
        if (tag.startsWith(QStringLiteral("member-"))) {
            ++memberOutbounds;
        }
        if (tag == QStringLiteral("proxy")) {
            groupOutboundCount = outbound.value(QStringLiteral("outbounds")).toArray().size();
        }
    }
    QCOMPARE(memberOutbounds, 20);
    QCOMPARE(groupOutboundCount, 20);

    harness.session->stop(true);
}

void ProxySessionTests::startReachesProxyingWhenCoreListensAndLocationResolves()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy activatedSpy(harness.session.get(), SIGNAL(activated(QString)));
    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    harness.session->start(harness.launchableRequest());

    // start() runs the whole synchronous cascade, so the core is already launched by the
    // time it returns and only its readiness callback is still outstanding.
    QCOMPARE(harness.mainCore.startCount, 1);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::StartCoreProcess));
    QVERIFY(harness.session->isActivationInProgress());

    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(activatedSpy.count(), 1);
    QVERIFY(harness.session->isActive());
    QVERIFY(!harness.session->isActivationInProgress());
    QVERIFY(harness.session->isManagedProxyActive());
    QVERIFY(harness.session->outboundReachable());
    // Proxying no longer waits for the location: the gate is the reachability probe, and the
    // location is asked for afterwards, so it lands after the phase change rather than before it.
    // The unresolvable-location test below pins that ordering deterministically.
    QTRY_VERIFY(harness.session->serverLocation().contains(QStringLiteral("Japan")));
    QCOMPARE(static_cast<int>(harness.lastProxyMode), static_cast<int>(SystemProxyMode::ForcedChange));
    QVERIFY(harness.systemProxyEnabled);

    harness.session->stop(true);
    QCOMPARE(harness.mainCore.stopCount, 1);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::startFailsWhenTheOutboundNeverAnswers()
{
    // A proxy that accepts the connection and then hangs up without a status line: the core is
    // listening, so the listening probe passes, but nothing gets through it. This is the one
    // condition the startup is still allowed to fail on.
    ProxySessionHarness harness(QByteArrayLiteral(""), FakeProxyAnswer::DropConnection);
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    // A real core exits when it is asked to stop, which is what takes the session from Stopping
    // back to Stopped after the rollback; without this the fake leaves it parked in Stopping.
    harness.mainCore.emitExitOnStop = true;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy activatedSpy(harness.session.get(), SIGNAL(activated(QString)));

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(failedSpy.count(), 1);

    // Every host has to name itself. With a single shared reason field the last writer wins, and
    // whenever nothing succeeds the last writer is the deadline -- which is how a probe ends up
    // explaining nothing at all.
    const QString reason = failedSpy.takeFirst().at(0).toString();
    QVERIFY2(reason.contains(QStringLiteral("gstatic.com")), qPrintable(reason));
    QVERIFY2(reason.contains(QStringLiteral("cloudflare.com")), qPrintable(reason));

    QCOMPARE(activatedSpy.count(), 0);
    QVERIFY(!harness.session->outboundReachable());
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isManagedProxyActive());
    // The system proxy is never applied, and the rollback clears whatever the attempt had set.
    QVERIFY(!harness.systemProxyEnabled);
    // The cross-check ran and came back "this machine is fine", which is what makes the failure the
    // node's. Without it the gate would have no way to tell this case from the one below.
    QCOMPARE(harness.directConnectivityCheckCount.load(), 1);
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

// The fail-open half of the gate. The node answers nothing, but this machine cannot reach the probe
// hosts on its own either -- so the fault is here, not in the node. Failing closed in that
// situation takes the proxy away from a user whose local network is already the problem, so the
// check is waived, the warning says why, and the session comes up anyway.
void ProxySessionTests::gateFailureWithNoLocalConnectivityAppliesTheProxyAnyway()
{
    ProxySessionHarness harness(QByteArrayLiteral(""), FakeProxyAnswer::DropConnection);
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("singbox.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    harness.mainCore.emitExitOnStop = true;
    // The unproxied cross-check fails too, which is the evidence that the local path is the broken
    // one. Scripted rather than real: the real check walks the public internet.
    harness.directConnectivityAvailable = false;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy activatedSpy(harness.session.get(), SIGNAL(activated(QString)));
    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy checklistSpy(harness.session.get(), SIGNAL(checklistUpdated(QStringList)));
    // Every UI sync, with the two facts the tray and title qualify on. The sync runs
    // synchronously inside setServerWarning, so this also pins the publication order: a
    // sync that can already see the waiver sentence must already see the flag, or the
    // tray/title publish one snapshot claiming a verified exit.
    QList<QPair<QString, bool>> syncs;
    QObject::connect(harness.session.get(), &ProxySession::statusSyncRequested,
                     harness.session.get(), [&harness, &syncs]() {
                         syncs.append({harness.session->serverWarning(),
                                       harness.session->exitUnverified()});
                     });

    ProxySession::StartRequest request = harness.launchableRequest();
    request.showOverlay = true;
    // A distinctive value, so the assertion below proves the *effective* resolver is logged rather
    // than whatever the defaults happen to be.
    request.config.dns().proxyServerDns = QStringLiteral("9.9.9.9");
    harness.session->start(request);
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));

    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(activatedSpy.count(), 1);
    QVERIFY(harness.session->outboundReachable());
    QVERIFY(harness.session->isManagedProxyActive());
    QVERIFY(harness.systemProxyEnabled);
    QCOMPARE(harness.directConnectivityCheckCount.load(), 1);

    // The waiver is not silent: the user has to be able to see that the check did not pass, and the
    // warning has to outlive the checklist. The location probe that follows fails too (the same
    // dead proxy), and must not overwrite a stronger warning with its own.
    QVERIFY2(!harness.session->serverWarning().isEmpty(),
        qPrintable(logLines(logSpy).join(QStringLiteral("\n"))));
    QVERIFY2(harness.session->serverWarning().contains(QStringLiteral("could not be completed")),
        qPrintable(harness.session->serverWarning()));

    // And the log says which of the two verdicts it was, so a report does not read as "the gate
    // passed" when it was in fact waived.
    const QStringList lines = logLines(logSpy);
    QVERIFY2(!findLogLine(lines, QStringLiteral("Outbound check failed")).isEmpty(),
        qPrintable(lines.join(QStringLiteral("\n"))));
    QVERIFY2(!findLogLine(lines, QStringLiteral("waived")).isEmpty(),
        qPrintable(lines.join(QStringLiteral("\n"))));

    // The checklist must not claim the check passed either: the waived step carries the
    // Warning mark, so the overlay cannot be read as "the exit was verified" while
    // nothing was verified at all.
    QString connectionItem;
    for (const QList<QVariant>& emission : checklistSpy) {
        for (const QString& item : emission.at(0).toStringList()) {
            if (item.contains(QStringLiteral("Check outbound connection"))) {
                connectionItem = item;
            }
        }
    }
    QVERIFY2(connectionItem.startsWith(
                 coreStartupChecklistMark(CoreStartupCheckpointStatus::Warning)),
        qPrintable(connectionItem));

    // The tray and title qualify their running text from this flag, so a waived session
    // must report it -- and every sync that could see the waiver sentence must already
    // have seen it set, never one sync behind.
    QVERIFY(harness.session->exitUnverified());
    bool sawWaiverSync = false;
    for (const QPair<QString, bool>& sync : syncs) {
        if (sync.first.contains(QStringLiteral("could not be completed"))) {
            sawWaiverSync = true;
            QVERIFY2(sync.second,
                "a UI sync saw the waiver warning before exitUnverified was armed");
        }
    }
    QVERIFY(sawWaiverSync);

    // The one piece of evidence a "it must be DNS" explanation cannot be argued without. Asserted
    // on content rather than on the keys alone: a line that prints the keys with the wrong resolver
    // in them would answer the report with a confident lie.
    const QString dns = findLogLine(lines, QStringLiteral("DNS in effect"));
    QVERIFY2(!dns.isEmpty(), qPrintable(lines.join(QStringLiteral("\n"))));
    QVERIFY2(dns.contains(QStringLiteral("directDns=") + request.config.dns().directDns),
        qPrintable(dns));
    QVERIFY2(dns.contains(QStringLiteral("remoteDns=") + request.config.dns().remoteDns),
        qPrintable(dns));
    QVERIFY2(dns.contains(QStringLiteral("proxyServerDns=9.9.9.9")), qPrintable(dns));
    QVERIFY2(dns.contains(QStringLiteral("fakeIp=")), qPrintable(dns));

    harness.session->stop(true);
}

// The other half of the waiver: once this machine can reach the probe hosts directly
// again, the warning is retracted and the exit-unverified flag the tray/title qualify on
// must clear with it -- driven by a status sync, not left for some later incidental one.
void ProxySessionTests::waivedWarningRetractionClearsExitUnverified()
{
    ProxySessionHarness harness(QByteArrayLiteral(""), FakeProxyAnswer::DropConnection);
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("singbox.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    harness.mainCore.emitExitOnStop = true;
    harness.directConnectivityAvailable = false;
    // The availability probe always answers, so the health watch never raises a warning
    // of its own; its only job here is the short cadence the direct recheck shares.
    auto script = std::make_shared<ScriptedAvailability>();
    harness.session->setAvailabilityCheck(makeScriptedCheck(script), 10);

    QVERIFY(!harness.session->exitUnverified());

    QList<bool> syncFlags;
    QObject::connect(harness.session.get(), &ProxySession::statusSyncRequested,
                     harness.session.get(), [&harness, &syncFlags]() {
                         syncFlags.append(harness.session->exitUnverified());
                     });

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QTRY_VERIFY_WITH_TIMEOUT(harness.session->exitUnverified(), 5000);
    QVERIFY(harness.session->serverWarning().contains(QStringLiteral("could not be completed")));

    // The local network comes back. The recheck retracts the warning, the flag clears,
    // and a sync carries the cleared flag to the tray and title.
    const int syncsBeforeRecovery = syncFlags.size();
    harness.directConnectivityAvailable = true;
    QTRY_VERIFY_WITH_TIMEOUT(!harness.session->exitUnverified(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(
        !harness.session->serverWarning().contains(QStringLiteral("could not be completed")), 5000);
    QVERIFY2(syncFlags.size() > syncsBeforeRecovery,
        "retraction must request a status sync, not wait for an incidental one");
    QVERIFY(!syncFlags.last());

    harness.session->stop(true);
}

// The failure this pins: the waiver went up, then the node died too and the watch's own
// warning replaced it on the status bar; the user fixed the local network and the retraction
// fired an empty warningChanged -- wiping "Node unavailable" while the policy still counted it
// as shown, so the dead node was never warned about again for the rest of the session.
void ProxySessionTests::waivedWarningRetractionLeavesANodeWarningThatReplacedIt()
{
    ProxySessionHarness harness(QByteArrayLiteral(""), FakeProxyAnswer::DropConnection);
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("singbox.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    harness.mainCore.emitExitOnStop = true;
    harness.directConnectivityAvailable = false;
    auto script = std::make_shared<ScriptedAvailability>();
    // The node answers while the gate is being waived (so the waiver sentence is the one on the
    // bar), then dies: the watch warns after its second failed probe and stays warned.
    script->failuresRemaining = 0;
    harness.session->setAvailabilityCheck(makeScriptedCheck(script), 10);

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QTRY_VERIFY_WITH_TIMEOUT(harness.session->exitUnverified(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(
        harness.session->serverWarning().contains(QStringLiteral("could not be completed")), 5000);

    // Now the node dies. The watch's node warning replaces the waiver on the status bar.
    script->failuresRemaining = 1000;
    QTRY_VERIFY_WITH_TIMEOUT(
        harness.session->serverWarning().contains(QStringLiteral("Node unavailable")), 5000);
    QVERIFY(!harness.session->serverWarning().contains(QStringLiteral("could not be completed")));

    // The local network comes back. The retraction must clear the flag and the waived sentence,
    // and must NOT touch the node warning that is on the bar now.
    harness.directConnectivityAvailable = true;
    QTRY_VERIFY_WITH_TIMEOUT(!harness.session->exitUnverified(), 5000);
    QTest::qWait(100);
    QVERIFY2(harness.session->serverWarning().contains(QStringLiteral("Node unavailable")),
        qPrintable(harness.session->serverWarning()));
    QVERIFY(!harness.session->serverWarning().contains(QStringLiteral("could not be completed")));

    harness.session->stop(true);
}

// A user who reports "it says the node is unreachable" has to be answerable from the log alone:
// which attempt, which port, how many hosts were tried, how long it took, and which resolvers were
// in effect. Every one of those was missing before, and each is asserted here so it cannot quietly
// go missing again.
void ProxySessionTests::theGateResultAndTheActivationIdReachTheLog()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("singbox.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));

    const QString activationId = harness.session->activationId();
    QVERIFY2(!activationId.isEmpty(), "every activation must have a handle to correlate its lines");

    const QStringList lines = logLines(logSpy);
    const QString activating = findLogLine(lines, QStringLiteral("Activating"));
    QVERIFY2(!activating.isEmpty(), qPrintable(lines.join(QStringLiteral("\n"))));
    QVERIFY2(activating.contains(QStringLiteral("id=") + activationId), qPrintable(activating));

    const QString gate = findLogLine(lines, QStringLiteral("Outbound check passed"));
    QVERIFY2(!gate.isEmpty(), qPrintable(lines.join(QStringLiteral("\n"))));
    // The same handle as the Activating line: that is the whole point of it.
    QVERIFY2(gate.contains(QStringLiteral("id=") + activationId), qPrintable(gate));
    QVERIFY2(gate.contains(QStringLiteral("port=")), qPrintable(gate));
    QVERIFY2(gate.contains(QStringLiteral("hosts=")), qPrintable(gate));
    QVERIFY2(gate.contains(QStringLiteral("elapsed=")), qPrintable(gate));

    // The location line is emitted after the session is already up, so it is waited for rather than
    // read straight away.
    QTRY_VERIFY_WITH_TIMEOUT(
        findLogLine(logLines(logSpy), QStringLiteral("Detecting outbound IP location")).contains(
            QStringLiteral("id=") + activationId),
        5000);

    harness.session->stop(true);
}

// The advanced escape hatch. The same proxy that fails the gate above must not be consulted at all
// once the user has turned the check off: the system proxy is applied and the session comes up.
void ProxySessionTests::skipOutboundCheckAppliesTheProxyWithoutProbing()
{
    ProxySessionHarness harness(QByteArrayLiteral(""), FakeProxyAnswer::DropConnection);
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy activatedSpy(harness.session.get(), SIGNAL(activated(QString)));

    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.skipOutboundCheck = true;
    harness.session->start(request);
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(activatedSpy.count(), 1);
    // Waived, not confirmed -- but the session must still be reportable as active, otherwise the
    // option would leave the UI stuck on "inconsistent".
    QVERIFY(harness.session->outboundReachable());
    QVERIFY(harness.session->isActive());
    QVERIFY(harness.session->isManagedProxyActive());
    QVERIFY(harness.systemProxyEnabled);

    harness.session->stop(true);
}

void ProxySessionTests::anUnresolvableLocationDoesNotFailTheStartup()
{
    // The proxy answers everything with 200 and a body the location parser cannot read. The gate
    // only looks at the status code, so the session must come up: the location decorates the status
    // bar and decides nothing. This is the case that used to take the whole proxy down whenever one
    // of the third-party geo services was rate limiting.
    ProxySessionHarness harness(QByteArrayLiteral("<html>not a location</html>"));
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy activatedSpy(harness.session.get(), SIGNAL(activated(QString)));

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    // Reaching Proxying at all is the deterministic proof that the startup did not wait for the
    // location: the location probe in this harness can never produce one.
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QCOMPARE(activatedSpy.count(), 1);
    QVERIFY(harness.session->outboundReachable());
    QVERIFY(harness.session->isActive());
    QVERIFY(harness.session->isManagedProxyActive());

    // The location probe still reports, so the user and the log can see that the exit is unknown.
    QTRY_VERIFY_WITH_TIMEOUT(!harness.session->serverWarning().isEmpty(), 10000);

    QVERIFY(harness.session->serverLocation().isEmpty());
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QVERIFY(harness.session->isActive());
    QVERIFY(harness.systemProxyEnabled);
}

void ProxySessionTests::stopDuringHeldOutboundCheckIgnoresLateResult()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    harness.proxyServer.holdPlainReplies = true;

    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
    QSignalSpy activatedSpy(harness.session.get(), &ProxySession::activated);
    QSignalSpy statusSpy(harness.session.get(), &ProxySession::statusSyncRequested);

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_VERIFY_WITH_TIMEOUT(harness.proxyServer.heldPlainReplyCount() > 0, 2000);
    QCOMPARE(static_cast<int>(harness.session->phase()),
        static_cast<int>(ProxySession::Phase::CheckOutboundConnection));
    QCOMPARE(activatedSpy.count(), 0);
    QVERIFY(!harness.session->outboundReachable());
    QVERIFY(!harness.systemProxyEnabled);

    harness.session->stop(true);
    const int stoppedStatusCount = statusSpy.count();
    SessionQueuedCallbackSpy completionSpy(harness.session.get());
    harness.proxyServer.releasePlainReplies();

    // qWaitFor 在事件投递结束后检查条件，此时过期结果的回调也已执行完。
    QVERIFY(QTest::qWaitFor([&completionSpy]() { return completionSpy.count() > 0; }, 5000));

    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(activatedSpy.count(), 0);
    QCOMPARE(statusSpy.count(), stoppedStatusCount);
    QVERIFY(!harness.session->outboundReachable());
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isActivationInProgress());
    QVERIFY(!harness.session->isManagedProxyActive());
    QCOMPARE(static_cast<int>(harness.session->phase()),
        static_cast<int>(ProxySession::Phase::Stopped));
    QVERIFY(!harness.systemProxyEnabled);
}

void ProxySessionTests::stopDuringHeldLocationProbeIgnoresLateLocation()
{
    ProxySessionHarness harness;
    QSignalSpy activatedSpy(harness.session.get(), &ProxySession::activated);
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
    QSignalSpy locationSpy(harness.session.get(), &ProxySession::serverLocationChanged);
    QSignalSpy statusSpy(harness.session.get(), &ProxySession::statusSyncRequested);

    // activated 同线程同步发出，Tier1 已通过，随后启动的 geo 请求才被 hold。
    QObject::connect(harness.session.get(), &ProxySession::activated, harness.session.get(),
        [&harness]() { harness.proxyServer.holdPlainReplies = true; }, Qt::DirectConnection);
    QVERIFY2(driveToProxying(harness), "会话未进入 Proxying");
    QTRY_VERIFY_WITH_TIMEOUT(harness.proxyServer.heldGeoReplyCount() > 0, 2000);
    QCOMPARE(activatedSpy.count(), 1);
    QVERIFY(harness.session->serverLocation().isEmpty());

    harness.session->stop(true);
    const int stoppedLocationCount = locationSpy.count();
    const int stoppedStatusCount = statusSpy.count();
    SessionQueuedCallbackSpy completionSpy(harness.session.get());
    harness.proxyServer.releasePlainReplies();

    QVERIFY(QTest::qWaitFor([&completionSpy]() { return completionSpy.count() > 0; }, 5000));

    QCOMPARE(locationSpy.count(), stoppedLocationCount);
    QCOMPARE(statusSpy.count(), stoppedStatusCount);
    QCOMPARE(activatedSpy.count(), 1);
    QCOMPARE(failedSpy.count(), 0);
    QVERIFY(harness.session->serverLocation().isEmpty());
    QVERIFY(!harness.session->outboundReachable());
    QVERIFY(!harness.session->isActive());
    QVERIFY(!harness.session->isManagedProxyActive());
    QCOMPARE(static_cast<int>(harness.session->phase()),
        static_cast<int>(ProxySession::Phase::Stopped));
    QVERIFY(!harness.systemProxyEnabled);
}

void ProxySessionTests::failedLocationProbeDoesNotOverwriteHealthWarning()
{
    ProxySessionHarness harness(QByteArrayLiteral("<html>not a location</html>"));
    QSignalSpy activatedSpy(harness.session.get(), &ProxySession::activated);
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
    QSignalSpy logSpy(harness.session.get(), &ProxySession::logMessage);

    QObject::connect(harness.session.get(), &ProxySession::activated, harness.session.get(),
        [&harness]() { harness.proxyServer.holdPlainReplies = true; }, Qt::DirectConnection);
    QVERIFY2(driveToProxying(harness), "会话未进入 Proxying");
    QTRY_VERIFY_WITH_TIMEOUT(harness.proxyServer.heldGeoReplyCount() > 0, 2000);

    const QString healthWarning = QStringLiteral("health outage");
    harness.session->setServerWarning(healthWarning);
    logSpy.clear();
    harness.proxyServer.releasePlainReplies();

    const auto locationProbeFinished = [&logSpy]() {
        for (const QList<QVariant>& arguments : logSpy) {
            const QString message = arguments.at(0).toString();
            if (message.contains(QStringLiteral("ip-api.com"))
                && message.contains(QStringLiteral("Outbound location response was empty."))) {
                return true;
            }
        }
        return false;
    };
    // 只有各轮 geo 探测结束后才会输出这个 payload 解析失败的日志，不能只等 warning 非空。
    QTRY_VERIFY_WITH_TIMEOUT(locationProbeFinished(),
        OutboundLocationProbeService::LocationProbeTotalTimeoutMs + 1000);

    QCOMPARE(harness.session->serverWarning(), healthWarning);
    QVERIFY(harness.session->serverLocation().isEmpty());
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(activatedSpy.count(), 1);
    QCOMPARE(static_cast<int>(harness.session->phase()),
        static_cast<int>(ProxySession::Phase::Proxying));
    QVERIFY(harness.session->isActive());
    QVERIFY(harness.session->outboundReachable());
    QVERIFY(harness.session->isManagedProxyActive());
    QVERIFY(harness.systemProxyEnabled);

    harness.session->stop(true);
}

void ProxySessionTests::startCancelsBackgroundTasksOnce()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    ProxySession::StartRequest request;
    request.config = Config{};
    harness.session->start(request);

    QCOMPARE(harness.cancelBackgroundTaskCount, 1);
}

void ProxySessionTests::tunCleanupResumeDoesNotCancelBackgroundTasksAgain()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.tunCleanupResult = OperationResult::ok(QStringLiteral("tun cleanup completed"));

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    ProxySession::StartRequest request;
    request.config = Config{};
    request.config.tun().tunModeItem.enableTun = true;
    harness.session->start(request);

    QTRY_COMPARE(failedSpy.count(), 1);
    QCOMPARE(harness.cancelBackgroundTaskCount, 1);
    QCOMPARE(harness.tunCleanupCount.load(), 1);
}

void ProxySessionTests::checklistOverlayCanBeRequestedDuringActivation()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.tunCleanupDelayMs = 100;
    harness.tunCleanupResult = OperationResult::ok(QStringLiteral("tun cleanup completed"));

    QSignalSpy checklistSpy(harness.session.get(), SIGNAL(checklistUpdated(QStringList)));
    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    ProxySession::StartRequest request;
    request.config = Config{};
    request.config.tun().tunModeItem.enableTun = true;
    request.showOverlay = false;
    harness.session->start(request);

    QCOMPARE(checklistSpy.count(), 0);
    harness.session->requestChecklistOverlay();

    QTRY_VERIFY(checklistSpy.count() > 0);
    const QStringList checklist = checklistSpy.takeFirst().at(0).toStringList();
    QVERIFY(!checklist.isEmpty());
    QVERIFY(checklist.join(QStringLiteral("\n")).contains(QStringLiteral("Environment cleanup")));

    QTRY_COMPARE(failedSpy.count(), 1);
}

void ProxySessionTests::serverWarningIsOwnedBySession()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    QSignalSpy syncSpy(harness.session.get(), SIGNAL(statusSyncRequested()));

    harness.session->setServerWarning(QStringLiteral("Please verify manually"));

    QCOMPARE(harness.session->serverWarning(), QStringLiteral("Please verify manually"));
    QCOMPARE(syncSpy.count(), 1);

    harness.session->setServerWarning({});

    QCOMPARE(harness.session->serverWarning(), QString());
    QCOMPARE(syncSpy.count(), 2);
}

void ProxySessionTests::startFailureCanRequestManualVerificationWarning()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    ProxySession::StartRequest request;
    request.config = Config{};
    request.warnOnFailure = true;
    harness.session->start(request);

    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(harness.session->serverWarning(), QStringLiteral("Please verify manually"));
}

void ProxySessionTests::stopForwardsToCoreHosts()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;
    harness.auxiliaryCore.running = true;

    harness.session->stop(true);

    QCOMPARE(harness.mainCore.stopCount, 1);
    QVERIFY(harness.mainCore.lastImmediate);
    QCOMPARE(harness.auxiliaryCore.stopCount, 1);
    QVERIFY(harness.auxiliaryCore.lastImmediate);
    QVERIFY(!harness.session->isActive());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::coreRunningReflectsProcessStateBeforeActive()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;

    QVERIFY(harness.session->isCoreRunning());
    QVERIFY(!harness.session->isActive());
}

void ProxySessionTests::restartDoesNothingWhenCoreStopped()
{
    ProxySessionHarness harness;

    ProxySession::StartRequest request;
    request.config = Config{};
    request.showOverlay = true;
    harness.session->restartIfRunning(request);
    harness.mainCore.triggerExited(true);

    QCOMPARE(harness.mainCore.stopCount, 0);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::switchServerEmitsResumeOnceAfterStopped()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;
    harness.mainCore.emitExitOnStop = true;
    harness.mainCore.setExitedCallback([&harness](int code, QProcess::ExitStatus status, bool stopRequested) {
        harness.session->handleCoreExitedForTest(code, status, stopRequested, false);
    });

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(serverSwitchResumeRequested(QString,bool,bool)));

    harness.session->switchServer(QStringLiteral("server-2"), false, true);

    QCOMPARE(harness.mainCore.stopCount, 1);
    QCOMPARE(resumeSpy.count(), 1);
    const QList<QVariant> arguments = resumeSpy.takeFirst();
    QCOMPARE(arguments.at(0).toString(), QStringLiteral("server-2"));
    QCOMPARE(arguments.at(1).toBool(), false);
    QCOMPARE(arguments.at(2).toBool(), true);

    harness.mainCore.triggerExited(true);
    QCOMPARE(resumeSpy.count(), 0);
}

void ProxySessionTests::switchServerDoesNothingWhenCoreStopped()
{
    ProxySessionHarness harness;

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(serverSwitchResumeRequested(QString,bool,bool)));

    harness.session->switchServer(QStringLiteral("server-2"), false, true);
    harness.mainCore.triggerExited(true);

    QCOMPARE(harness.mainCore.stopCount, 0);
    QCOMPARE(resumeSpy.count(), 0);
}

void ProxySessionTests::stopForCoreUpdateEmitsResumeOnceAfterStopped()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;
    harness.mainCore.emitExitOnStop = true;
    harness.mainCore.setExitedCallback([&harness](int code, QProcess::ExitStatus status, bool stopRequested) {
        harness.session->handleCoreExitedForTest(code, status, stopRequested, false);
    });

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(coreUpdateResumeRequested()));

    harness.session->stopForCoreUpdate();

    QCOMPARE(harness.mainCore.stopCount, 1);
    QCOMPARE(resumeSpy.count(), 1);

    harness.mainCore.triggerExited(true);
    QCOMPARE(resumeSpy.count(), 1);
}

void ProxySessionTests::stopForCoreUpdateDoesNothingWhenCoreStopped()
{
    ProxySessionHarness harness;

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(coreUpdateResumeRequested()));

    harness.session->stopForCoreUpdate();
    harness.mainCore.triggerExited(true);

    QCOMPARE(harness.mainCore.stopCount, 0);
    QCOMPARE(resumeSpy.count(), 0);
}

void ProxySessionTests::stopCancelsPendingServerSwitchResume()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(serverSwitchResumeRequested(QString,bool,bool)));

    harness.session->switchServer(QStringLiteral("server-2"), false, true);
    harness.session->stop(true);
    harness.mainCore.triggerExited(true);

    QCOMPARE(resumeSpy.count(), 0);
}

void ProxySessionTests::stopCancelsPendingCoreUpdateResume()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(coreUpdateResumeRequested()));
    QSignalSpy supersededSpy(harness.session.get(), SIGNAL(coreUpdateStopSuperseded()));

    harness.session->stopForCoreUpdate();
    harness.session->stop(true);
    harness.mainCore.triggerExited(true);

    QCOMPARE(resumeSpy.count(), 0);
    // The update waiting on that stop is told at once that its resume is
    // never coming, instead of sitting out its stop-wait timeout and then
    // restarting the core over the user's stop.
    QCOMPARE(supersededSpy.count(), 1);
}

void ProxySessionTests::switchSupersedesPendingCoreUpdateStop()
{
    // Same takeover through a node switch: the switch's own resume still
    // fires after the stop, the update's never does, and the update is
    // invalidated immediately.
    ProxySessionHarness harness;
    harness.mainCore.running = true;
    harness.mainCore.setExitedCallback([&harness](int code, QProcess::ExitStatus status, bool stopRequested) {
        harness.session->handleCoreExitedForTest(code, status, stopRequested, false);
    });

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(coreUpdateResumeRequested()));
    QSignalSpy supersededSpy(harness.session.get(), SIGNAL(coreUpdateStopSuperseded()));
    QSignalSpy switchSpy(harness.session.get(), SIGNAL(serverSwitchResumeRequested(QString,bool,bool)));

    harness.session->stopForCoreUpdate();
    // The fake host reports the core gone the moment stop() is called; the
    // real one keeps it running until the exit arrives, which is the window
    // the switch lands in.
    harness.mainCore.running = true;
    harness.session->switchServer(QStringLiteral("server-2"), false, true);
    QCOMPARE(supersededSpy.count(), 1);

    harness.mainCore.triggerExited(true);

    QCOMPARE(resumeSpy.count(), 0);
    QCOMPARE(switchSpy.count(), 1);
    QCOMPARE(supersededSpy.count(), 1);
}

void ProxySessionTests::coreUpdateResumeIsSentWhenTunCleanupFails()
{
    // The core stopped for the install and the TUN adapter cleanup after
    // its exit failed. The install only needed the core gone, so the resume
    // is sent anyway: withholding it left the update waiting out its full
    // stop-wait timeout with the core down, for a leftover adapter the
    // post-install restart's pre-start cleanup retries anyway.
    ProxySessionHarness harness;
    QVERIFY2(driveToProxyingWithAuxiliary(harness), "session did not reach Proxying");

    harness.windowsPlatform = true;
    harness.tunCleanupResult = OperationResult::fail(QStringLiteral("tun cleanup failed"));

    QSignalSpy resumeSpy(harness.session.get(), SIGNAL(coreUpdateResumeRequested()));
    QSignalSpy supersededSpy(harness.session.get(), SIGNAL(coreUpdateStopSuperseded()));

    harness.session->stopForCoreUpdate();
    harness.mainCore.triggerExited(true);

    QTRY_COMPARE(resumeSpy.count(), 1);
    QCOMPARE(supersededSpy.count(), 0);
}

void ProxySessionTests::stopCancelsPendingRestartResume()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;

    ProxySession::StartRequest request;
    request.config = Config{};
    request.showOverlay = true;

    harness.session->restartIfRunning(request);
    harness.session->stop(true);
    harness.mainCore.triggerExited(true);

    QVERIFY(harness.mainCore.stopCount >= 1);
    QCOMPARE(harness.mainCore.startCount, 0);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

// Issue #14, item 2. handleCoreExited() reacts to a crash by scheduling a start 50 ms out, and
// that decision is made before the timer runs -- nothing recorded a stop arriving in between. The
// start it re-enters is guarded by rejectOverlappingStart(), which refuses only a live core or the
// Stopping phase, and the stop has already taken both away. So the session resumed itself after
// the user asked it to stop: the connection they gave up came back on its own.
//
// The window is what made this invisible by hand -- the crash and the click are two events from
// two origins, and the test drives exactly that order.
void ProxySessionTests::stopCancelsARestartScheduledAfterTheCoreExited()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    // No exit callback here: the stop below runs before the host gets to report the exit, which
    // is the scheduling decision on its own.
    harness.mainCore.running = true;
    harness.session->handleCoreExitedForTest(1, QProcess::CrashExit, false, false);
    // The user stops inside the gap. This is the last word, and it must be.
    harness.session->stop(true);

    // The armed start's only visible effect is beginActivation() asking the activation
    // coordinator to cancel the startup background work before it does anything else, so that
    // counter proves whether it ran at all -- and a resumed start would also start a core.
    const int cancelsAfterStop = harness.cancelBackgroundTaskCount;
    const int startsAfterStop = harness.mainCore.startCount;
    QTest::qWait(200);

    QCOMPARE(harness.cancelBackgroundTaskCount, cancelsAfterStop);
    QCOMPARE(harness.mainCore.startCount, startsAfterStop);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::stopDuringTunCleanupCancelsStartupResume()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.tunCleanupDelayMs = 100;
    harness.tunCleanupResult = OperationResult::ok(QStringLiteral("tun cleanup completed"));

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    ProxySession::StartRequest request;
    request.config = Config{};
    request.config.tun().tunModeItem.enableTun = true;
    harness.session->start(request);

    QTRY_COMPARE(harness.tunCleanupCount.load(), 1);
    harness.session->stop(true);

    QTest::qWait(150);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(harness.mainCore.startCount, 0);
    QVERIFY(!harness.session->isActivationInProgress());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

// A start that arrives while a TUN cleanup is still running is rejected, but
// the rejection must not strand the session: before this fix the phase stayed
// at EnvironmentCleanup with nothing ever moving it out, which disabled
// Start/Stop, the TUN switch, subscription updates and speed tests until the
// program restarted. The assertions are synchronous, on purpose: the first
// start resumes once its cleanup finishes (the CleaningThenResume machinery),
// so a later phase read would describe that start, not the rejected one.
void ProxySessionTests::startDuringTunCleanupRecoversInsteadOfSticking()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    harness.tunCleanupDelayMs = 500;
    harness.tunCleanupResult = OperationResult::ok(QStringLiteral("tun cleanup completed"));

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy statusSpy(harness.session.get(), &ProxySession::statusSyncRequested);

    ProxySession::StartRequest request;
    request.config = Config{};
    request.config.tun().tunModeItem.enableTun = true;
    harness.session->start(request);

    QTRY_COMPARE(harness.tunCleanupCount.load(), 1);
    harness.session->start(request);

    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
    QVERIFY(!harness.session->isActivationInProgress());
    QVERIFY(statusSpy.count() > 0);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(harness.mainCore.startCount, 0);

    // The first start still resumes once its cleanup finishes, and terminates
    // cleanly for this bare config -- the fix abandons only the rejected
    // attempt, it does not cancel the one that was already running.
    QTRY_COMPARE(failedSpy.count(), 1);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
}

void ProxySessionTests::stopClearsAdoptedManagedSystemProxy()
{
    ProxySessionHarness harness;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);

    harness.session->stop(false);

    QCOMPARE(harness.proxyUpdateCount, 1);
    QCOMPARE(static_cast<int>(harness.lastProxyMode), static_cast<int>(SystemProxyMode::ForcedClear));
    QVERIFY(!harness.session->isManagedProxyActive());
    QVERIFY(!harness.systemProxyEnabled);
}

void ProxySessionTests::stopForCoreUpdateKeepsManagedProxyFlagWhenTheClearFails()
{
    ProxySessionHarness harness;
    harness.mainCore.running = true;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);
    harness.proxyUpdateSucceeds = false;

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));

    // This goes through stopInternal(..., clearPostStopAction = false), the only shape where the
    // clear result decides the flag: a plain stop() also runs clearProxyStateAfterStopped(), which
    // drops it unconditionally. The core is about to restart, so the system proxy stays pointed at
    // the local listener -- which is exactly why the session must not forget that it owns it.
    // The branch became reachable only once the concrete service stopped reporting every
    // ForcedClear as a success.
    harness.session->stopForCoreUpdate();

    QCOMPARE(harness.proxyUpdateCount, 1);
    QCOMPARE(static_cast<int>(harness.lastProxyMode), static_cast<int>(SystemProxyMode::ForcedClear));
    QVERIFY(harness.session->isManagedProxyActive());
    QVERIFY(harness.systemProxyEnabled);
    QVERIFY(logSpy.count() > 0);
    QVERIFY(logSpy.last().at(0).toString().contains(QStringLiteral("Failed to disable")));
}

void ProxySessionTests::stopRestoresThroughTheCapturedSnapshotWhenWired()
{
    ProxySessionHarness harness;
    harness.snapshotsWired = true;

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");

    // applySystemProxyAfterOutboundCheck captured the snapshot before its write, so the undo a
    // plain stop runs must put those values back rather than clearing.
    QVERIFY(harness.snapshot.valid);
    QCOMPARE(harness.snapshot.server.value_or(QString()), QStringLiteral("user-proxy.example:8080"));

    harness.session->stop(false);

    QCOMPARE(harness.restoreCount, 1);
    // The only registry write remains the startup's own ForcedChange; the stop restored.
    QCOMPARE(harness.proxyUpdateCount, 1);
    QVERIFY(!harness.session->isManagedProxyActive());
    // The spent evidence is behavioural, not the double's own bookkeeping: ownership is gone,
    // so a second stop must be a no-op -- the restore must not fire twice.
    harness.session->stop(false);
    QCOMPARE(harness.restoreCount, 1);
}

// A session that never wrote the registry must leave a proxy it does not own alone even when
// the registry is on, and a plain stop drops the ownership flag on a failed undo write while
// leaving the snapshot valid -- spent only by a successful restore, whatever retries on it later.
void ProxySessionTests::stopOnAnIdleSessionLeavesAnUnownedProxyAlone()
{
    ProxySessionHarness harness;
    // The registry is on, but with a user's own proxy: this session never applied one, so the
    // ownership decision must be LeaveAlone even though the user pressed stop.
    harness.systemProxyEnabled = true;

    harness.session->stop(false);

    QCOMPARE(harness.proxyUpdateCount, 0);
    QCOMPARE(harness.restoreCount, 0);
    QVERIFY(harness.systemProxyEnabled);
    QVERIFY(!harness.session->isManagedProxyActive());
}

void ProxySessionTests::plainStopForgetsOwnershipEvenWhenTheUndoWriteFails()
{
    ProxySessionHarness harness;
    harness.snapshotsWired = true;
    harness.restoreSucceeds = false;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);
    harness.snapshot.valid = true;
    harness.snapshot.enabled = true;
    harness.snapshot.server = QStringLiteral("user-proxy.example:8080");

    const SystemProxySnapshot before = harness.snapshot;

    harness.session->stop(false);

    // The restore was attempted and failed, and a plain stop still drops the flag: only
    // stopForCoreUpdate keeps it on a failed write, because a core restart is about to retry.
    QCOMPARE(harness.restoreCount, 1);
    // No ForcedClear may follow the failed restore. "The undo did not succeed" is not a reason
    // to clear, and a clear could not see the snapshot anyway -- the deleted coordinator line
    // used to be exactly this second write.
    QCOMPARE(harness.proxyUpdateCount, 0);
    // The snapshot survives a failed restore verbatim, spent only by a successful one, so
    // whatever retries later (as wired today, the next launch's recovery) sees exactly what to
    // put back. Compared field by field on purpose: "still valid" alone is vacuous in a harness
    // whose restore only spends on success.
    QVERIFY(harness.snapshot == before);
    QVERIFY(!harness.session->isManagedProxyActive());
}

// A plain stop -- toolbar or tray menu -- dismisses a checklist overlay
// still on the main window instead of leaving it over a stopped session.
// The failure overlay is kept for user dismissal after an internal failure
// stop; the user's own stop is that dismissal.
void ProxySessionTests::plainStopClearsAVisibleChecklistOverlay()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());

    QSignalSpy checklistSpy(harness.session.get(), SIGNAL(checklistUpdated(QStringList)));
    QSignalSpy clearedSpy(harness.session.get(), SIGNAL(checklistCleared()));

    ProxySession::StartRequest request = harness.launchableRequest();
    request.showOverlay = true;
    harness.session->start(request);
    QVERIFY(checklistSpy.count() > 0);
    QCOMPARE(clearedSpy.count(), 0);

    harness.session->stop(false);

    // The checklist has a minimum visible time, so the clear can land on a
    // timer rather than synchronously; wait for it instead of racing it.
    QTRY_COMPARE_WITH_TIMEOUT(clearedSpy.count(), 1, 3000);
}

// An immediate stop performs exactly one registry operation, and a failed restore is not
// retried with a Clear. Nothing *inside* the session may add a second undo after stop(true)
// returns.
void ProxySessionTests::immediateStopStaysSingleLayeredWhenTheRestoreFails()
{
    ProxySessionHarness harness;
    harness.snapshotsWired = true;
    harness.restoreSucceeds = false;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);
    harness.snapshot.valid = true;
    harness.snapshot.enabled = true;
    harness.snapshot.server = QStringLiteral("user-proxy.example:8080");

    harness.session->stop(true);

    QCOMPARE(harness.restoreCount, 1);
    QCOMPARE(harness.proxyUpdateCount, 0);
    QVERIFY(!harness.session->isManagedProxyActive());
}


// Issue #14 item A: the undo write failing is invisible in the log alone -- a user offline
// behind a dead proxy cannot read the log. The failure must be announced, once, and the
// announced shape is display-only: a second stop must not write the registry again (the
// plain-stop contract), the retry belongs to the next launch's recovery.
void ProxySessionTests::stopEmitsUndoFailedAndDoesNotRetryTheRegistryWrite()
{
    ProxySessionHarness harness;
    harness.snapshotsWired = true;
    harness.restoreSucceeds = false;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);
    harness.snapshot.valid = true;
    harness.snapshot.enabled = true;
    harness.snapshot.server = QStringLiteral("user-proxy.example:8080");

    QSignalSpy spy(harness.session.get(), &ProxySession::systemProxyUndoFailed);
    harness.session->stop(false);

    QCOMPARE(spy.count(), 1);
    QCOMPARE(harness.restoreCount, 1);

    harness.session->stop(false);

    // No re-announcement and no second write: the flag is gone after the first plain stop.
    QCOMPARE(spy.count(), 1);
    QCOMPARE(harness.restoreCount, 1);
    // And the snapshot is still there, untouched: it is spent only by a successful restore, so
    // the next launch's recovery is the retry the announcement promised. (This line also pins
    // the contract a withdrawn review patch wanted to flip -- spend-on-attempt would fail it.)
    QVERIFY(harness.snapshot.valid);
    QVERIFY(!harness.session->isManagedProxyActive());
}

// The other failure branch: no snapshot survived, so the undo was a Clear and it failed.
// The message here cannot promise a retry -- nothing retries -- but the announcement itself
// is the deliverable; the wording lives in the tr() strings and is not pinned.
void ProxySessionTests::stopEmitsUndoFailedWhenTheClearBranchFails()
{
    ProxySessionHarness harness;
    harness.snapshotsWired = true;
    harness.proxyUpdateSucceeds = false;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);
    // No valid snapshot: the undo decision falls to Clear.

    QSignalSpy spy(harness.session.get(), &ProxySession::systemProxyUndoFailed);
    harness.session->stop(false);

    QCOMPARE(spy.count(), 1);
    QCOMPARE(harness.proxyUpdateCount, 1);
}

// The failed-startup intent, pinned where the ledger asked for it: a dead session forgets the
// claim even when the undo write failed -- and the failure is announced through the item-A
// channel while it happens. Driven through the real failStartup() entry:
// no active server fails profile resolution on the synchronous half of start().
void ProxySessionTests::failedStartupForgetsOwnershipEvenWhenTheClearFails()
{
    ProxySessionHarness harness;
    harness.proxyUpdateSucceeds = false;
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);

    QSignalSpy undoFailed(harness.session.get(), &ProxySession::systemProxyUndoFailed);
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);

    harness.session->start(ProxySession::StartRequest{});

    QCOMPARE(harness.proxyUpdateCount, 1);
    QCOMPARE(undoFailed.count(), 1);
    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(!harness.session->isManagedProxyActive());
}
// --- Node health watch ---
//
// These cover the decision the watch makes, not the probe itself: the probe is injected, so what
// is under test here is when ProxySession starts and stops watching and what it does with each
// verdict. The policy's own arithmetic is pinned separately by proxy-health-watch-policy.

// The DisableRestart branch of handleCoreExited, reached the only way it is reachable: through the
// real crash-restart policy rather than by naming the branch. Five crashes are restarted, the sixth
// exhausts the budget and the policy answers DisableRestart -- #14 item B's second hiding place.
//
// Four conditions make the branch's forget the thing under test instead of an artefact:
//
// - The budget has to accumulate across the restarts, so the core has to be back up before the next
//   crash. A round whose start does not reach Proxying resets the count and every round is then
//   "crash 1"; the loop replays what the restart does (start, answer, crash unprompted), which is
//   the route the policy sees in production.
// - The rounds after the first do not go through start(). The previous crash left a restart timer
//   armed, and start() answers a request that arrives while a slot is still scheduled by opening
//   the checklist and returning -- the crash budget never advances. What the timer itself calls at
//   the end of its delay is startInternal(false, false, ...), which is the entry those rounds use.
// - The exit is reported with stopRequested false, like an unprompted crash. The handler ends at
//   `if (stopRequested) emit stopped()`, and the window that connects `stopped` calls stop(), so a
//   stopRequested exit would hand the forgetting to the plain-stop branch.
// - Ownership is read after the crash settles and before the next start. Arming the claim is the
//   startup's job (applySystemProxyAfterOutboundCheck sets it after a successful write), so a read
//   taken after the restart pins startInternal instead of this branch.
//
// What the pin is worth, stated plainly: it covers the handler's own ownership decision. It does
// not claim a lost claim is user-visible -- an orphaned flag is an internal invariant, and the
// user-facing failure it would cause (the next launch clearing a proxy it no longer owns) is
// closed by the retired-PID guard in the recovery test, not by this flag.
//
// Out of reach from here: the checklist-visible route, the only one that leaves keepOnNextStop_
// armed. Every crash leaves Proxying, and leaving Proxying clears the checklist; a start issued
// while the core still runs reaches keepForUserDismissal, but the exit that follows carries
// `stopRequested = true` and the handler's own stop branch then stops the session first.
ProxySession::StartRequest crashLoopRequest(const ProxySessionHarness& harness)
{
    ProxySession::StartRequest request = harness.launchableRequest();
    // The TUN-conflict retry sits in front of the crash budget and would send the same exit down a
    // different branch, so its precondition is off: no conflict was detected at this exit.
    request.config.tun().tunModeItem.enableTun = false;
    return request;
}

// One round: the core starts, answers, and exits unprompted.
//
// The round is over before the activation cascade gets to act on "the core is up". triggerStarted
// launches the readiness probe on a worker; its queued result reaches handleCoreStarted, which
// answers `!mainCore.isRunning()` by returning -- so the gate and the proxy write behind it never
// run. The flag is cleared here, right after triggerStarted and before the event loop is pumped,
// which makes that ordering a fact on every platform instead of a race: on a fast box the whole
// cascade (readiness, gate, ApplySystemProxy) used to fit inside the 20 ms below, re-arming the
// ownership flag the crash rounds assert about; on a slow one it did not. Every count in the
// crash-loop cases below is written against the cascade *not* having run -- the core went away
// while the session was still waiting for it, which is what a crash during startup looks like.
void crashOnce(ProxySessionHarness& harness, bool firstRound)
{
    if (firstRound) {
        harness.session->start(crashLoopRequest(harness));
    } else {
        // Later rounds replay what the restart timer does, continuation flag included: the
        // timer's start is the one that keeps the crash-restart budget the loop is spending.
        harness.session->startInternalForTest(false, false, false, /*crashRestartContinuation=*/true);
    }
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    harness.mainCore.running = false;
    QTest::qWait(20);
    harness.mainCore.triggerExited(false);
}

void ProxySessionTests::aDeadCoreForgetsOwnershipWithoutClearingTheSnapshot()
{
    ProxySessionHarness harness;
    harness.snapshotsWired = true;

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");
    QVERIFY(harness.session->isManagedProxyActive());
    QVERIFY(harness.snapshot.valid);
    const int writesAfterStartup = harness.proxyUpdateCount;

    // Nothing re-arms the health watch after a crash, but the watch would probe the real node if it
    // did, so the injected check stays empty on purpose: the crash loop is the subject.
    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy stoppedSpy(harness.session.get(), SIGNAL(stopped()));
    // The spent budget announces itself through `failed` rather than `stopped`: the UI only acts on
    // `stopped` while it is stopping, so the old emit reached nobody. The counter below is the
    // proof the plain-stop branch did not run -- a `stopped` here would be that branch.
    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));

    for (int round = 1; round <= 5; ++round) {
        harness.mainCore.running = false;
        crashOnce(harness, round == 1);
        // Budget still in hand, so the branch under test has not run. These say "nothing else
        // moved" rather than "ownership was still held": ProxySession's own crash-cooldown stops a
        // restarted core within three seconds, and the undo that follows an owned session with a
        // spent capture is a Clear -- so ownership does not survive a restart by construction. The
        // assert below pins the restart count, the write count pins the registry, and the stop
        // count pins that no exit ran the plain-stop branch. Ownership itself is asserted after
        // the sixth exit, where the flag is the branch's decision and no restart follows it.
        QVERIFY2(harness.mainCore.startCount == round + 1, "a crash round did not restart the core");
        QCOMPARE(harness.proxyUpdateCount, writesAfterStartup);
        QVERIFY2(stoppedSpy.count() == 0, "a crash round completed a stop");
    }

    harness.mainCore.running = false;
    crashOnce(harness, false);

    // The sixth exceeds kMaxCrashRestarts, so this exit took the DisableRestart branch and nothing
    // else -- the policy's own message is the evidence, not a count assumed here.
    const QStringList lines = logLines(logSpy);
    QVERIFY(findLogLine(lines, QStringLiteral("Auto-restart disabled after 6 consecutive failures."))
                .isEmpty() == false);
    QVERIFY(findLogLine(lines, QStringLiteral("System proxy restored because the core stopped."))
                .isEmpty() == false);
    // No `stopped`: the spent budget now ends at `failed`, because `stopped` was never delivered to
    // anyone who could act on it. The stop count and the failure count are the two halves of that.
    QCOMPARE(stoppedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 1);
    // The undo at the top of the handler restored through the capture the startup took; the branch
    // then forgot. One write, one restore, so no earlier round undid anything.
    QCOMPARE(harness.proxyUpdateCount, writesAfterStartup);
    QCOMPARE(harness.restoreCount, 1);
    QVERIFY(!harness.session->isManagedProxyActive());
    // The forget dropped the claim and nothing else. The capture is spent here, but a successful
    // restore is what spends it -- a different decision, taken by the undo. A version that cleared
    // the claim from inside clearProxyStateAfterStopped() would look identical on the flag while
    // the rest of that helper's state went with it, which is the reason the clear lives at the
    // call site.
    QVERIFY(!harness.snapshot.valid);
}

// The same branch with the undo write failing: the forget is the caller's intent, not a
// consequence of the write succeeding.
void ProxySessionTests::aDeadCoreForgetsOwnershipEvenWhenTheUndoWriteFails()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());
    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    // Adopted the way the aborted-startup cases adopt it, and for the reason the harness comment
    // gives: with no capture wired the undo decision lands on Clear, which is the branch whose
    // failure is observable. Applying the proxy through the startup path instead would make the
    // startup's own write the failing one, and a failed startup forgets too -- this case then could
    // not say which forget it saw.
    harness.systemProxyEnabled = true;
    harness.session->adoptManagedSystemProxy(true);
    harness.proxyUpdateSucceeds = false;

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy undoFailedSpy(harness.session.get(), &ProxySession::systemProxyUndoFailed);

    for (int round = 1; round <= 5; ++round) {
        harness.mainCore.running = false;
        crashOnce(harness, round == 1);
        // One failed undo and one announcement per restart decision, and the claim survives each:
        // that is the shape the branch below has to break.
        QCOMPARE(undoFailedSpy.count(), round);
    }

    harness.mainCore.running = false;
    crashOnce(harness, false);

    const QStringList lines = logLines(logSpy);
    QVERIFY(findLogLine(lines, QStringLiteral("Auto-restart disabled after 6 consecutive failures."))
                .isEmpty() == false);
    QVERIFY(findLogLine(lines, QStringLiteral("Failed to disable system proxy after the core stopped."))
                .isEmpty() == false);
    QCOMPARE(undoFailedSpy.count(), 6);
    QVERIFY(!harness.session->isManagedProxyActive());
}

// The half of the two cases above that is about a write arriving after the session is gone.
//
// The forget the cases above pin is a *write* to managedSystemProxyActive_, so the question this
// case has to answer is whether such a write can land on a destroyed session. It cannot, and the
// contract has two halves. First, every result handler the session posts (activationFinished,
// runOutboundCheck, the location probe) is a QMetaObject::invokeMethod(this, ..., QueuedConnection)
// -- queued to `this`, so it runs on the GUI thread, the *receiver's* thread, not the posting
// worker's; ~QObject then drops whatever is still queued to it. Second, the handlers that matter
// open with the session's lifetime gate: `if (guard.expired() || shuttingDown_.load()) return;`
// (`ProxySession.cpp:962`, `:1013`, `:1345`, `:1459`), where `guard` is the weak view of
// `lifetimeGuard_` captured by each posted task. Both gates are set by the destructor and only
// there: `~ProxySession()` writes `shuttingDown_ = true` and then `lifetimeGuard_.reset()`
// (`:198-199`), which is what expires every outstanding `guard`. stopInternal does not set either
// one; it requests cancellation, and the destructor is what closes the gate.
//
// An earlier version of this comment claimed those handlers land on the worker's thread and that
// ThreadSanitizer reports managedSystemProxyActive_ being raced from two threads. Running the
// suite under -fsanitize=thread does not produce that report: with the binary built against
// Debian's ship-without-TSAN Qt5, every reported race is inside libQt5Core's internals (see
// `tests/README-tsan.md`). The thread claim was wrong, so it is not written down here as fact.
// The mechanism written in its place was wrong too -- it named a `stateMutex_` and a `stopping`
// flag that do not exist in ProxySession, and credited the set to stopInternal -- so it is spelled
// out above against the real identifiers rather than left as a plausible-sounding story.
//
// The two cases above steer around the race by asserting ownership after the sixth crash, when the
// crash cooldown has already stopped a restarted core and dropped the claim. This one keeps the
// crash loop producing orphaned writes on purpose -- a capturing connection to an atomic worker
// count, no ownership read until the end -- and insists nothing lands after the session is gone.
// `tests/README-tsan.md` has the recipe for running the suite under -fsanitize=thread.
// The main-core half, unchanged by this patch on purpose. It is the shape the auxiliary case below
// copies, and a change that quietly made it two events would be exactly the regression these cases
// exist to catch -- so it is pinned here instead of being left to the crash-loop case above, which
// asserts the same thing only after driving a real session to Proxying.
//
// Driven without a start, because the announcement does not depend on one: the policy is reached
// with an exit the session never asked for, and six of those are what exhaust the budget. What this
// pins is the shape of the exit, not the road to it.
void ProxySessionTests::aSpentRestartBudgetOnTheMainCoreAnnouncesOneEvent()
{
    ProxySessionHarness harness;
    QSignalSpy stoppedSpy(harness.session.get(), &ProxySession::stopped);
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);

    for (int round = 1; round <= 6; ++round) {
        harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, false);
    }

    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(stoppedSpy.count(), 0);
}

// The auxiliary half of the spent budget. The main branch above was corrected alone: it stopped
// announcing `stopped` and left the auxiliary one emitting both, so a helper core that burnt its
// restart budget told the coordinator twice -- once that the session had stopped, once that it had
// failed -- and each of those handlers closes out a teardown (its own TUN write, its own flag
// release). Neither event is wrong; announcing both is.
void ProxySessionTests::aSpentRestartBudgetOnTheAuxiliaryCoreAnnouncesOneEvent()
{
    ProxySessionHarness harness;
    QSignalSpy stoppedSpy(harness.session.get(), &ProxySession::stopped);
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);

    for (int round = 1; round <= 5; ++round) {
        // A crash exit is the kind that counts; the earlier rounds only schedule a restart, and a
        // later round replaces that decision because the budget is cumulative. The exit does not
        // have to be real: the announcement only depends on the policy's verdict.
        harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, true);
    }

    // Still inside the budget: nothing has been announced, so the counts below are the sixth
    // exit's alone.
    QCOMPARE(stoppedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 0);

    harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, true);

    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(stoppedSpy.count(), 0);
    QVERIFY(failedSpy.constFirst().constFirst().toString().contains(
        QStringLiteral("Auto-restart disabled after 6 consecutive failures.")));
}

// The same exit, with a proxy this session is carrying. The two announcements above are not
// merely redundant on the wire: each one runs a teardown, so both of them wrote -- and the second
// write landed on whatever the first had just decided.
//
// Counts undos, not registry writes, and that is the honest unit here. A Clear that succeeds sets
// the registry to "disabled" in the double, so a second pass through the same decision would be
// LeaveAlone and a write counter would read one for two undos. The undo's own log line is the
// event that ran; `systemProxyUndoFailed` is the same event when the write itself fails.
//
// The rounds are main-core exits, the road the crash-loop case above already walks: an auxiliary
// exit only ever announces, it never undoes, so it cannot tell one announcement from two.
// `restartAfterStop` is kept off for the same reason it is off there -- a pending restart sends the
// exit down the stop branch, which is a different branch than the budget's.
void ProxySessionTests::aSpentRestartBudgetOnTheAuxiliaryCoreForgetsOwnershipOnce()
{
    ProxySessionHarness harness;
    // A startup, not an adopted claim: the claim has to arrive the way it does in production
    // (ApplySystemProxy writes the registry and sets it), and both halves below need the state a
    // session that really applied a proxy is in.
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());
    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;
    ProxySession::StartRequest request = harness.launchableRequest();
    request.config.tun().tunModeItem.enableTun = false;

    QSignalSpy activatedSpy(harness.session.get(), &ProxySession::activated);
    harness.session->start(request);

    // Wait for the callbacks rather than for a timer: the claim is set at ApplySystemProxy, which
    // is behind the readiness callback and a probe of the core's local inbound.
    //
    // And wait for Proxying, not merely for the claim. The claim is set one step before the
    // session finishes activating, and this case's subject is the claim six crash exits each undo
    // once -- so a crash round landing in that gap would be counted against a session still on its
    // way up. Reaching Proxying is the moment the startup is over; `activated` is the signal that
    // says so, and a suite that cannot reach it here would leave the count below measuring the
    // startup as well as the exits.
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    QTRY_VERIFY(harness.session->isManagedProxyActive());
    QTRY_COMPARE_WITH_TIMEOUT(static_cast<int>(harness.session->phase()),
        static_cast<int>(ProxySession::Phase::Proxying), 10000);
    QCOMPARE(activatedSpy.count(), 1);

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy undoFailedSpy(harness.session.get(), &ProxySession::systemProxyUndoFailed);

    for (int round = 1; round <= 5; ++round) {
        // A crash exit is the kind the budget counts. Five of them exhaust nothing, and none of
        // them undoes: that is the baseline the sixth is measured against.
        harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, false);
    }

    harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, false);

    // One announcement, one undo. A second announcement is a second undo, and the second undo lands
    // on whatever the first had just decided.
    int undoLines = 0;
    for (const QString& line : logLines(logSpy)) {
        if (line.contains(QStringLiteral("System proxy"))) {
            ++undoLines;
        }
    }
    QCOMPARE(undoLines + undoFailedSpy.count(), 1);
    QVERIFY(!harness.session->isManagedProxyActive());
}

// When the main core burns its restart budget, the session is over -- but the
// TUN sidecar it launched is not part of that exit, so without an explicit
// stop it keeps intercepting traffic for a core that will never come back.
// The sidecar is modelled as live here (running = true) rather than started
// through a full Xray+TUN startup: the exit path under test does not consult
// how the sidecar got there, only that it must be stopped.
void ProxySessionTests::aSpentMainCoreRestartBudgetStopsTheTunSidecar()
{
    ProxySessionHarness harness;
    harness.auxiliaryCore.running = true;
    QSignalSpy stoppedSpy(harness.session.get(), &ProxySession::stopped);
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);

    for (int round = 1; round <= 5; ++round) {
        harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, false);
    }

    QCOMPARE(harness.auxiliaryCore.stopCount, 0);
    QCOMPARE(failedSpy.count(), 0);

    harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, false);

    QCOMPARE(harness.auxiliaryCore.stopCount, 1);
    QVERIFY(!harness.auxiliaryCore.lastImmediate);
    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(stoppedSpy.count(), 0);
}

// The auxiliary core dies while the main core keeps running. Recovery is
// automatic and auxiliary-only now; what this case pins is the synchronous
// half -- the warning is up and says a restart is coming, the session stays
// Proxying, and nothing has failed or stopped. The restart itself is the
// next case.
void ProxySessionTests::auxiliaryCrashWarnsThatTunTrafficIsDown()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
    QSignalSpy stoppedSpy(harness.session.get(), &ProxySession::stopped);

    harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, true);

    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QVERIFY(harness.mainCore.isRunning());
    QVERIFY(!harness.session->serverWarning().isEmpty());
    QVERIFY(harness.session->serverWarning().contains(QStringLiteral("Auxiliary core stopped")));
    QVERIFY(harness.session->serverWarning().contains(
        QStringLiteral("Restarting it automatically")));
    QVERIFY(!findLogLine(logLines(logSpy),
        QStringLiteral("Auxiliary core crash detected")).isEmpty());
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(stoppedSpy.count(), 0);
    QCOMPARE(harness.mainCore.stopCount, 0);
}

void ProxySessionTests::auxiliaryDeathRestartsOnlyTheSidecarAndClearsWarning()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToProxyingWithAuxiliary(harness), "session did not reach Proxying with a sidecar");
    const int mainStarts = harness.mainCore.startCount;

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);

    harness.auxiliaryCore.running = false;
    harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, true);

    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QVERIFY(harness.session->serverWarning().contains(QStringLiteral("Restarting it automatically")));

    // The policy's first backoff is 3 s; the sidecar alone comes back, with
    // the same launch target, and the main core is never restarted.
    QTRY_COMPARE_WITH_TIMEOUT(harness.auxiliaryCore.startCount, 2, 8000);
    QCOMPARE(harness.mainCore.startCount, mainStarts);
    QVERIFY(harness.auxiliaryCore.isRunning());

    harness.auxiliaryCore.triggerStarted(QStringLiteral("sidecar is up"));
    QVERIFY(harness.session->serverWarning().isEmpty());
    QVERIFY(!findLogLine(logLines(logSpy),
        QStringLiteral("Auxiliary core restarted; TUN traffic is back.")).isEmpty());
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
}

// Ordering pin for handleCoreStartFailed: a failed attempt tears down its own sidecar and
// location BEFORE failStartup(), because failStartup emits `failed` synchronously and the
// host's fallback replays a queued switch or starts the in-group auto-switch inside that emit --
// by the time it returns, the next activation has been issued and anything torn down after it
// acts on whatever the session holds then. (Today the replay's sidecar comes up on a worker
// a few events after the emit, so the old order did not actually kill it; this pins the
// teardown where it belongs rather than on that accident.) The failed attempt's sidecar is
// stopped before the emit; the replay's sidecar comes up and is left running.
void ProxySessionTests::aFailedStartTearsDownBeforeTheHostReplaysSoTheNewSidecarSurvives()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToTunSidecarStarted(harness), "the TUN sidecar did not come up");

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    int replays = 0;
    // The host's replay shape: a synchronous start() inside the failed() handler.
    QObject::connect(harness.session.get(), &ProxySession::failed, harness.session.get(),
                     [&harness, &replays](const QString&, const QString&) {
                         if (replays++ > 0) {
                             return;
                         }
                         ProxySession::StartRequest request = harness.launchableRequest();
                         request.config.tun().tunModeItem.enableTun = true;
                         harness.session->start(request);
                     });

    // The main core fails to start. Its sidecar is already up.
    QCOMPARE(harness.auxiliaryCore.startCount, 1);
    harness.mainCore.triggerStartFailed(QStringLiteral("core failed to start"));

    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(replays, 1);
    // The replay's start runs its TUN cleanup on a worker, so the sidecar comes up a few events
    // later; wait for it (startCount 2). Its fake host is then running -- the old order's
    // post-emit stopAuxiliaryCore() reached exactly this sidecar and set it to not running.
    QTRY_COMPARE_WITH_TIMEOUT(harness.auxiliaryCore.startCount, 2, 5000);
    QTest::qWait(50);
    QVERIFY2(harness.auxiliaryCore.running,
             "the replay's TUN sidecar was stopped by the failed attempt's post-emit teardown");

    harness.session->stop(true);
}

void ProxySessionTests::auxiliaryRecoveryBudgetExhaustionEscalates()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToProxyingWithAuxiliary(harness), "session did not reach Proxying with a sidecar");

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
    QSignalSpy recoveryFailedSpy(harness.session.get(), &ProxySession::auxiliaryRecoveryFailed);

    // Six deaths inside the stable-run window spend the budget (five
    // restarts); each replaces the armed retry, so none fires during the loop.
    for (int round = 1; round <= 6; ++round) {
        harness.auxiliaryCore.running = false;
        harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, true);
    }

    // Escalation, not session failure: the main core still proxies, the
    // warning is persistent and asks for intervention, and the sidecar was
    // stopped cleanly.
    QCOMPARE(recoveryFailedSpy.count(), 1);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QVERIFY(harness.mainCore.isRunning());
    QVERIFY(harness.session->serverWarning().contains(
        QStringLiteral("could not be restarted automatically")));
    QVERIFY(harness.auxiliaryCore.stopCount >= 1);
    QVERIFY(!harness.auxiliaryCore.isRunning());
}

void ProxySessionTests::stopDuringAuxiliaryRecoveryCancelsRestart()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToProxyingWithAuxiliary(harness), "session did not reach Proxying with a sidecar");

    harness.auxiliaryCore.running = false;
    harness.session->handleCoreExitedForTest(0, QProcess::CrashExit, false, true);
    QVERIFY(harness.session->serverWarning().contains(QStringLiteral("Restarting it automatically")));

    harness.session->stop(true);

    // Past the 3 s first backoff: the armed retry must not relaunch the
    // sidecar behind the user's stop.
    QTest::qWait(3600);
    QCOMPARE(harness.auxiliaryCore.startCount, 1);
}

void ProxySessionTests::theDeadCoreForgetNeverWritesToADestroyedSession()
{
    auto harness = std::make_unique<ProxySessionHarness>();
    harness->snapshotsWired = true;
    QVERIFY(harness->tempDir.isValid());
    // A capturing connection, not one to the harness: the trigger side is reached from the crash
    // handler on the GUI thread, and a connection to a member that outlives the session is exactly
    // the thing whose absence is being asserted.
    // Both channels: a crash exit now ends at `failed` instead of `stopped` when the budget is
    // spent, and either of them carrying a write after the session is gone is the bug.
    auto rounds = std::make_shared<std::atomic_int>(0);
    QObject::connect(harness->session.get(), &ProxySession::stopped, harness->session.get(),
                     [rounds]() { rounds->fetch_add(1); });
    QObject::connect(harness->session.get(), &ProxySession::failed, harness->session.get(),
                     [rounds](const QString&) { rounds->fetch_add(1); });

    QVERIFY2(driveToProxying(*harness), "session did not reach Proxying");
    QVERIFY(harness->session->isManagedProxyActive());
    QVERIFY(harness->snapshot.valid);

    for (int round = 1; round <= 5; ++round) {
        harness->mainCore.running = false;
        crashOnce(*harness, round == 1);
        QCOMPARE(harness->mainCore.startCount, round + 1);
    }
    harness->mainCore.running = false;
    crashOnce(*harness, false);
    QCOMPARE(rounds->load(), 1);

    // Ownership is read once, here. Every write before it -- the undo's, the branch's, and the
    // orphans the crash cooldown produced -- is what the sanitizer is being asked about.
    QVERIFY(!harness->session->isManagedProxyActive());

    // Destroying the session while a queued activation result may still be in flight is the case
    // the handler prologue has to survive; the processing below is what would expose it.
    harness->session.reset();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    // And the connection above did not resurrect anything: the round count is the handler's, not a
    // count of calls into a dead object.
    QCOMPARE(rounds->load(), 1);
}

// --- The crash-restart budget across attempts ---
//
// The counts used to go back to zero only when a run lasted past the stable threshold. So a
// session that had spent its budget came back from a manual Start with nothing left: the next
// single crash, however early, was the sixth "consecutive" one and auto-restart was disabled
// again. A start the user asked for is a fresh attempt and earns the budget back; the restart
// timer's own continuation is the one start that must not reset it.

// Spends the budget the way the real loop does: the first start through start(), every later
// round the way the restart timer does it, six exits, the sixth one ending the session.
void spendCrashRestartBudget(ProxySessionHarness& harness)
{
    for (int round = 1; round <= 6; ++round) {
        harness.mainCore.running = false;
        crashOnce(harness, round == 1);
    }
}

bool findRestartAttemptLine(const QSignalSpy& logSpy, int attempt)
{
    return !findLogLine(logLines(logSpy),
                        QStringLiteral("(attempt %1/5)").arg(attempt))
                .isEmpty();
}

void ProxySessionTests::aManualStartAfterASpentBudgetEarnsTheBudgetBack()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");
    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));

    spendCrashRestartBudget(harness);
    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(!findLogLine(logLines(logSpy), QStringLiteral("Auto-restart disabled after 6 consecutive failures."))
                .isEmpty());

    // The user clicks Start. The session is Stopped now, so this is the public entry, and the
    // next crash is the new attempt's first -- not the previous attempt's seventh.
    harness.mainCore.running = false;
    logSpy.clear();
    crashOnce(harness, /*firstRound=*/true);

    QVERIFY2(findRestartAttemptLine(logSpy, 1),
             "the first crash after a manual Start was not attempt 1/5");
    QVERIFY2(findLogLine(logLines(logSpy), QStringLiteral("(attempt 7/5)")).isEmpty(),
             "the restart attempt counter was not reset by the manual Start");
    QVERIFY2(findLogLine(logLines(logSpy), QStringLiteral("Auto-restart disabled")).isEmpty(),
             "a single crash after a manual Start disabled auto-restart");
    QCOMPARE(failedSpy.count(), 1);
}

void ProxySessionTests::theRestartTimersContinuationKeepsTheBudgetItIsSpending()
{
    ProxySessionHarness harness;
    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");
    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));

    spendCrashRestartBudget(harness);
    QCOMPARE(failedSpy.count(), 1);

    // The restart timer's own start (the continuation, with the budget kept): the counts are
    // still spent, so one more crash is the seventh and the session fails again. This is the
    // branch that must NOT reset -- a reset here would make the crash loop unbounded.
    harness.mainCore.running = false;
    logSpy.clear();
    harness.session->startInternalForTest(false, false, false, /*crashRestartContinuation=*/true);
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    harness.mainCore.running = false;
    QTest::qWait(20);
    harness.mainCore.triggerExited(false);

    QVERIFY2(!findRestartAttemptLine(logSpy, 1),
             "the restart timer's continuation reset the budget");
    QVERIFY2(!findLogLine(logLines(logSpy), QStringLiteral("Auto-restart disabled")).isEmpty(),
             "a continuation start after a spent budget did not disable auto-restart");
    QCOMPARE(failedSpy.count(), 2);
}

void ProxySessionTests::healthWatchWarnsAfterTwoConsecutiveFailedProbes()
{
    ProxySessionHarness harness;
    auto script = std::make_shared<ScriptedAvailability>();
    script->failuresRemaining = kScriptAlwaysFails;
    harness.session->setAvailabilityCheck(makeScriptedCheck(script), 10);

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");

    QTRY_VERIFY_WITH_TIMEOUT(!harness.session->serverWarning().isEmpty(), 5000);

    // The warning has to name the node and carry the probe's own reason, so a user can tell a dead
    // node from a dead local inbound without opening a log.
    QVERIFY(harness.session->serverWarning().contains(
        QStringLiteral("consecutive health checks failed")));
    QVERIFY(harness.session->serverWarning().contains(QStringLiteral("Availability check")));

    // Two failures are needed, so a single probe must not have been enough.
    QVERIFY2(
        script->calls.load() >= 2,
        qPrintable(QStringLiteral("only %1 probe(s) ran").arg(script->calls.load())));
}

void ProxySessionTests::healthWatchToleratesASingleFailedProbe()
{
    ProxySessionHarness harness;
    auto script = std::make_shared<ScriptedAvailability>();
    script->failuresRemaining = 1; // one blip, then healthy
    harness.session->setAvailabilityCheck(makeScriptedCheck(script), 50);

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");

    // Long enough for several probes: the first fails, the rest succeed, and the warning must never
    // appear. The core re-dials the node per connection, so a single missed probe is ordinary
    // jitter that heals itself; warning on it would only train the user to ignore the status bar.
    QTest::qWait(700);

    QVERIFY2(
        script->calls.load() >= 3,
        qPrintable(QStringLiteral("only %1 probe(s) ran").arg(script->calls.load())));
    QVERIFY(harness.session->serverWarning().isEmpty());
}

void ProxySessionTests::healthWatchClearsTheWarningWhenTheNodeAnswersAgain()
{
    ProxySessionHarness harness;
    auto script = std::make_shared<ScriptedAvailability>();
    script->failuresRemaining = kScriptAlwaysFails;
    harness.session->setAvailabilityCheck(makeScriptedCheck(script), 10);

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");
    QTRY_VERIFY_WITH_TIMEOUT(!harness.session->serverWarning().isEmpty(), 5000);

    script->failuresRemaining = 0; // the node answers again

    QTRY_VERIFY_WITH_TIMEOUT(harness.session->serverWarning().isEmpty(), 5000);
}

void ProxySessionTests::healthWatchDoesNotRunWithoutAnInjectedCheck()
{
    // Without an injected check no watch arms at all: a host that does not supply the probe
    // gets no health watch, and no warning can be raised from one.
    ProxySessionHarness harness;

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");

    QTest::qWait(300);

    QVERIFY(harness.session->serverWarning().isEmpty());
}

void ProxySessionTests::healthWatchStopsWhenTheSessionStops()
{
    ProxySessionHarness harness;
    auto script = std::make_shared<ScriptedAvailability>();
    script->failuresRemaining = kScriptAlwaysFails;
    harness.session->setAvailabilityCheck(makeScriptedCheck(script), 10);

    QVERIFY2(driveToProxying(harness), "session did not reach Proxying");
    QTRY_VERIFY_WITH_TIMEOUT(!harness.session->serverWarning().isEmpty(), 5000);

    harness.session->stop(true);

    // Let a probe that was already in flight land before taking the baseline, otherwise its
    // increment would be mistaken for the watch continuing to run.
    QTest::qWait(200);
    const int settled = script->calls.load();
    QTest::qWait(400);

    QCOMPARE(script->calls.load(), settled);
    // Stopping clears the warning along with the rest of the server state, so a stopped session
    // never shows a stale "node unavailable".
    QVERIFY(harness.session->serverWarning().isEmpty());
}

// --- Host ordering: one failure, one fallback ---------------------------------------------------
//
// The session plus the two host pieces that answer its failures: the real
// DefaultServerSwitchCoordinator (where a switch asked for during an activation is queued and
// replayed) and the host's failure wiring. The fallbacks themselves are counters: the in-group
// auto-switch counts only when it would act (the real AutoSwitchCoordinator bails out while the
// proxy is occupied), the leave-group offer counts when its dialog would open.
namespace {

struct HostHarness final
{
    explicit HostHarness()
    {
        session.coreInfo.type = CoreType::SingBox;
        session.coreInfo.program = session.tempDir.filePath(QStringLiteral("sing-box.exe"));
        session.activeServer = session.launchableServer();
        session.currentServerIndexId = session.activeServer->indexId;
        hostConfig = session.launchableRequest().config;

        DefaultServerSwitchCoordinator::Callbacks callbacks;
        callbacks.currentIndexId = [this]() { return session.currentServerIndexId; };
        callbacks.isCoreRunning = [this]() { return session.session->isCoreRunning(); };
        callbacks.isTunEnabled = []() { return false; };
        callbacks.isActivationInProgress = [this]() { return session.session->isActivationInProgress(); };
        callbacks.isShuttingDown = []() { return false; };
        callbacks.setDefaultServer = [this](const QString& indexId) {
            hostConfig.ui().activeLocationGroupId.clear();
            session.currentServerIndexId = indexId;
            if (indexId == QLatin1String("missing")) {
                // A node that no longer resolves: the replayed start fails synchronously with an
                // ordinary (not target-spent) failure.
                session.activeServer.reset();
            } else {
                VmessItem server = session.launchableServer();
                server.indexId = indexId;
                session.activeServer = server;
            }
            return OperationResult::ok(QStringLiteral("default server set"));
        };
        callbacks.activeLocationGroupId = [this]() { return hostConfig.ui().activeLocationGroupId; };
        callbacks.setActiveLocationGroup = [this](const QString& locationId) {
            hostConfig.ui().activeLocationGroupId = locationId.trimmed();
            return OperationResult::ok(QStringLiteral("group target set"));
        };
        callbacks.restartCoreIfRunning = [this](const QString&, bool) {
            session.session->restartIfRunning(request());
        };
        callbacks.enableSystemProxy = [this](bool) { session.session->start(request()); };
        callbacks.switchRunningCoreToServer = [this](const QString& indexId, bool enableTun) {
            session.session->switchServer(indexId, enableTun, false);
        };
        switcher = std::make_unique<DefaultServerSwitchCoordinator>(std::move(callbacks));
        wireHostFailureHandling();
        QObject::connect(session.session.get(), &ProxySession::activated, session.session.get(), [this]() {
            switcher->resumePendingActivationSwitch();
        });
    }

    ProxySession::StartRequest request() const
    {
        ProxySession::StartRequest startRequest = session.launchableRequest();
        startRequest.config.ui().activeLocationGroupId = hostConfig.ui().activeLocationGroupId;
        return startRequest;
    }

    bool proxyOccupied() const
    {
        return session.session->isActive() || session.session->isActivationInProgress();
    }

    void autoSwitchWithinGroup()
    {
        if (!proxyOccupied()) {
            ++autoSwitchCount;
        }
    }

    void wireHostFailureHandling();

    int fallbackCount() const
    {
        return autoSwitchCount + offerCount;
    }

    ProxySessionHarness session;
    Config hostConfig;
    std::unique_ptr<DefaultServerSwitchCoordinator> switcher;
    std::unique_ptr<SessionFailureFallbackCoordinator> fallback;
    int autoSwitchCount = 0;
    int offerCount = 0;
    QStringList offeredTargets;
    QStringList clearedTargets;
};

} // namespace

// The host's failure wiring, as AppBootstrapMainWindowWiring has it: failed() goes to the one
// fallback decision, whose callbacks are the switch coordinator's replay, the target spend, the
// (queued) offer and the auto-switch.
void HostHarness::wireHostFailureHandling()
{
    SessionFailureFallbackCoordinator::Callbacks callbacks;
    callbacks.replayQueuedSwitch = [this]() { return switcher->resumePendingActivationSwitch(); };
    callbacks.spendGroupTarget = [this](const QString& locationId) {
        if (hostConfig.ui().activeLocationGroupId.trimmed().compare(locationId, Qt::CaseInsensitive) == 0) {
            hostConfig.ui().activeLocationGroupId.clear();
            clearedTargets.append(locationId);
        }
    };
    callbacks.offerLeaveGroupMode = [this](const QString& locationId, const QString&) {
        ++offerCount;
        offeredTargets.append(locationId);
    };
    callbacks.proxyOccupied = [this]() { return proxyOccupied(); };
    callbacks.isShuttingDown = []() { return false; };
    callbacks.autoSwitchWithinGroup = [this]() { autoSwitchWithinGroup(); };
    fallback = std::make_unique<SessionFailureFallbackCoordinator>(std::move(callbacks));
    QObject::connect(session.session.get(), &ProxySession::failed, session.session.get(),
        [this](const QString& reason, const QString& spentGroupTargetId) {
            fallback->handleSessionFailure(reason, spentGroupTargetId);
        });
}

// A state file written before OTHER stopped being a group still names it as the activation
// target. OTHER is never a group: whatever the case of the persisted id, the session activates
// the current node on its own, never an auto-select group over every unlisted country.
void ProxySessionTests::groupStartOnALegacyOtherTargetActivatesTheCurrentNode()
{
    for (const QString& legacyTarget : {QStringLiteral("OTHER"), QStringLiteral("other"), QStringLiteral(" Other ")}) {
        ProxySessionHarness harness;
        QVERIFY(harness.tempDir.isValid());
        harness.coreInfo.type = CoreType::SingBox;
        harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
        harness.activeServer = harness.launchableServer();
        harness.currentServerIndexId = harness.activeServer->indexId;
        VmessItem unlisted = harness.launchableServer();
        unlisted.indexId = QStringLiteral("fr-1");
        unlisted.address = QStringLiteral("fr.example.com");
        harness.groupServers = {*harness.activeServer, unlisted};

        ProxySession::StartRequest request = harness.launchableRequest();
        request.config.ui().activeLocationGroupId = legacyTarget;

        QSignalSpy failedSpy(harness.session.get(), &ProxySession::failed);
        harness.session->start(request);

        QVERIFY2(failedSpy.isEmpty(), qPrintable(legacyTarget));
        QCOMPARE(harness.mainCore.startCount, 1);
        QVERIFY2(harness.session->currentGroupLocationId().isEmpty(), qPrintable(legacyTarget));

        QFile runtimeConfig(harness.tempDir.filePath(QStringLiteral("runtime.json")));
        QVERIFY(runtimeConfig.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(runtimeConfig.readAll()).object();
        runtimeConfig.close();
        for (const QJsonValue& value : root.value(QStringLiteral("outbounds")).toArray()) {
            QVERIFY2(value.toObject().value(QStringLiteral("type")).toString() != QStringLiteral("urltest"),
                qPrintable(legacyTarget));
        }
        harness.session->stop(true);
    }
}

// Direct start of a spent target: the leave-group offer is the one answer.
void ProxySessionTests::hostSpentTargetOnADirectStartOffersOnlyLeavingGroupMode()
{
    HostHarness host;
    QVERIFY(host.session.tempDir.isValid());

    host.switcher->activateLocationGroup(QStringLiteral("US"));
    QTest::qWait(100);

    QCOMPARE(host.autoSwitchCount, 0);
    QCOMPARE(host.offerCount, 1);
    QCOMPARE(host.offeredTargets, QStringList({QStringLiteral("US")}));
    QVERIFY(host.hostConfig.ui().activeLocationGroupId.isEmpty());
}

// The reported ordering: a group switch asked for while another activation runs is queued; the
// running activation then fails, the host replays the queued switch, and that start fails
// synchronously because its target is spent. The user's queued choice superseded the first
// failure, so only the replay's own failure may be answered -- by the leave-group offer, never
// also by an in-group auto-switch for the failure the replay replaced.
void ProxySessionTests::hostQueuedGroupSwitchFailingSynchronouslyHasOneFallback()
{
    HostHarness host;
    QVERIFY(host.session.tempDir.isValid());

    host.session.session->start(host.request());
    QVERIFY(host.session.session->isActivationInProgress());
    host.switcher->activateLocationGroup(QStringLiteral("US"));
    QVERIFY2(host.hostConfig.ui().activeLocationGroupId.isEmpty(), "the switch must be queued, not applied");

    host.session.mainCore.triggerStartFailed();
    QTest::qWait(100);

    QCOMPARE(host.autoSwitchCount, 0);
    QCOMPARE(host.offerCount, 1);
    QCOMPARE(host.offeredTargets, QStringList({QStringLiteral("US")}));
    QVERIFY(host.hostConfig.ui().activeLocationGroupId.isEmpty());
}

// Same ordering with an ordinary failure: the queued node switch replays and fails synchronously
// (the node no longer resolves). Its failure gets the in-group auto-switch; the failure it
// replaced gets nothing.
void ProxySessionTests::hostQueuedNodeSwitchFailingSynchronouslyHasOneFallback()
{
    HostHarness host;
    QVERIFY(host.session.tempDir.isValid());

    host.session.session->start(host.request());
    QVERIFY(host.session.session->isActivationInProgress());
    host.switcher->setDefaultServer(QStringLiteral("missing"));
    QCOMPARE(host.session.currentServerIndexId, QStringLiteral("server-1"));

    host.session.mainCore.triggerStartFailed();
    QTest::qWait(100);

    QCOMPARE(host.offerCount, 0);
    QCOMPARE(host.autoSwitchCount, 1);
}

// An asynchronous failure of a group session whose target is fine (the core died on the way
// up): the whole-group fallback is the app-level auto-switch, and no leave-group offer is made.
void ProxySessionTests::hostAsyncGroupFailureAutoSwitchesOnly()
{
    HostHarness host;
    QVERIFY(host.session.tempDir.isValid());
    host.session.groupServers = {*host.session.activeServer};
    host.hostConfig.ui().activeLocationGroupId = QStringLiteral("US");

    host.session.session->start(host.request());
    QVERIFY(host.session.session->isActivationInProgress());
    host.session.mainCore.triggerStartFailed();
    QTest::qWait(100);

    QCOMPARE(host.offerCount, 0);
    QCOMPARE(host.autoSwitchCount, 1);
    QCOMPARE(host.hostConfig.ui().activeLocationGroupId, QStringLiteral("US"));
}

// A running single-node session switched to a spent group restarts the core; the restarted start
// fails synchronously on the target. One answer: the offer.
void ProxySessionTests::hostRestartIntoASpentTargetOffersOnlyLeavingGroupMode()
{
    HostHarness host;
    QVERIFY(driveToProxying(host.session));
    host.session.mainCore.emitExitOnStop = true;

    host.switcher->activateLocationGroup(QStringLiteral("US"));
    QTRY_COMPARE_WITH_TIMEOUT(host.fallbackCount(), 1, 3000);
    QTest::qWait(150);

    QCOMPARE(host.autoSwitchCount, 0);
    QCOMPARE(host.offerCount, 1);
    QVERIFY(host.hostConfig.ui().activeLocationGroupId.isEmpty());
}

// The core config check left the start path: the core validates its own config, and the check was
// a second synchronous core run on the GUI thread per start. With checks enabled a start that
// goes all the way to Proxying must not have run it once.
void ProxySessionTests::aNormalStartDoesNotRunTheCoreConfigCheck()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());
    harness.skipCoreChecksValue = false;
    int checkCount = 0;
    harness.session->setCoreConfigCheck([&checkCount](const CoreInfo&, const QString&) {
        ++checkCount;
        return OperationResult::ok(QStringLiteral("config ok"));
    });

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    harness.session->start(harness.launchableRequest());
    QCOMPARE(harness.mainCore.startCount, 1);
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));

    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(checkCount, 0);

    harness.session->stop(true);
}

// The check is still the diagnostic for a core that dies before it is ready: a rejected config
// fails the startup with the check's own message, and is not fed to the crash-restart loop (the
// same config would be rejected on every restart).
void ProxySessionTests::aCoreThatExitsBeforeReadyWithARejectedConfigFailsTheStartup()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());
    harness.skipCoreChecksValue = false;
    int checkCount = 0;
    QString checkedConfigPath;
    harness.session->setCoreConfigCheck(
        [&checkCount, &checkedConfigPath](const CoreInfo&, const QString& configPath) {
            ++checkCount;
            checkedConfigPath = configPath;
            return OperationResult::fail(QStringLiteral("decode config: unknown field \"bogus\""));
        });

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    harness.session->start(harness.launchableRequest());
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::StartCoreProcess));
    QCOMPARE(checkCount, 0);

    // The core rejects its config and exits on its own, before it ever reported started.
    harness.mainCore.running = false;
    harness.mainCore.triggerExited(false);

    QCOMPARE(checkCount, 1);
    QCOMPARE(checkedConfigPath, harness.tempDir.filePath(QStringLiteral("runtime.json")));
    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(failedSpy.at(0).at(0).toString().contains(QStringLiteral("bogus")));
    QCOMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Stopped));
    // No crash restart was scheduled for it.
    QVERIFY2(findLogLine(logLines(logSpy), QStringLiteral("Restarting")).isEmpty(),
        qPrintable(logLines(logSpy).join(QStringLiteral("\n"))));
    QCOMPARE(harness.mainCore.startCount, 1);
}

// A config the check accepts says the exit was something else, so it is handled exactly as before
// the diagnostic existed: the crash-restart policy takes it.
void ProxySessionTests::aCoreThatExitsBeforeReadyWithAValidConfigIsRestartedAsBefore()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());
    harness.skipCoreChecksValue = false;
    int checkCount = 0;
    harness.session->setCoreConfigCheck([&checkCount](const CoreInfo&, const QString&) {
        ++checkCount;
        return OperationResult::ok(QStringLiteral("config ok"));
    });

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy failedSpy(harness.session.get(), SIGNAL(failed(QString,QString)));
    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    harness.session->start(harness.launchableRequest());

    harness.mainCore.running = false;
    harness.mainCore.triggerExited(false);

    QCOMPARE(checkCount, 1);
    QCOMPARE(failedSpy.count(), 0);
    QVERIFY2(!findLogLine(logLines(logSpy), QStringLiteral("Restarting")).isEmpty(),
        qPrintable(logLines(logSpy).join(QStringLiteral("\n"))));

    harness.session->stop(true);
}

// Once the session is up the core has carried traffic on that config; a later exit is a crash,
// not a config problem, and must not pay for a check run.
void ProxySessionTests::anExitAfterTheSessionIsUpDoesNotRunTheConfigCheck()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());
    harness.skipCoreChecksValue = false;
    int checkCount = 0;
    harness.session->setCoreConfigCheck([&checkCount](const CoreInfo&, const QString&) {
        ++checkCount;
        return OperationResult::fail(QStringLiteral("must not be consulted"));
    });

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));

    harness.mainCore.running = false;
    harness.mainCore.triggerExited(false, QProcess::CrashExit);
    QCOMPARE(checkCount, 0);

    harness.session->stop(true);
}

// One `activation-timing` line per activation, carrying the activation id and the cumulative time
// each stage was reached, ending at proxying.
void ProxySessionTests::theActivationTimingLineReachesTheLog()
{
    ProxySessionHarness harness;
    QVERIFY(harness.tempDir.isValid());
    QVERIFY(harness.proxyServer.listen());

    harness.coreInfo.type = CoreType::SingBox;
    harness.coreInfo.program = harness.tempDir.filePath(QStringLiteral("sing-box.exe"));
    harness.activeServer = harness.launchableServer();
    harness.currentServerIndexId = harness.activeServer->indexId;

    QSignalSpy logSpy(harness.session.get(), SIGNAL(logMessage(QString)));
    harness.session->start(harness.launchableRequest());
    harness.mainCore.triggerStarted(QStringLiteral("core is up"));
    QTRY_COMPARE(static_cast<int>(harness.session->phase()), static_cast<int>(ProxySession::Phase::Proxying));

    const QStringList lines = logLines(logSpy);
    QStringList timingLines;
    for (const QString& line : lines) {
        if (line.startsWith(QStringLiteral("activation-timing"))) {
            timingLines << line;
        }
    }
    QCOMPARE(timingLines.size(), 1);
    const QString timing = timingLines.constFirst();
    QVERIFY2(timing.contains(QStringLiteral("id=") + harness.session->activationId()), qPrintable(timing));
    for (const char* stage : {"environment-cleanup=+", "write-core-config=+", "start-core-process=+",
             "core-process-started=+", "core-listening=+", "apply-system-proxy=+", "proxying=+", "total="}) {
        QVERIFY2(timing.contains(QLatin1String(stage)), qPrintable(timing));
    }

    // A stop after Proxying is not part of the activation and writes no second line.
    harness.session->stop(true);
    int after = 0;
    for (const QString& line : logLines(logSpy)) {
        after += line.startsWith(QStringLiteral("activation-timing")) ? 1 : 0;
    }
    QCOMPARE(after, 1);
}

void ProxySessionTests::checklistClearGiveUpsReachTheLogOnce()
{
    // A checklist left up by a superseded timer or a departed session used to
    // be silent, which is what made a finished start read as a hung one. Each
    // abandoned clear now names itself exactly once.
    QStringList diagnostics;
    CoreStartupChecklist checklist(this, [](const QStringList&) {}, []() {});
    checklist.setDiagnosticCallback([&diagnostics](const QString& message) {
        diagnostics.append(message);
    });
    checklist.prepare(false, true);

    // Superseded: the first timer's generation is stale when it fires.
    checklist.clearAfterStableRun(0, []() { return true; });
    checklist.clearAfterStableRun(0, []() { return false; });
    QTRY_COMPARE(diagnostics.size(), 2);
    QVERIFY(diagnostics.at(0).contains(QStringLiteral("newer activation superseded")));
    QVERIFY(diagnostics.at(1).contains(QStringLiteral("no longer proxying")));

    // The timers have fired; nothing repeats.
    QTest::qWait(20);
    QCOMPARE(diagnostics.size(), 2);
}

QTEST_MAIN(ProxySessionTests)

#include "ProxySessionTests.moc"
