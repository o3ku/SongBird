#include "appcore/ProxySession.h"

#include "appcore/LocationGroupLaunch.h"

#include <utility>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRandomGenerator>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>

#include "appcore/CoreListenReadiness.h"
#include "appcore/OutboundLivenessProbeService.h"
#include "appcore/OutboundLocationProbeService.h"
#include "appcore/StartupResourceBroker.h"
#include "common/ServerDisplayName.h"
#include "appcore/TunSettingsApplyDecision.h"
#include "appcore/TunRuntimeState.h"
#include "common/AppPaths.h"
#include "common/BackgroundThreadLaunch.h"
#include "common/LocalInboundPorts.h"
#include "common/LocalPortConflictCheck.h"
#include "common/SingBoxPaths.h"
#include "common/ThreadShutdown.h"
#include "runtime/ClientConfigWriter.h"
#include "runtime/CoreConfigPreflight.h"
#include "runtime/TunCompatCoreRequirement.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/ICoreBackend.h"
#include "services/CoreUpdateService.h"

namespace {

// How long the startup checklist stays up after a successful activation. Long enough to read
// the last green line (the checklist's own 650 ms minimum display already keeps a fast start
// from flashing), short enough that the overlay does not hold the window for seconds after the
// proxy already works.
constexpr int CoreStartupCompletionOverlayDelayMs = 600;

// The correlation handle as a log field. "-" rather than an empty value so the field is always
// present and a grep for "id=" does not silently skip the lines written before the first activation.
QString activationTag(const QString& activationId)
{
    return QStringLiteral("id=%1").arg(activationId.isEmpty() ? QStringLiteral("-") : activationId);
}

// The machine half of a gate log line: key=value, so the line stays greppable and its fields can be
// read without a parser. Assembled from parts rather than written as one template, because a single
// template reading "id=%1 port=%2 ..." is a prose literal that the localization scan would report.
QString outboundGateFacts(const QString& activationId, int port, int hosts, qint64 elapsedMs)
{
    QStringList parts;
    parts << activationTag(activationId);
    // A field the caller has no value for is left out rather than written as a zero, so a skipped
    // check does not read as one that tried nothing in no time.
    if (port > 0) {
        parts << QStringLiteral("port=%1").arg(port);
    }
    if (hosts > 0) {
        parts << QStringLiteral("hosts=%1").arg(hosts);
    }
    if (elapsedMs >= 0) {
        parts << QStringLiteral("elapsed=%1ms").arg(elapsedMs);
    }
    return parts.join(QStringLiteral(" "));
}

// The DNS the core was actually started with. A "the gate failed because of DNS" report cannot be
// argued either way without this line: the config path the Activating line already carries says
// nothing about which resolvers ended up in effect, and the core's own resolver errors are the only
// other place they appear -- interleaved with everything else it logs.
QString describeEffectiveDns(const DnsConfigState& dns)
{
    QStringList parts;
    parts << QStringLiteral("directDns=%1").arg(dns.directDns);
    parts << QStringLiteral("remoteDns=%1").arg(dns.remoteDns);
    parts << QStringLiteral("proxyServerDns=%1").arg(
        dns.proxyServerDns.trimmed().isEmpty() ? QStringLiteral("(unset)") : dns.proxyServerDns);
    parts << QStringLiteral("fakeIp=%1").arg(dns.fakeIp ? QStringLiteral("on") : QStringLiteral("off"));
    return parts.join(QStringLiteral(" "));
}

QStringList missingSingBoxRuleSetTagsFor(const QString& configPath)
{
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return {};
    }

    const QJsonArray ruleSets = document.object()
                                    .value(QStringLiteral("route"))
                                    .toObject()
                                    .value(QStringLiteral("rule_set"))
                                    .toArray();
    QStringList missingTags;
    QSet<QString> seenTags;
    const QString ruleSetDirectory = QDir(AppPaths::applicationDirectory()).filePath(SingBoxPaths::ruleSetDirectoryName());
    for (const QJsonValue& value : ruleSets) {
        const QJsonObject ruleSet = value.toObject();
        if (ruleSet.value(QStringLiteral("type")).toString() != QStringLiteral("remote")) {
            continue;
        }
        const QString tag = ruleSet.value(QStringLiteral("tag")).toString().trimmed().toLower();
        // An invalid tag is never queued for download and never turned into
        // a path to probe: it names no rule-set file (see
        // SingBoxPaths::isValidRuleSetTag).
        if (!SingBoxPaths::isValidRuleSetTag(tag) || seenTags.contains(tag)) {
            continue;
        }
        seenTags.insert(tag);
        const QString filename = QStringLiteral("%1.srs").arg(tag);
        const QFileInfo localRuleSet(QDir(ruleSetDirectory).filePath(filename));
        if (!localRuleSet.exists() || !localRuleSet.isFile() || localRuleSet.size() <= 0) {
            missingTags.append(tag);
        }
    }
    return missingTags;
}

// combineOperationResults and normalizedUniqueTags moved to StartupResourceBroker.cpp's
// anonymous namespace: only the download-and-resume paths used them.

// The activation-timing key for each phase. Machine tokens, not prose: they only appear in the
// `activation-timing` log line.
QString activationStageName(ProxySession::Phase phase)
{
    switch (phase) {
    case ProxySession::Phase::Stopped:
        return QStringLiteral("stopped");
    case ProxySession::Phase::EnvironmentCleanup:
        return QStringLiteral("environment-cleanup");
    case ProxySession::Phase::ValidateCoreApplication:
        return QStringLiteral("validate-core-application");
    case ProxySession::Phase::ValidateCoreConfig:
        return QStringLiteral("write-core-config");
    case ProxySession::Phase::ValidateRuntimeResources:
        return QStringLiteral("validate-runtime-resources");
    case ProxySession::Phase::StartTunRuntime:
        return QStringLiteral("start-tun-runtime");
    case ProxySession::Phase::StartCoreProcess:
        return QStringLiteral("start-core-process");
    case ProxySession::Phase::CheckOutboundConnection:
        return QStringLiteral("core-listening");
    case ProxySession::Phase::ApplySystemProxy:
        return QStringLiteral("apply-system-proxy");
    case ProxySession::Phase::Proxying:
        return QStringLiteral("proxying");
    case ProxySession::Phase::Stopping:
        return QStringLiteral("stopping");
    }
    return QStringLiteral("unknown");
}

// The phases in which a core that exits on its own may have rejected its config: it was started
// by this activation and has not carried traffic yet.
bool isCoreConfigDiagnosablePhase(ProxySession::Phase phase)
{
    return phase == ProxySession::Phase::StartTunRuntime
        || phase == ProxySession::Phase::StartCoreProcess
        || phase == ProxySession::Phase::CheckOutboundConnection;
}

QString tunAdminRequiredStartMessage()
{
    return QCoreApplication::translate(
        "ProxySession",
        "TUN mode requires administrator privileges on Windows. Run SongBird as administrator before starting the core.");
}

// The role names in the port-conflict message. Separate translate() calls, one literal each:
// the localization scan only recognises single-literal calls, so the roles cannot be folded
// into the message template as concatenated fragments.
QString localInboundPortRoleName(LocalPortConflictCheck::Role role)
{
    switch (role) {
    case LocalPortConflictCheck::Role::Socks:
        return QCoreApplication::translate("ProxySession", "SOCKS inbound");
    case LocalPortConflictCheck::Role::Http:
        return QCoreApplication::translate("ProxySession", "HTTP inbound");
    case LocalPortConflictCheck::Role::LocationProbe:
        return QCoreApplication::translate("ProxySession", "location probe");
    }
    return {};
}

QString localInboundPortConflictMessage(const LocalPortConflictCheck::Port& occupied)
{
    return QCoreApplication::translate("ProxySession", "Local port %1 (%2) is already in use by another program. Change the local port in Settings or stop the program using it, then try again.")
        .arg(occupied.port)
        .arg(localInboundPortRoleName(occupied.role));
}

} // namespace

ProxySession::ProxySession(Dependencies deps, QObject* parent)
    : QObject(parent)
    , deps_(deps)
    , checklist_(
          this,
          [this](const QStringList& items) { emit checklistUpdated(items); },
          [this]() { emit checklistCleared(); })
{
    checklist_.setDiagnosticCallback([this](const QString& message) {
        emit logMessage(message + QStringLiteral(" | ") + activationTag(activationId_));
    });

    // The health watch is a satellite object, not inline state: it owns its timers and its
    // policy, and its only outputs come back through these two signals. It is a QObject
    // child of this session, so it is destroyed with it and never outlives a teardown path.
    //
    // The sentences and probes it cannot reach are handed over as providers: the .ts holds
    // every sentence under the "ProxySession" context, and the split must not orphan them.
    ProxyHealthWatchdog::SessionStrings sessionStrings;
    sessionStrings.activationTag = [this]() { return activationTag(activationId_); };
    sessionStrings.probeConfig = [this]() { return currentRequest_.config; };
    sessionStrings.fallbackDirectProbe = [this](int timeoutMs) {
        return deps_.livenessProbe.probeDirect(timeoutMs).reachable;
    };
    sessionStrings.recheckStillUnavailableSentence = [this]() {
        return tr("Direct connectivity is still unavailable; keeping the outbound warning.")
            + QStringLiteral(" | ") + activationTag(activationId_);
    };
    sessionStrings.recheckAvailableAgainSentence = [this]() {
        return tr("Direct connectivity is available again; the outbound warning no longer applies.")
            + QStringLiteral(" | ") + activationTag(activationId_);
    };
    sessionStrings.isShuttingDown = [this]() { return shuttingDown_.load(); };
    healthWatch_ = new ProxyHealthWatchdog(
        lifetimeGuard_,
        std::move(sessionStrings),
        this);
    QObject::connect(healthWatch_, &ProxyHealthWatchdog::warningChanged, this, [this](const QString& warning) {
        setServerWarning(warning);
    });
    QObject::connect(healthWatch_, &ProxyHealthWatchdog::waivedWarningRetracted, this, [this]() {
        // Only the waived sentence goes. If the watch's own node warning has replaced it on the
        // status bar since, that one is still true and stays -- and the watch's policy still
        // counts it as shown, so it would never have warned again had this wiped it.
        if (currentServerWarning_ == waivedOutboundWarning_) {
            setServerWarning(QString());
        }
        waivedOutboundWarning_.clear();
        emit statusSyncRequested();
    });
    QObject::connect(healthWatch_, &ProxyHealthWatchdog::logMessage, this, [this](const QString& message) {
        emit logMessage(message);
    });

    // The download-and-resume satellite, same construction shape as the health watch above.
    // Every sentence it emits comes back here as a provider so the tr() calls and the .ts's
    // "ProxySession" context stay together; every phase write it needs goes through the
    // setPhase hook so this class stays the single writer of the phase machine; and the resume
    // it hands back is startInternal(skipTunCleanup, /*environmentAlreadyChecked=*/true,
    // showStartupOverlay) -- the same single entry every other resume path uses.
    StartupResourceBroker::SessionStrings brokerStrings;
    brokerStrings.coreDataDirectoryEmptySentence = [this]() {
        return tr("Core data directory is empty.");
    };
    brokerStrings.geoDownloadStartSentence = [this](const QString& nativeDirectory) {
        return tr("Missing geo database files detected. Downloading to %1.").arg(nativeDirectory);
    };
    brokerStrings.geoCanceledSentence = [this]() {
        return tr("Proxy startup was canceled while Geo files were updating.");
    };
    brokerStrings.geoCompletedButCanceledSentence = [this]() {
        return tr("Geo files were updated, but proxy startup was canceled.");
    };
    brokerStrings.ruleSetDownloadStartSentence = [this](int count, const QString& nativeDirectory, bool offlineInstall) {
        if (offlineInstall) {
            // The rule-set directory is the offline bundle's mark: it ships every file the
            // profiles use, so a missing one is an incomplete unpack (or a file lost since), and
            // the plain "downloading" line sent users staring at a 180-second wait that ended in
            // "source unreachable" on the machine that is offline because it uses the bundle.
            // The download still runs below: with a network it is the way out.
            return tr("The offline bundle is incomplete: %1 sing-box rule set file(s) are missing from %2. Unpack the offline bundle again, or go online and they will be downloaded now.")
                .arg(count)
                .arg(nativeDirectory);
        }
        return tr("Missing sing-box rule sets detected. Downloading %1 file(s) to %2.")
            .arg(count)
            .arg(nativeDirectory);
    };
    brokerStrings.ruleSetCanceledSentence = [this]() {
        return tr("Proxy startup was canceled while sing-box rule sets were updating.");
    };
    brokerStrings.ruleSetCompletedButCanceledSentence = [this]() {
        return tr("sing-box rule sets were updated, but proxy startup was canceled.");
    };
    brokerStrings.offlineBundleIncompleteSentence = [this]() {
        return tr("The offline bundle is incomplete: the rule-set files it ships are missing. Unpack it again.");
    };
    brokerStrings.coreDownloadStartSentence = [this](const QString& coreName, const QString& nativeDirectory) {
        return tr("Missing %1 core detected. Downloading to %2.").arg(coreName, nativeDirectory);
    };
    brokerStrings.backgroundTaskBusySentence = [this]() {
        return tr("Another background task is already running.");
    };
    brokerStrings.coreDownloadBusyFailSentence = [this](const QString& coreName) {
        return tr("Cannot download %1 while another background task is running.").arg(coreName);
    };
    brokerStrings.coreCanceledSentence = [this]() {
        return tr("Proxy startup was canceled while the core was downloading.");
    };
    brokerStrings.coreCompletedButCanceledSentence = [this]() {
        return tr("The core was downloaded, but proxy startup was canceled.");
    };

    StartupResourceBroker::SessionHooks brokerHooks;
    brokerHooks.setPhase = [this](Phase phase) { setPhase(phase); };
    brokerHooks.setCheckpointStatus =
        [this](CoreStartupCheckpointStatus status, const QString& step, const QString& detail) {
            setCheckpointStatus(status, step, detail);
        };
    brokerHooks.keepChecklistForUserDismissal =
        [this](const QString& step, const QString& detail) {
            keepChecklistForUserDismissal(step, detail);
        };
    brokerHooks.cancelActivation = [this]() { cancelActivation(); };
    brokerHooks.failStartup = [this](const OperationResult& result) { failStartup(result); };
    brokerHooks.resumeStartup = [this](bool skipTunCleanup, bool showStartupOverlay) {
        startInternal(skipTunCleanup, true, showStartupOverlay);
    };
    brokerHooks.isActivationInProgress = [this]() { return isActivationInProgress(); };
    brokerHooks.shuttingDown = [this]() { return shuttingDown_.load(); };
    brokerHooks.configuredSystemProxyMode = [this]() {
        return normalizeSystemProxyMode(currentRequest_.config.sysProxyType);
    };
    brokerHooks.requestStatusSync = [this]() { emit statusSyncRequested(); };
    brokerHooks.logMessage = [this](const QString& message) { emit logMessage(message); };
    brokerHooks.trackThread = [this](QThread* thread) { trackBackgroundThread(thread); };

    resourceBroker_ = new StartupResourceBroker(
        lifetimeGuard_,
        StartupResourceBroker::Dependencies{
            deps_.profileResolver,
            deps_.backgroundTasks,
            deps_.activationCoordinator,
        },
        std::move(brokerStrings),
        std::move(brokerHooks),
        this);
}

ProxySession::~ProxySession()
{
    shuttingDown_ = true;
    lifetimeGuard_.reset();
    cancelPendingCoreRestarts();
    if (!backgroundThreads_.waitForAll()) {
        // A worker outlived the whole shutdown budget, so it can still reach this object: the
        // workers call QMetaObject::invokeMethod(this, ...) from their own thread, which
        // dereferences `this`. This destructor may therefore neither complete (that frees what the
        // worker is about to touch) nor keep waiting (that is the unbounded hang being fixed).
        // Every production ProxySession lives for the whole process -- AppBootstrapObjects owns
        // exactly one, created once and never reset -- so the only honest remaining action is to
        // end the process without unwinding.
        abandonProcessAfterStuckThread(
            QStringLiteral("ProxySession was destroyed with a background thread still running"));
    }
}

void ProxySession::setCoreSwitchConfirmation(CoreSwitchConfirmation confirmation)
{
    coreSwitchConfirmation_ = std::move(confirmation);
}

void ProxySession::setAvailabilityCheck(AvailabilityCheck check, int intervalMs)
{
    healthWatch_->setAvailabilityCheck(std::move(check));
    healthWatch_->setIntervalMs(intervalMs);
}

void ProxySession::setDirectConnectivityCheck(DirectConnectivityCheck check)
{
    healthWatch_->setDirectConnectivityCheck(std::move(check));
}

void ProxySession::setLocalPortAvailabilityCheck(LocalPortFreeCheck check)
{
    localPortFreeCheck_ = std::move(check);
}

void ProxySession::setCoreConfigCheck(CoreConfigCheck check)
{
    coreConfigCheck_ = std::move(check);
}

void ProxySession::start(const StartRequest& request)
{
    currentRequest_ = request;
    groupPlanRendered_ = false;
    controlEndpointRendered_ = false;
    startInternal(
        request.skipTunCleanup,
        false,
        request.showOverlay);
}

void ProxySession::stop(bool immediate)
{
    stopInternal(immediate, true);
}

void ProxySession::restartIfRunning(const StartRequest& request)
{
    if (!deps_.mainCore.isRunning()) {
        return;
    }

    // The restart replaces any core-update stop still waiting to resume:
    // the update must not install over, or restart after, this restart.
    supersedePendingCoreUpdateStop();
    currentRequest_ = request;
    groupPlanRendered_ = false;
    controlEndpointRendered_ = false;
    postStopAction_ = PostStop::Restart{request.showOverlay};
    stopInternal(false, false);
}

void ProxySession::switchServer(const QString& indexId, bool enableTun, bool showOverlay)
{
    if (!deps_.mainCore.isRunning()) {
        return;
    }

    // The switch replaces any core-update stop still waiting to resume:
    // the update must not install over, or restart after, the switched-to
    // node.
    supersedePendingCoreUpdateStop();
    postStopAction_ = PostStop::SwitchDefaultServer{indexId, enableTun, showOverlay};
    stopInternal(false, false);
}

void ProxySession::stopForCoreUpdate()
{
    if (!deps_.mainCore.isRunning()) {
        return;
    }

    coreUpdateStopPending_ = true;
    postStopAction_ = PostStop::CoreUpdate{};
    stopInternal(false, false);
}

void ProxySession::supersedePendingCoreUpdateStop()
{
    if (!coreUpdateStopPending_
        && !std::holds_alternative<PostStop::CoreUpdate>(postStopAction_)) {
        return;
    }
    coreUpdateStopPending_ = false;
    emit coreUpdateStopSuperseded();
}

ProxySession::Phase ProxySession::phase() const
{
    return phase_;
}

bool ProxySession::isActive() const
{
    return phase_ == Phase::Proxying;
}

bool ProxySession::isCoreRunning() const
{
    return deps_.mainCore.isRunning();
}

bool ProxySession::isActivationInProgress() const
{
    return phase_ != Phase::Stopped
        && phase_ != Phase::Proxying
        && phase_ != Phase::Stopping;
}

bool ProxySession::isTransitioning() const
{
    return phase_ != Phase::Stopped && phase_ != Phase::Proxying;
}

QString ProxySession::serverLocation() const
{
    return currentServerLocation_;
}

QString ProxySession::currentGroupLocationId() const
{
    return currentGroupLocationId_;
}

// One free loopback port, bound and released. The core binds its own listener microseconds
// later; a local race is possible in principle and harmless in practice (the poller fails and
// retries against whatever port this activation actually owns).
int ProxySession::pickFreeLoopbackPort()
{
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost, 0)) {
        return 0;
    }
    return probe.serverPort();
}

QList<VmessItem> ProxySession::currentGroupMembers() const
{
    return currentGroupMembers_;
}

int ProxySession::clashApiPort() const
{
    return currentRequest_.config.clashApiPort;
}

QString ProxySession::clashApiSecret() const
{
    return currentRequest_.config.clashApiSecret;
}

QString ProxySession::serverCountryCode() const
{
    return currentServerCountryCode_;
}

QString ProxySession::serverWarning() const
{
    return currentServerWarning_;
}

QString ProxySession::activationId() const
{
    return activationId_;
}

bool ProxySession::outboundReachable() const
{
    return outboundReachable_;
}

bool ProxySession::groupPlanRendered() const
{
    return groupPlanRendered_;
}

bool ProxySession::controlEndpointRendered() const
{
    return controlEndpointRendered_;
}

std::optional<LoopbackControlEndpoint::Endpoint>
ProxySession::renderedControlEndpoint() const
{
    if (!controlEndpointRendered_) {
        return std::nullopt;
    }
    return currentRequest_.controlEndpoint;
}

bool ProxySession::exitUnverified() const
{
    return healthWatch_->waivedOutboundWarningActive();
}

bool ProxySession::isManagedProxyActive() const
{
    return managedSystemProxyActive_;
}

void ProxySession::adoptManagedSystemProxy(bool active)
{
    if (managedSystemProxyActive_ == active) {
        return;
    }
    managedSystemProxyActive_ = active;
    emit statusSyncRequested();
}

void ProxySession::requestChecklistOverlay()
{
    checklist_.requestOverlay();
}

// --- Phase management ---

ProxySession::StartupSteps ProxySession::startupSteps()
{
    return {
        tr("Environment cleanup"),
        tr("Validate core application"),
        tr("Validate core config"),
        tr("Validate runtime resources"),
        tr("Start TUN runtime"),
        tr("Start core process")};
}

void ProxySession::setPhase(Phase phase)
{
    if (phase_ == phase) {
        return;
    }
    const Phase previousPhase = phase_;
    phase_ = phase;

    // One line per departure from Proxying, naming where the session went. A
    // stall report whose last line is the location probe cannot tell "still
    // proxying, probe silent" from "left Proxying and a newer attempt is
    // stuck"; this line is what separates the two. The cause itself is named
    // by the stop/failure lines around it.
    if (previousPhase == Phase::Proxying) {
        emit logMessage(tr("Left the proxying phase for %1.").arg(activationStageName(phase))
            + QStringLiteral(" | ") + activationTag(activationId_));
    }

    if (activationTiming_.running()) {
        activationTiming_.mark(activationStageName(phase));
        if (phase == Phase::Proxying || phase == Phase::Stopped) {
            emit logMessage(activationTiming_.summary(activationTag(activationId_)));
            activationTiming_.reset();
        }
    }

    // The health watch only means something while the proxy is actually up. Before Proxying the
    // core has not been confirmed listening yet (validateCoreListeningAndHandleStarted), so a
    // failed probe would say nothing about the node; once the session leaves Proxying the node is
    // no longer what the user is talking to, and the core-exit path owns the reporting from there.
    if (phase == Phase::Proxying) {
        // A fresh start supersedes whatever the previous attempt concluded: any warning that is up
        // describes a core that is no longer the one running. The policy is reset with it, so the
        // new watch has to earn its warning again from zero rather than inheriting a count.
        setServerWarning(QString());
        healthWatch_->notifyFreshActivation();
        // Group mode: the core picks and switches members itself, so a failed
        // availability probe says nothing about a fixed node and the watch
        // would only false-alarm. Leave it disarmed (leaving Proxying already
        // cancelled any previous watch); fixed-node mode arms as before.
        // The rendered outcome decides, not the request: a plan that fell
        // back to the fixed node on this core is a fixed node, and its
        // health is this watch's to report. Both group systems count: the
        // request's rendered plan and the session-resolved members.
        if (!groupPlanRendered_ && currentGroupMembers_.isEmpty()) {
            healthWatch_->arm();
        }
    } else {
        healthWatch_->cancel();
    }

    emit phaseChanged(phase);
    emit statusSyncRequested();
}

// --- Startup flow ---

void ProxySession::startInternal(
    bool skipTunCleanup,
    bool environmentAlreadyChecked,
    bool showStartupOverlay,
    bool crashRestartContinuation)
{
    const StartupContext context{
        startupSteps(), skipTunCleanup, environmentAlreadyChecked, showStartupOverlay, crashRestartContinuation};
    const QString& downloadCoreStep = context.steps.downloadCore;
    const QString& checkRuntimeResourcesStep = context.steps.runtimeResources;
    const QString& validateConfigStep = context.steps.validateConfig;
    const QString& startTunRuntimeStep = context.steps.tunRuntime;
    const QString& startCoreStep = context.steps.startCore;

    ensureChecklistPrepared(context);
    if (rejectOverlappingStart(context)) {
        return;
    }

    beginStartupAttempt(context);
    if (!ensureTunCleanupCompleted(context)) {
        return;
    }

    const std::optional<StartupProfile> profile = resolveStartupProfile(context);
    if (!profile.has_value()) {
        return;
    }

    const VmessItem& server = profile->server;
    const CoreType launchCore = profile->launchCore;
    const CoreInfo& coreInfo = profile->coreInfo;
    const QString& coreConfigPath = profile->coreConfigPath;

    mainConfigCheckTarget_.reset();
    auxiliaryConfigCheckTarget_.reset();
    setPhase(Phase::ValidateCoreConfig);
    setCheckpointStatus(CoreStartupCheckpointStatus::Started, validateConfigStep,
        QCoreApplication::translate("ProxySession", "Generating runtime config."));

    QStringList auxiliaryConfigPaths;
    deps_.configWriter.setExistingCoreTypes(currentRequest_.existingCoreTypes);
    deps_.configWriter.setRuntimeCoreInfo(coreInfo);
    OperationResult writeResult;
    if (!currentGroupMembers_.isEmpty()) {
        // Session-resolved group activation. The writer drops members the launch core cannot
        // embed; taking the embedded list back keeps the tag order (member-1..N) in step with
        // what the core actually runs. The request's group plan and control endpoint are
        // deliberately not handed over on top of this: the group is already rendered here, with
        // its own clash endpoint in the config (clashApiPort()), and rendering a second group
        // or a second endpoint into the same config would fight it. The rendered outcome is
        // still reported, so host-side auto-switch suppression and group status key off the
        // embedded members exactly as they do for a rendered plan.
        bool groupTargetUnusable = false;
        writeResult = deps_.configWriter.writeClientGroupConfigs(
            currentRequest_.config, currentGroupMembers_, coreConfigPath,
            &auxiliaryConfigPaths, &currentGroupMembers_, &groupTargetUnusable);
        if (!currentGroupMembers_.isEmpty()) {
            currentServer_ = currentGroupMembers_.first();
        }
        if (groupTargetUnusable) {
            // Generation rejected the target (no member runs on the anchor's core, or the core
            // has no auto-select group at all) -- same "the target is spent" class as an empty
            // group. Disk and port failures leave the flag down: switching nodes fixes nothing
            // there, so no leave-group offer is made for them.
            unavailableGroupTargetId_ = currentGroupLocationId_;
        }
        groupPlanRendered_ = writeResult.success && !currentGroupMembers_.isEmpty();
        controlEndpointRendered_ = false;
    } else {
        ClientConfigWriter::RenderOutcome renderOutcome;
        writeResult = deps_.configWriter.writeClientConfigs(
            currentRequest_.config, server, coreConfigPath, &auxiliaryConfigPaths,
            currentRequest_.groupPlan, currentRequest_.controlEndpoint, &renderOutcome);
        // The rendered truth for this attempt, whatever was requested: a
        // failed write renders nothing, and a fallback renders a fixed node.
        groupPlanRendered_ = writeResult.success && renderOutcome.groupRendered;
        controlEndpointRendered_ = writeResult.success
            && renderOutcome.controlEndpointRendered;
    }
    if (!writeResult.success) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, validateConfigStep, writeResult.message);
        failStartup(writeResult);
        return;
    }

    // Marked the moment the config is on disk, which is all this step does: the core checks the
    // config as it starts (see the skipCoreChecks branch below). Marked any later -- it used to
    // sit after the rule-set download's early return -- and a first activation on a plain build,
    // which fetches the profile's rule-sets from GitHub one by one, showed "Validate core
    // config: waiting" for the whole download while nothing waited on it.
    if (deps_.environment.skipCoreChecks()) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Skipped, validateConfigStep,
            QCoreApplication::translate("ProxySession", "Startup checks are disabled."));
    } else {
        // Kept as the diagnostic for a core that exits before it became ready -- see
        // failStartupIfCoreConfigRejected().
        mainConfigCheckTarget_ = StartupConfigCheckTarget{coreInfo, coreConfigPath};
        setCheckpointStatus(CoreStartupCheckpointStatus::Passed, validateConfigStep,
            QCoreApplication::translate("ProxySession",
                "Runtime config written. The core checks it as it starts."));
    }

    const QStringList activationContext{
        QStringLiteral("id=%1").arg(activationId_),
        QStringLiteral("core=%1 (%2)").arg(coreTypeDisplayName(launchCore), QDir::toNativeSeparators(coreInfo.program)),
        QStringLiteral("config=%1").arg(QDir::toNativeSeparators(coreConfigPath)),
        QStringLiteral("tun=%1").arg(currentRequest_.config.tun().tunModeItem.enableTun
            ? QStringLiteral("on") : QStringLiteral("off")),
        QStringLiteral("routing=%1").arg(currentRequest_.config.collection().routingModeId)};
    const QString activationTarget = currentGroupMembers_.isEmpty()
        ? serverDisplayName(server)
        : tr("%1 group (%2 nodes, auto-select)")
              .arg(LocationGroupLaunch::displayName(currentGroupLocationId_))
              .arg(currentGroupMembers_.size());
    emit logMessage(tr("Activating %1 | %2")
        .arg(activationTarget, activationContext.join(QStringLiteral(" | "))));

    setPhase(Phase::ValidateRuntimeResources);
    // The core binds its three local inbounds itself; a port another program already holds
    // would fail there as a core bind error, which reads as a broken node. The check runs
    // here, first in the runtime-resources phase, so the failure names the port before any
    // download starts. A probe is not a reservation -- the core's own bind is the backstop
    // for the race between the check and the launch.
    const LocalPortConflictCheck::Port occupiedPort = LocalPortConflictCheck::firstOccupiedPort(
        LocalPortConflictCheck::localInboundPorts(currentRequest_.config),
        localPortFreeCheck_ ? localPortFreeCheck_ : LocalPortConflictCheck::isLocalTcpPortFree);
    if (occupiedPort.port > 0) {
        const OperationResult portResult = OperationResult::fail(localInboundPortConflictMessage(occupiedPort));
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, checkRuntimeResourcesStep, portResult.message);
        failStartup(portResult);
        return;
    }

    if (launchCore == CoreType::SingBox) {
        const QStringList missingRuleSets = missingSingBoxRuleSetTagsFor(coreConfigPath);
        if (!missingRuleSets.isEmpty()) {
            downloadMissingSingBoxRuleSetsAndResume(missingRuleSets, checkRuntimeResourcesStep,
                skipTunCleanup, showStartupOverlay);
            return;
        }
    }

    const OperationResult runtimeResourcesResult = validateCoreGeoFilesBeforeStart(coreInfo);
    if (!runtimeResourcesResult.success) {
        if (!coreNeedsGeoFiles(coreInfo)) {
            setCheckpointStatus(CoreStartupCheckpointStatus::Failed, checkRuntimeResourcesStep,
                runtimeResourcesResult.message);
            failStartup(runtimeResourcesResult);
            return;
        }
        downloadMissingGeoFilesAndResume(coreInfo, runtimeResourcesResult.message,
            checkRuntimeResourcesStep, skipTunCleanup, showStartupOverlay);
        return;
    }
    setCheckpointStatus(CoreStartupCheckpointStatus::Passed, checkRuntimeResourcesStep,
        runtimeResourcesResult.message);

    // The validate-config row was already marked when the config was written, above.

    // Start TUN runtime (auxiliary core)
    if (!auxiliaryConfigPaths.isEmpty()) {
        const QList<CoreType> auxiliaryCoreTypes =
            resolveAuxiliaryTunCompatCoreTypes(currentRequest_.config, server, currentRequest_.existingCoreTypes);
        const CoreType auxiliaryCoreType = auxiliaryCoreTypes.isEmpty()
            ? CoreType::Unknown
            : auxiliaryCoreTypes.constFirst();
        const ICoreBackend* auxiliaryBackend = coreBackend(auxiliaryCoreType);
        setPhase(Phase::StartTunRuntime);
        const QString auxiliaryProgram = deps_.profileResolver.locateFirstExistingFile(
            deps_.profileResolver.resolveCoreCandidates(auxiliaryCoreType));
        if (auxiliaryProgram.isEmpty()) {
            const OperationResult missingAuxiliaryResult = OperationResult::fail(
                QCoreApplication::translate("ProxySession", "TUN compatibility mode requires %1, but no compatible %1 executable was found.")
                    .arg(coreTypeDisplayName(auxiliaryCoreType)));
            downloadMissingCoreAndResume(auxiliaryCoreType, missingAuxiliaryResult,
                downloadCoreStep, skipTunCleanup, showStartupOverlay);
            return;
        }

        CoreInfo auxiliaryCoreInfo;
        auxiliaryCoreInfo.type = auxiliaryCoreType;
        auxiliaryCoreInfo.program = auxiliaryProgram;
        if (auxiliaryBackend != nullptr) {
            auxiliaryCoreInfo.arguments = auxiliaryBackend->launchArguments(auxiliaryCoreInfo.configPlaceholder);
            auxiliaryCoreInfo.appendConfigArgument = auxiliaryBackend->appendConfigArgument();
        }
        auxiliaryCoreInfo.workingDirectory = QFileInfo(auxiliaryProgram).absolutePath();

        if (!deps_.environment.skipCoreChecks()) {
            // Same as the main core: checked only if the relay exits before the session is up.
            auxiliaryConfigCheckTarget_ = StartupConfigCheckTarget{
                auxiliaryCoreInfo, auxiliaryConfigPaths.constFirst()};
        }

        stopAuxiliaryCore();
        setCheckpointStatus(CoreStartupCheckpointStatus::Started, startTunRuntimeStep,
            QCoreApplication::translate("ProxySession", "Starting TUN compatibility relay core."));
        const OperationResult auxiliaryStartResult = deps_.auxiliaryCore.start(
            auxiliaryCoreInfo, auxiliaryConfigPaths.constFirst(),
            [this](const QString& line) { emit auxiliaryCoreOutput(line); },
            [](const QString&) {},
            [](const QString&) {},
            [this](int code, QProcess::ExitStatus st, bool stopped) {
                handleCoreExited(code, static_cast<int>(st), stopped, true);
            });
        if (!auxiliaryStartResult.success) {
            stopAuxiliaryCore();
            setCheckpointStatus(CoreStartupCheckpointStatus::Failed, startTunRuntimeStep,
                auxiliaryStartResult.message);
            failStartup(auxiliaryStartResult);
            return;
        }
        auxiliaryLaunchTarget_ = StartupConfigCheckTarget{
            auxiliaryCoreInfo, auxiliaryConfigPaths.constFirst()};
        auxiliaryStartTime_ = QDateTime::currentMSecsSinceEpoch();
        setCheckpointStatus(CoreStartupCheckpointStatus::Passed, startTunRuntimeStep,
            auxiliaryStartResult.message);
    } else {
        auxiliaryLaunchTarget_.reset();
        auxiliaryStartTime_ = 0;
        if (currentRequest_.config.tun().tunModeItem.enableTun) {
            setPhase(Phase::StartTunRuntime);
            setCheckpointStatus(CoreStartupCheckpointStatus::Started, startTunRuntimeStep,
                QCoreApplication::translate("ProxySession", "TUN runtime will be started by the core process."));
        }
        stopAuxiliaryCore();
    }

    // Start core process
    CoreInfo launchCoreInfo = coreInfo;
    launchCoreInfo.asyncStart = true;

    // The activation identity is post-write truth: for a group start the writer may drop the
    // resolved anchor (foreign core) and currentServer_ then names the first embedded member.
    const QString serverIndexId = currentServer_.indexId;
    const bool customServer = (server.configType == ConfigType::Custom);

    setPhase(Phase::StartCoreProcess);
    coreTunEnabledAtStart_ = currentRequest_.config.tun().tunModeItem.enableTun;
    coreTunAdapterConflictDetected_ = false;
    setCheckpointStatus(CoreStartupCheckpointStatus::Started, startCoreStep,
        QFileInfo(launchCoreInfo.program).fileName());

    const OperationResult startResult = deps_.mainCore.start(
        launchCoreInfo, coreConfigPath,
        [this](const QString& line) { handleMainCoreOutput(line); },
        [this, serverIndexId, customServer](const QString& message) {
            coreStartTime_ = QDateTime::currentMSecsSinceEpoch();
            activationTiming_.mark(QStringLiteral("core-process-started"));
            setCheckpointStatus(CoreStartupCheckpointStatus::Started, tr("Start core process"), message);
            if (coreTunEnabledAtStart_
                && checklist_.status(tr("Start TUN runtime")) == CoreStartupCheckpointStatus::Started) {
                setCheckpointStatus(CoreStartupCheckpointStatus::Passed, tr("Start TUN runtime"),
                    QCoreApplication::translate("ProxySession", "TUN runtime startup is handled by the core process."));
            }
            validateCoreListeningAndHandleStarted(serverIndexId, customServer);
        },
        [this](const QString& msg) { handleCoreStartFailed(msg); },
        [this](int code, QProcess::ExitStatus st, bool stopped) {
            handleCoreExited(code, static_cast<int>(st), stopped, false);
        });

    if (!startResult.success) {
        const bool tunEnabledAtFailedStart = coreTunEnabledAtStart_;
        coreTunEnabledAtStart_ = false;
        stopAuxiliaryCore();
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, startCoreStep, startResult.message);
        if (tunEnabledAtFailedStart
            && checklist_.status(startTunRuntimeStep) == CoreStartupCheckpointStatus::Started) {
            setCheckpointStatus(CoreStartupCheckpointStatus::Failed, startTunRuntimeStep, startResult.message);
        }
        failStartup(startResult);
        return;
    }
    setCheckpointStatus(CoreStartupCheckpointStatus::Started, startCoreStep, startResult.message);
    emit statusSyncRequested();
}

void ProxySession::ensureChecklistPrepared(const StartupContext& context)
{
    if (!context.skipTunCleanup && !context.environmentAlreadyChecked) {
        prepareChecklist(context.showStartupOverlay);
    } else if (checklist_.isEmpty()) {
        prepareChecklist(context.showStartupOverlay);
    } else if (context.showStartupOverlay && !checklist_.overlayRequested()) {
        checklist_.requestOverlay();
    }
}

bool ProxySession::rejectOverlappingStart(const StartupContext& context)
{
    if (!deps_.mainCore.isRunning() && phase_ != Phase::Stopping) {
        return false;
    }

    keepChecklistForUserDismissal(context.steps.startCore,
        phase_ == Phase::Stopping
            ? QCoreApplication::translate("ProxySession", "Core stop is already in progress.")
            : QCoreApplication::translate("ProxySession", "Core start is already in progress."));
    return true;
}

void ProxySession::beginStartupAttempt(const StartupContext& context)
{
    beginActivation();
    if (!context.environmentAlreadyChecked) {
        crashRestartPolicy_.resetTunConflictRetries();
    }
    // A fresh attempt earns the whole crash-restart budget back, so a node the user restarts by
    // hand gets its five retries however the previous attempt ended. The restart timer's own
    // continuation is the one start that must not reset it -- that loop is the budget's job.
    if (!context.crashRestartContinuation) {
        crashRestartPolicy_.resetCrashRestartBudget();
    }
    cancelPendingCoreRestarts();
    outboundReachable_ = false;
    clearServerLocation();
    // The waived sentence belongs to the activation that raised it; a stale copy would let a
    // later retraction match and clear a warning that is not its own.
    waivedOutboundWarning_.clear();
    deps_.environment.cleanupPortProcesses();
}

bool ProxySession::ensureTunCleanupCompleted(const StartupContext& context)
{
    if (isTunRuntimeBlocked(
            currentRequest_.config,
            deps_.environment.isWindowsPlatform(),
            deps_.environment.isProcessElevated())) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, context.steps.environment,
            QCoreApplication::translate("ProxySession", "Administrator permission is required for TUN."));
        failStartup(OperationResult::fail(tunAdminRequiredStartMessage()));
        return false;
    }

    if (currentRequest_.config.tun().tunModeItem.enableTun && !context.environmentAlreadyChecked) {
        if (tunCleanupState_ != TunCleanupState::Idle) {
            keepChecklistForUserDismissal(context.steps.environment,
                QCoreApplication::translate("ProxySession", "TUN adapter cleanup is already in progress."));
            // The attempt started nothing -- no core, no proxy, no config -- so there
            // is nothing to fail, only an attempt to abandon. Leaving the phase at
            // EnvironmentCleanup would keep Start/Stop, the TUN switch, subscription
            // updates and speed tests disabled until the program restarts: nothing else
            // ever moves the phase out of it. Cancel the attempt and sync, so the user
            // can start again once the cleanup finishes.
            cancelActivation();
            emit statusSyncRequested();
            return false;
        }

        setCheckpointStatus(CoreStartupCheckpointStatus::Started, context.steps.environment,
            QCoreApplication::translate("ProxySession", "Removing stale TUN adapter if needed."));
        setTunCleanupState(TunCleanupState::CleaningThenResume);
        removeStaleTunAdapterAsync([this, context](const OperationResult& result) {
            const bool resumeStart = tunCleanupState_ == TunCleanupState::CleaningThenResume;
            setTunCleanupState(TunCleanupState::Idle);
            const bool shouldResume = shouldResumeCoreStartAfterTunCleanup(
                result.success, resumeStart, shuttingDown_.load(), phase_ == Phase::Stopping);
            if (!shouldResume) {
                setCheckpointStatus(
                    result.success ? CoreStartupCheckpointStatus::Passed : CoreStartupCheckpointStatus::Failed,
                    context.steps.environment, result.message);
                if (!result.success) {
                    failStartup(result);
                } else {
                    keepChecklistForUserDismissal(context.steps.environment,
                        QCoreApplication::translate("ProxySession", "Core startup was canceled before TUN cleanup finished."));
                    cancelActivation();
                    emit statusSyncRequested();
                }
                return;
            }

            setCheckpointStatus(CoreStartupCheckpointStatus::Passed, context.steps.environment, result.message);
            startInternal(true, true, checklist_.overlayRequested());
        });
        return false;
    }

    if (context.environmentAlreadyChecked
        && checklist_.status(context.steps.environment) == CoreStartupCheckpointStatus::Pending) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Passed, context.steps.environment,
            QCoreApplication::translate("ProxySession", "Environment cleanup completed."));
    } else if (!context.environmentAlreadyChecked) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Passed, context.steps.environment,
            context.skipTunCleanup
                ? QCoreApplication::translate("ProxySession", "TUN cleanup completed.")
                : QCoreApplication::translate("ProxySession", "No TUN cleanup required."));
    }

    return true;
}

std::optional<ProxySession::StartupProfile> ProxySession::resolveStartupProfile(const StartupContext& context)
{
    setPhase(Phase::ValidateCoreApplication);

    // A group activation names its target in the request's config; the members come fresh
    // from the resolver every (re)start, so a subscription update between restarts can change
    // the member set without any extra bookkeeping. The anchor (first member) drives core
    // resolution, probes and display exactly like a single-node start's active server.
    //
    // The target goes through the same gate as every other activation path: OTHER (any case,
    // e.g. a target persisted by an older version) is never a group, so it starts the current
    // node alone; a known id in another case is canonicalised before membership compares it.
    unavailableGroupTargetId_.clear();
    currentGroupLocationId_ = LocationCatalog::groupTargetId(currentRequest_.config.ui().activeLocationGroupId);
    currentRequest_.config.ui().activeLocationGroupId = currentGroupLocationId_;
    currentGroupMembers_.clear();
    // The endpoint is per-activation: a fresh port and secret each group start, so a stale
    // poller can never read a new core's answers, and a restarted core cannot be mistaken for
    // the old one. Single-node starts leave it unset, which the generators read as "no API".
    currentRequest_.config.clashApiPort = 0;
    currentRequest_.config.clashApiSecret.clear();
    if (!currentGroupLocationId_.isEmpty()) {
        // One plan decides members, anchor and launch core before anything is resolved: the
        // anchor becomes the first member a group-capable core can run, foreign members are
        // filtered out, and only then is the cap applied. The anchor's core is the one launched
        // below, so the core that starts is always the core the config is written for.
        const ClientConfigWriter::GroupLaunchPlan plan = LocationGroupLaunch::plan(
            deps_.profileResolver, currentRequest_.config, currentGroupLocationId_,
            currentRequest_.existingCoreTypes);
        currentGroupMembers_ = plan.members;
        if (plan.compatibleMemberCount > LocationGroupLaunch::kMaxGroupMembers) {
            // Said out loud so "JP group, 20 node(s)" never looks like the group's real size.
            emit logMessage(tr("Location group '%1' has %2 server(s); the auto-select group is capped at %3.")
                .arg(currentGroupLocationId_)
                .arg(QString::number(plan.compatibleMemberCount))
                .arg(QString::number(LocationGroupLaunch::kMaxGroupMembers)));
        }
        if (!plan.members.isEmpty() && !plan.droppedMemberNames.isEmpty()) {
            emit logMessage(ClientConfigWriter::droppedMembersMessage(plan.droppedMemberNames));
        }
        const int clashApiPort = pickFreeLoopbackPort();
        if (clashApiPort <= 0) {
            // Degraded display, not a failed start: the group runs fine without the status
            // API; only the "which member is the core is on" segment goes missing. Said out
            // loud because that silence would otherwise look like the core never answering.
            emit logMessage(tr("Could not reserve a local port for the group status API; the member in use will not be shown."));
        }
        currentRequest_.config.clashApiPort = clashApiPort;
        currentRequest_.config.clashApiSecret = QStringLiteral("%1").arg(
            QRandomGenerator::global()->generate64(), 16, 16, QLatin1Char('0'));
        if (currentGroupMembers_.isEmpty()) {
            // The target itself is spent (every member was removed or is foreign to the core):
            // a retry would fail identically, so the failure is flagged for the host's
            // leave-group-mode offer.
            unavailableGroupTargetId_ = currentGroupLocationId_;
            // A resolver that found members but none a group-capable core can run says why (the
            // cores involved); an empty group keeps its own wording.
            const QString message = !plan.droppedMemberNames.isEmpty() && !plan.failureMessage.isEmpty()
                ? plan.failureMessage
                : QCoreApplication::translate(
                    "ProxySession", "Location group '%1' has no server this core can embed in an auto-select group.")
                    .arg(currentGroupLocationId_);
            setCheckpointStatus(CoreStartupCheckpointStatus::Failed, context.steps.validateConfig, message);
            failStartup(OperationResult::fail(message));
            return std::nullopt;
        }
    }

    const std::optional<VmessItem> server = currentGroupMembers_.isEmpty()
        ? deps_.profileResolver.resolveActiveServer()
        : std::optional<VmessItem>(currentGroupMembers_.first());
    if (!server.has_value()) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, context.steps.validateConfig,
            QCoreApplication::translate("ProxySession", "No active server."));
        failStartup(OperationResult::fail(QCoreApplication::translate("ProxySession", "No active server is available for runtime config generation.")));
        return std::nullopt;
    }
    currentServer_ = *server;

    const CoreLaunchCompatDecision compat = evaluateCoreLaunchCompat(
        currentRequest_.config, *server, currentRequest_.existingCoreTypes);
    if (compat.outcome == CoreLaunchCompatOutcome::NoCompatibleCore) {
        const QString message = coreLaunchCompatFailureMessage(compat);
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, context.steps.validateConfig, message);
        failStartup(OperationResult::fail(message));
        return std::nullopt;
    }
    if (compat.requiresUserDecision()) {
        if (coreSwitchConfirmation_ && !coreSwitchConfirmation_(compat)) {
            const QString message = tr("Startup canceled: %1 cannot run %2 servers.")
                .arg(coreTypeDisplayName(compat.storedCore))
                .arg(configTypeDisplayName(compat.configType));
            setCheckpointStatus(CoreStartupCheckpointStatus::Failed, context.steps.validateConfig, message);
            failStartup(OperationResult::fail(message));
            return std::nullopt;
        }

        emit logMessage(tr("%1 cannot run %2 servers. Using %3 instead.")
            .arg(coreTypeDisplayName(compat.storedCore))
            .arg(configTypeDisplayName(compat.configType))
            .arg(coreTypeDisplayName(compat.resolvedCore)));
    }

    const CoreType launchCore = deps_.profileResolver.resolveLaunchCoreType(*server);
    const CoreInfo coreInfo = deps_.profileResolver.resolveCoreInfo(*server);
    if (coreInfo.program.isEmpty()) {
        const OperationResult missingCoreResult = OperationResult::fail(
            tr("No compatible %1 core executable was found for the active server.")
                .arg(coreTypeDisplayName(launchCore)));
        downloadMissingCoreAndResume(launchCore, missingCoreResult, context.steps.downloadCore,
            context.skipTunCleanup, context.showStartupOverlay);
        return std::nullopt;
    }
    if (checklist_.status(context.steps.downloadCore) == CoreStartupCheckpointStatus::Pending) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Passed, context.steps.downloadCore,
            QCoreApplication::translate("ProxySession", "Required core executable is available."));
    }

    const QString coreConfigPath = deps_.profileResolver.resolveRuntimeConfigPath(*server);
    if (coreConfigPath.isEmpty()) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, context.steps.validateConfig,
            QCoreApplication::translate("ProxySession", "Runtime config path is empty."));
        failStartup(OperationResult::fail(QCoreApplication::translate("ProxySession", "Failed to resolve the runtime config output path.")));
        return std::nullopt;
    }

    return StartupProfile{*server, launchCore, coreInfo, coreConfigPath};
}

void ProxySession::beginActivation()
{
    const bool alreadyActivating = isActivationInProgress();
    if (!alreadyActivating) {
        deps_.activationCoordinator.cancelBackgroundTasksForStartup();
        // A fresh activation, so a fresh handle. The resume paths re-enter startInternal with the
        // phase still inside the startup range, which is exactly the case that must keep the id its
        // earlier lines were already written under.
        activationId_ = QStringLiteral("%1").arg(
            QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
        activationTiming_.start();
    }
    setPhase(Phase::EnvironmentCleanup);
}

void ProxySession::finishActivation()
{
    setPhase(Phase::Proxying);
    emit activated(currentServerLocation_);
}

void ProxySession::cancelActivation()
{
    if (phase_ != Phase::Stopping) {
        setPhase(Phase::Stopped);
    }
}
// --- Checklist ---

void ProxySession::prepareChecklist(bool showOverlay)
{
    checklist_.prepare(currentRequest_.config.tun().tunModeItem.enableTun, showOverlay);
}

void ProxySession::setCheckpointStatus(
    CoreStartupCheckpointStatus status,
    const QString& step,
    const QString& detail)
{
    checklist_.setStatus(status, step, detail);
}

void ProxySession::clearChecklist()
{
    checklist_.clear();
}

void ProxySession::clearChecklistAfterStableRun(int delayMs)
{
    checklist_.clearAfterStableRun(delayMs, [this]() {
        return phase_ == Phase::Proxying;
    });
}

void ProxySession::keepChecklistForUserDismissal(const QString& step, const QString& detail)
{
    checklist_.keepForUserDismissal(step, detail);
}

// --- Startup failure ---

void ProxySession::failStartup(const OperationResult& result)
{
    // Captured before the cleanup wipes the group state: this failure's target, when the
    // failure was the target itself.
    const QString unavailableGroupTarget = unavailableGroupTargetId_;
    unavailableGroupTargetId_.clear();
    cleanupAfterFailedStartup();
    if (currentRequest_.warnOnFailure) {
        setServerWarning(tr("Please verify manually"));
    }
    // The failure carries its kind: a spent target has one fallback (leave group mode), any
    // other failure the ordinary one, and the host picks between them from this event alone.
    emit failed(result.message, unavailableGroupTarget);
}

void ProxySession::cleanupAfterFailedStartup()
{
    cancelPendingCoreRestarts();
    // Ordering rather than state: a start that fails can fail after the timer above has already
    // passed its token check, and stopping the timer then cannot call back the start it began.
    // This is the second half of the same rule -- no resume may outlive the attempt that armed it.
    ++pendingResumeId_;
    currentServer_ = {};
    currentGroupLocationId_.clear();
    currentGroupMembers_.clear();

    // Ownership, not configuration. This used to clear the proxy whenever the config asked for it
    // OR the registry happened to be enabled -- and both are true for a user who was running
    // their own proxy before starting this app, so a startup that failed before ever touching the
    // registry still deleted their settings. The decision lives in a named function now because
    // it is a one-line rule that is easy to get wrong inline.
    const bool snapshotRestorable =
        isRestorableSystemProxySnapshot(deps_.activationCoordinator.capturedSystemProxySnapshot());
    switch (decideFailedStartupProxyAction(managedSystemProxyActive_, snapshotRestorable)) {
    case FailedStartupProxyAction::LeaveAlone:
        break;
    case FailedStartupProxyAction::Restore:
    case FailedStartupProxyAction::Clear:
        if (undoSystemProxyChange(SystemProxyUndoTrigger::StartupFailed)) {
            managedSystemProxyActive_ = false;
        }
        break;
    }
    // Forget, and say so here rather than in state cleanup: this session is dead and nothing
    // retries, so a failed undo write cannot leave a claim for a later stop to act on. The undo
    // above has already run.
    managedSystemProxyActive_ = false;
    clearProxyStateAfterStopped();
    if (deps_.mainCore.isRunning()) {
        checklist_.markKeepOnNextStop();
        setPhase(Phase::Stopping);
        const OperationResult stopResult = deps_.mainCore.stop(false);
        emit logMessage(stopResult.message);
    } else {
        setPhase(Phase::Stopped);
    }
    stopAuxiliaryCore(false);

    cancelActivation();
    coreTunEnabledAtStart_ = false;
    emit statusSyncRequested();
}

// --- Download and resume -------------------------------------------------------
// The bodies live in StartupResourceBroker (a QObject child of this session). The three
// entries below keep their call sites' names and stay here because they read session state on
// the GUI thread (the checklist step strings, the config snapshot for the core download) and
// then hand everything the broker needs over as values -- a worker must never read a session
// member. The tr() calls stay here for the same reason: the .ts holds every sentence under the
// "ProxySession" context, and the broker receives them as finished strings.

void ProxySession::downloadMissingGeoFilesAndResume(
    const CoreInfo& coreInfo,
    const QString& geoValidationMessage,
    const QString& checkGeoStep,
    bool skipTunCleanup,
    bool showStartupOverlay)
{
    resourceBroker_->downloadMissingGeoFilesAndResume(
        coreInfo,
        geoValidationMessage,
        checkGeoStep,
        skipTunCleanup,
        showStartupOverlay);
}

void ProxySession::downloadMissingSingBoxRuleSetsAndResume(
    const QStringList& missingRuleSetTags,
    const QString& checkGeoStep,
    bool skipTunCleanup,
    bool showStartupOverlay)
{
    resourceBroker_->downloadMissingSingBoxRuleSetsAndResume(
        missingRuleSetTags,
        checkGeoStep,
        skipTunCleanup,
        showStartupOverlay);
}

void ProxySession::downloadMissingCoreAndResume(
    CoreType coreType,
    const OperationResult& missingCoreResult,
    const QString& downloadCoreStep,
    bool skipTunCleanup,
    bool showStartupOverlay)
{
    // The config snapshot the core download reads, copied on the GUI thread before the worker
    // launches -- the same seam-copy rule every worker in this class follows.
    const CoreUpdateConfig workerConfig{
        currentRequest_.config.checkPreReleaseUpdate,
        currentRequest_.config.ignoreGeoUpdateCore};
    resourceBroker_->downloadMissingCoreAndResume(
        coreType,
        missingCoreResult,
        downloadCoreStep,
        skipTunCleanup,
        showStartupOverlay,
        workerConfig);
}
// --- Core started/failed ---

bool ProxySession::activationStillOwns(const QString& serverIndexId) const
{
    // Single-node starts resolve currentServer_ from config.currentIndexId, so this keeps the
    // old mid-flight-switch protection too: a newer activation replaces currentServer_
    // synchronously on the GUI thread, before any older queued callback can run.
    return currentServer_.indexId == serverIndexId;
}

void ProxySession::handleCoreStarted(const QString& serverIndexId)
{
    if (phase_ != Phase::StartCoreProcess || !deps_.mainCore.isRunning()) {
        return;
    }
    setServerWarning({});
    queryOutboundConnection(serverIndexId);
}

void ProxySession::validateCoreListeningAndHandleStarted(
    const QString& serverIndexId,
    bool customServer)
{
    const QString startCoreStep = tr("Start core process");
    const bool usesDedicatedProbe = !customServer;
    const int listenPort = OutboundLocationProbeService::resolveHttpPort(currentRequest_.config, usesDedicatedProbe);
    if (listenPort <= 0 || listenPort > 65535) {
        const QString message = QCoreApplication::translate("ProxySession", "Local proxy listen port is unavailable.");
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, startCoreStep, message);
        failStartup(OperationResult::fail(message));
        return;
    }

    const std::weak_ptr<char> guard = lifetimeGuard_;
    const QString activeServerId = serverIndexId.trimmed();
    const qint64 startTime = coreStartTime_;
    const bool tunEnabledAtStart = coreTunEnabledAtStart_;
    constexpr int kCoreProbeTotalTimeoutMs = 8000;
    constexpr int kTunCoreProbeTotalTimeoutMs = 20000;
    const int listenProbeTimeoutMs = tunEnabledAtStart ? kTunCoreProbeTotalTimeoutMs : kCoreProbeTotalTimeoutMs;

    QThread* thread = launchBackgroundThread([this, guard, activeServerId,
                                       startCoreStep, startTime,
                                       listenPort, listenProbeTimeoutMs]() {
        const bool portReady = CoreListenReadiness::waitUntilListening(listenPort, listenProbeTimeoutMs);

        QMetaObject::invokeMethod(this, [this, guard, activeServerId,
                                         startCoreStep, startTime,
                                         listenPort, listenProbeTimeoutMs, portReady]() {
            if (guard.expired()) {
                return;
            }
            // The phase is part of "stale": a node switch or a restart-after-stop leaves both the
            // start time and currentServer_ in place (they stop with clearPostStopAction false), so
            // the identity checks alone cannot see that the activation this probe belongs to was
            // replaced. From launch until handleCoreStarted the phase is StartCoreProcess; anything
            // else means stop, switch or failure -- the same guard the outbound gate's continuation
            // opens with. Without it a TUN probe that times out after a switch failed the *new*
            // activation with "did not open the local proxy port" and wrote the proxy mode to off.
            if (coreStartTime_ != startTime || !activationStillOwns(activeServerId)
                || phase_ != Phase::StartCoreProcess) {
                setCheckpointStatus(CoreStartupCheckpointStatus::Skipped, startCoreStep,
                    QCoreApplication::translate("ProxySession", "Core listening validation result is stale."));
                if (coreStartTime_ == startTime && deps_.mainCore.isRunning() && phase_ != Phase::Stopping) {
                    stop(false);
                }
                return;
            }

            if (!portReady) {
                const QString message = QCoreApplication::translate(
                    "ProxySession",
                    "Core did not open the local proxy port %1 within %2 seconds.")
                    .arg(listenPort)
                    .arg((listenProbeTimeoutMs + 999) / 1000);
                setCheckpointStatus(CoreStartupCheckpointStatus::Failed, startCoreStep, message);
                failStartup(OperationResult::fail(message));
                return;
            }

            setCheckpointStatus(CoreStartupCheckpointStatus::Passed, startCoreStep,
                QCoreApplication::translate("ProxySession", "Core local proxy is listening on 127.0.0.1:%1.").arg(listenPort));
            handleCoreStarted(activeServerId);
        }, Qt::QueuedConnection);
    }, [this](QThread* worker) { trackBackgroundThread(worker); });
    thread->start();
}

void ProxySession::handleMainCoreOutput(const QString& line)
{
    if (coreTunEnabledAtStart_ && isTunAdapterConflictOutput(line)) {
        coreTunAdapterConflictDetected_ = true;
    }
    emit coreOutput(line);
}

void ProxySession::handleCoreStartFailed(const QString& message)
{
    if (isTunAdapterConflictOutput(message)) {
        coreTunAdapterConflictDetected_ = true;
    }

    const bool tunEnabledAtFailedStart = coreTunEnabledAtStart_;
    setCheckpointStatus(CoreStartupCheckpointStatus::Failed, tr("Start core process"), message);
    if (tunEnabledAtFailedStart
        && checklist_.status(tr("Start TUN runtime")) == CoreStartupCheckpointStatus::Started) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, tr("Start TUN runtime"), message);
    }
    coreTunEnabledAtStart_ = false;
    // Before failStartup, never after. failStartup emits `failed` synchronously, and the host's
    // fallback replays a queued node switch or starts the in-group auto-switch inside that emit,
    // so by the time the emit returns this attempt is no longer the session -- the next start
    // has been issued (its TUN cleanup is on a worker, so its sidecar comes up a few events
    // later, never inside the emit). Tearing down after the emit would act on whatever the
    // session holds by then: the sidecar stop is harmless only because of that worker, and the
    // location clear already races the new activation's own clear. Both belong to this attempt,
    // so both run while it is still this attempt. cleanupAfterFailedStartup stops the sidecar
    // again before the emit; that redundancy is the cheaper side of this ordering.
    stopAuxiliaryCore();
    clearServerLocation();
    failStartup(OperationResult::fail(message));
}

// --- Tier 1: outbound startup gate ---

void ProxySession::queryOutboundConnection(const QString& serverIndexId)
{
    setPhase(Phase::CheckOutboundConnection);
    const QString connectionStep = tr("Check outbound connection");
    if (!deps_.mainCore.isRunning() || serverIndexId.trimmed().isEmpty()) {
        const QString message = tr("Core is not ready for the outbound connection check.");
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, connectionStep, message);
        failStartup(OperationResult::fail(message));
        return;
    }

    // The explicit advanced escape hatch. Off by default: the gate is what keeps a node that
    // answers nothing from being reported as active, so skipping it is a trade the user opts into.
    // Everything after the gate is unchanged -- the system proxy is applied and the display-only
    // location probe still runs.
    if (currentRequest_.config.skipOutboundCheck) {
        const QString activeServerId = serverIndexId.trimmed();
        setCheckpointStatus(CoreStartupCheckpointStatus::Skipped, connectionStep,
            tr("Outbound connection check was skipped."));
        // Logged as loudly as a verdict would be. "The user turned the check off" is the first
        // thing a report has to be read against, and without this line the gate looks like it
        // simply never ran.
        emit logMessage(tr("Outbound check skipped") + QStringLiteral(" | ")
            + outboundGateFacts(activationId_, 0, 0, -1));
        // Waived, not confirmed: the UI state asks whether the session may be reported active, and
        // the user has just said the check is not wanted.
        outboundReachable_ = true;
        if (applySystemProxyAfterOutboundCheck()) {
            clearChecklistAfterStableRun(CoreStartupCompletionOverlayDelayMs);
            queryServerLocation(activeServerId);
        }
        return;
    }

    const bool usesDedicatedProbe = currentServer_.configType != ConfigType::Custom;
    const int httpPort = OutboundLocationProbeService::resolveHttpPort(currentRequest_.config, usesDedicatedProbe);
    if (httpPort <= 0 || httpPort > 65535) {
        const QString message = tr("Outbound connection check port is unavailable.");
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, connectionStep, message);
        failStartup(OperationResult::fail(message));
        return;
    }
    setCheckpointStatus(CoreStartupCheckpointStatus::Started, connectionStep,
        tr("Checking the outbound connection."));

    const std::weak_ptr<char> guard = lifetimeGuard_;
    const QString activeServerId = serverIndexId.trimmed();
    const qint64 startTime = coreStartTime_;
    // The seam is copied before the worker launches, so the worker never reads a member of an
    // object it does not own. The watchdog holds both the injected check and the real-probe
    // fallback, so this call answers "a test scripted it" and "use the real probe" without
    // the session keeping its own copy of either.
    const DirectConnectivityCheck directCheck = healthWatch_->directConnectivityCheckForGate();
    QThread* thread = launchBackgroundThread([this, guard, activeServerId, httpPort, connectionStep, startTime, directCheck]() {
        const OutboundLivenessResult probeResult = deps_.livenessProbe.probe(httpPort);
        const bool reachable = probeResult.reachable;
        const QString lastError = probeResult.error;
        const OutboundFailureShape failureShape = probeResult.shape;
        const int attemptedHosts = probeResult.attemptedHosts;
        const qint64 elapsedMs = probeResult.elapsedMs;
        // Only on the failure path, and unproxied on purpose: asking the same question through the
        // core would answer nothing new, and the only thing worth knowing once the gate says "no"
        // is whether this machine can get anywhere without it.
        const bool directReachable = reachable ? true
            : directCheck(OutboundLivenessProbeService::LivenessProbeDirectTimeoutMs);
        QMetaObject::invokeMethod(this, [this, guard, activeServerId, httpPort, reachable, lastError, failureShape,
                                         attemptedHosts, elapsedMs, directReachable, connectionStep, startTime]() {
            if (guard.expired() || shuttingDown_.load() || phase_ != Phase::CheckOutboundConnection) {
                return;
            }
            if (coreStartTime_ != startTime) {
                return; // Never overwrite the checklist belonging to a newer activation.
            }
            if (!deps_.mainCore.isRunning() || !activationStillOwns(activeServerId)) {
                setCheckpointStatus(CoreStartupCheckpointStatus::Skipped, connectionStep,
                    tr("Outbound connection check result is stale."));
                stop(false);
                return;
            }
            if (!reachable) {
                emit logMessage(tr("Outbound check failed") + QStringLiteral(" | ")
                    + outboundGateFacts(activationId_, httpPort, attemptedHosts, elapsedMs));
                // The one piece of evidence a DNS explanation cannot be argued without, printed
                // next to the failure it is meant to explain rather than left to be reconstructed
                // from the config file.
                emit logMessage(tr("DNS in effect") + QStringLiteral(" | ")
                    + describeEffectiveDns(currentRequest_.config.dns()));

                if (!directReachable) {
                    // Both halves failed, so the fault is not the node: this machine cannot reach
                    // the probe hosts even with the core out of the picture. Failing closed here
                    // would take away a proxy the user may need precisely *because* the local
                    // network is in trouble, so the check is waived and the session comes up --
                    // with a warning that outlives the checklist in the status bar. The step is
                    // marked Warning, not Passed: a green check here reads as "the exit was
                    // verified" when nothing was verified at all.
                    emit logMessage(tr("Outbound check waived: direct connectivity failed as well")
                        + QStringLiteral(" | ")
                        + outboundGateFacts(activationId_, httpPort, attemptedHosts, elapsedMs));
                    const QString warning = tr(
                        "The outbound check could not be completed: this machine cannot reach the probe hosts directly either.");
                    outboundReachable_ = true;
                    setCheckpointStatus(CoreStartupCheckpointStatus::Warning, connectionStep, warning);
                    if (applySystemProxyAfterOutboundCheck()) {
                        // Only this branch's warning describes the local network rather than the
                        // node, so only this branch arms the retraction. Nothing else in the session
                        // can retract it: the health watch speaks for the node, and its own clear is
                        // never reached now that the node is known to be fine. Armed before the
                        // warning is published: setServerWarning syncs the UI synchronously, and
                        // that sync reads exitUnverified() to qualify the tray and title -- arming
                        // afterwards would publish one snapshot that still claims a verified exit,
                        // with no later sync guaranteed to correct it.
                        if (groupPlanRendered_ || !currentGroupMembers_.isEmpty()) {
                            // Group mode left the watch disarmed (the core switches members
                            // itself), but the retraction lives in the watchdog and only runs
                            // while it is active: without arming here, the waived sentence and
                            // exitUnverified() would stick for the whole session. Arming only
                            // on this branch keeps the suppression for a verified group start;
                            // once the exit is unverified, the watch is the right reporter.
                            healthWatch_->arm();
                        }
                        healthWatch_->notifyWaivedOutboundWarningShown();
                        // Set after the phase change, never before: setPhase(Proxying) clears the
                        // warning, because one left over from a previous core must not describe the
                        // core now running. Setting it first is how this line was lost.
                        setServerWarning(warning);
                        waivedOutboundWarning_ = warning;
                        clearChecklistAfterStableRun(CoreStartupCompletionOverlayDelayMs);
                        queryServerLocation(activeServerId);
                    }
                    return;
                }

                QString message = lastError.trimmed().isEmpty()
                    ? tr("Outbound connection unavailable.") : lastError;
                // Say what the failure *was*, not just that there was one. The same list of hosts
                // reads as three very different problems depending on its shape, and the user is
                // the one who has to act on it.
                switch (failureShape) {
                case OutboundFailureShape::CertificateMismatch:
                    message = tr("%1 The server certificate does not match the address.").arg(message);
                    break;
                case OutboundFailureShape::Unreachable:
                    message = tr("%1 The node could not be reached.").arg(message);
                    break;
                case OutboundFailureShape::TunnelBroken:
                    message = tr("%1 The tunnel was established but carries no traffic.").arg(message);
                    break;
                case OutboundFailureShape::Unknown:
                    break;
                }
                setCheckpointStatus(CoreStartupCheckpointStatus::Failed, connectionStep, message);
                failStartup(OperationResult::fail(message));
                return;
            }
            outboundReachable_ = true;
            setCheckpointStatus(CoreStartupCheckpointStatus::Passed, connectionStep,
                tr("Outbound connection is reachable."));
            emit logMessage(tr("Outbound check passed") + QStringLiteral(" | ")
                + outboundGateFacts(activationId_, httpPort, attemptedHosts, elapsedMs));
            if (applySystemProxyAfterOutboundCheck()) {
                clearChecklistAfterStableRun(CoreStartupCompletionOverlayDelayMs);
                queryServerLocation(activeServerId);
            }
        }, Qt::QueuedConnection);
    }, [this](QThread* worker) { trackBackgroundThread(worker); });
    thread->start();
}

// --- Tier 2: optional exit-location display ---

void ProxySession::queryServerLocation(const QString& serverIndexId)
{
    if (phase_ != Phase::Proxying || !deps_.mainCore.isRunning() || serverIndexId.trimmed().isEmpty()) {
        return;
    }
    const bool usesDedicatedProbe = currentServer_.configType != ConfigType::Custom;
    const int httpPort = OutboundLocationProbeService::resolveHttpPort(currentRequest_.config, usesDedicatedProbe);
    if (httpPort <= 0 || httpPort > 65535) {
        const QString message = tr("Location probe port is unavailable.");
        if (currentServerWarning_.isEmpty()) {
            setServerWarning(message);
        }
        emit logMessage(message);
        return;
    }
    emit logMessage(tr("Detecting outbound IP location") + QStringLiteral(" | ")
        + activationTag(activationId_));
    const std::weak_ptr<char> guard = lifetimeGuard_;
    const QString activeServerId = serverIndexId.trimmed();
    const qint64 startTime = coreStartTime_;
    QThread* thread = launchBackgroundThread([this, guard, activeServerId, httpPort, startTime]() {
        // Structured rather than the formatted string: the country code is what the window's
        // "fix location from exit" action needs, and re-parsing the emoji out of the display
        // string is exactly the kind of coupling the structured probe exists to avoid.
        QElapsedTimer probeTimer;
        probeTimer.start();
        const OutboundLocationDetails details = deps_.locationProbe.probeStructured(httpPort);
        const qint64 elapsedMs = probeTimer.elapsed();
        const QString location = details.location;
        const QString countryCode = details.countryCode;
        const QString lastError = details.error;
        QMetaObject::invokeMethod(this, [this, guard, activeServerId, location, countryCode, lastError, startTime, elapsedMs]() {
            // A display result is never allowed to cancel an activation, but a
            // discarded one is named: "Detecting outbound IP location" as the
            // last log line used to prove nothing about the probe, because
            // success, failure and every discard were silent or ambiguous.
            // One line per probe, whichever way it ends.
            const auto discard = [this, elapsedMs](const QString& reason) {
                emit logMessage(tr("Outbound location result discarded: %1.").arg(reason)
                    + QStringLiteral(" | ")
                    + outboundGateFacts(activationId_, 0, 0, elapsedMs));
            };
            if (guard.expired()) {
                return;
            }
            if (shuttingDown_.load()) {
                discard(tr("the session is shutting down"));
                return;
            }
            if (phase_ != Phase::Proxying) {
                discard(tr("the session is no longer proxying"));
                return;
            }
            if (!deps_.mainCore.isRunning()) {
                discard(tr("the core is no longer running"));
                return;
            }
            if (coreStartTime_ != startTime) {
                discard(tr("the core was restarted"));
                return;
            }
            if (!activationStillOwns(activeServerId)) {
                discard(tr("the active server changed"));
                return;
            }
            setServerLocation(location, countryCode);
            // The location signal may synchronously stop or switch the session.
            if (phase_ != Phase::Proxying || coreStartTime_ != startTime
                || !activationStillOwns(activeServerId)) {
                discard(tr("the session changed while reporting the location"));
                return;
            }
            if (currentServerLocation_.isEmpty()) {
                const QString message = lastError.trimmed().isEmpty()
                    ? tr("Outbound location unavailable.") : lastError;
                // A location warning must not replace a stronger health-watch warning.
                if (currentServerWarning_.isEmpty()) {
                    setServerWarning(message);
                }
                emit logMessage(message + QStringLiteral(" | ")
                    + outboundGateFacts(activationId_, 0, 0, elapsedMs));
            } else {
                emit logMessage(tr("Outbound location detected: %1").arg(currentServerLocation_)
                    + QStringLiteral(" | ")
                    + outboundGateFacts(activationId_, 0, 0, elapsedMs));
            }
        }, Qt::QueuedConnection);
    }, [this](QThread* worker) { trackBackgroundThread(worker); });
    thread->start();
}

bool ProxySession::applySystemProxyAfterOutboundCheck()
{
    const QString proxyStep = tr("Apply system proxy");
    const SystemProxyMode configuredMode = normalizeSystemProxyMode(currentRequest_.config.sysProxyType);

    if (configuredMode != SystemProxyMode::ForcedChange) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, proxyStep,
            QCoreApplication::translate("ProxySession", "Global system proxy mode is not enabled."));
        failStartup(OperationResult::fail(QCoreApplication::translate("ProxySession", "Global system proxy mode is not enabled.")));
        return false;
    }

    // Capture before the first write, and only once per session: from here on the registry holds
    // our port, so a second capture would record our own value as "what the user had". The
    // snapshot is also what makes a later failure able to put the user's proxy back instead of
    // deleting it.
    const SystemProxySnapshot captured =
        deps_.activationCoordinator.ensureSystemProxySnapshotCaptured();

    setPhase(Phase::ApplySystemProxy);
    setCheckpointStatus(CoreStartupCheckpointStatus::Started, proxyStep,
        QCoreApplication::translate("ProxySession", "Applying Global system proxy."));
    const bool proxyUpdated = updateSystemProxyMode(SystemProxyMode::ForcedChange);
    if (!proxyUpdated) {
        setCheckpointStatus(CoreStartupCheckpointStatus::Failed, proxyStep,
            QCoreApplication::translate("ProxySession", "Failed to apply the configured Global system proxy."));
        // A write that failed half-way is still our doing. Put back what the capture saw rather
        // than leaving the registry between two states.
        if (isRestorableSystemProxySnapshot(captured)) {
            deps_.activationCoordinator.restoreSystemProxySnapshot(captured);
        }
        failStartup(OperationResult::fail(
            QCoreApplication::translate("ProxySession", "Failed to apply the configured Global system proxy after starting the core.")));
        emit statusSyncRequested();
        return false;
    }
    setCheckpointStatus(CoreStartupCheckpointStatus::Passed, proxyStep,
        QCoreApplication::translate("ProxySession", "Global system proxy is active."));
    managedSystemProxyActive_ = true;

    finishActivation();
    emit statusSyncRequested();
    return true;
}

// --- Stop flow ---

void ProxySession::stopInternal(bool immediate, bool clearPostStopAction)
{
    const bool keepChecklist = checklist_.consumeKeepOnNextStop();
    const bool checklistVisible = checklist_.visible();
    const bool coreStopPending = !immediate && deps_.mainCore.isRunning();
    setPhase(coreStopPending ? Phase::Stopping : Phase::Stopped);

    const bool hasRestartOrSwitchPending = !clearPostStopAction
        && (std::holds_alternative<PostStop::Restart>(postStopAction_)
            || std::holds_alternative<PostStop::SwitchDefaultServer>(postStopAction_));
    // A plain stop is the user saying "done with this session" -- from the
    // toolbar or the tray menu alike -- so a checklist overlay still on the
    // main window (a startup failure kept for dismissal) goes with it
    // instead of outliving the session it describes. Restart/switch stops
    // keep it: the next attempt reuses the overlay. keepChecklist only
    // guards the internal failure stop, which never reaches this path.
    if (clearPostStopAction
        || (!checklistVisible && !hasRestartOrSwitchPending && !keepChecklist)) {
        clearChecklist();
    }
    clearServerLocation();
    cancelPendingCoreRestarts();
    // A stop of the user's supersedes a restart this session had already decided on: bumping the
    // token is what scheduleCoreStartAfterStop()'s timer re-reads. The two cancelPendingCoreRestarts()
    // callers that follow a failure (cleanupAfterFailedStartup, beginStartupAttempt) bump it too.
    ++pendingResumeId_;

    if (tunCleanupState_ == TunCleanupState::CleaningThenResume) {
        setTunCleanupState(TunCleanupState::Cleaning);
    }
    if (clearPostStopAction) {
        // A plain stop also supersedes a core-update stop still waiting to
        // resume -- including one whose post-stop action was already
        // consumed and whose TUN cleanup is still running, which is why
        // this goes through the pending flag and not only the action.
        supersedePendingCoreUpdateStop();
        postStopAction_ = std::monostate{};
    }
    clearAppliedProxyAfterStopped();
    if (clearPostStopAction) {
        // The plain-stop contract: even a failed undo drops the claim. The user asked for
        // hands-off, and the retry belongs to the next launch's recovery -- the snapshot
        // survives a failed restore, which is exactly what makes that retry possible.
        // stopForCoreUpdate keeps the claim, because a core restart is about to redo the undo.
        managedSystemProxyActive_ = false;
        clearProxyStateAfterStopped();
    }

    skipTunCleanupOnNextCoreExit_ = immediate
        && shouldCleanupTunAfterCoreStop(deps_.environment.isWindowsPlatform(), coreTunEnabledAtStart_);
    const bool cleanupTunSynchronously = skipTunCleanupOnNextCoreExit_;

    deps_.mainCore.stop(immediate);
    stopAuxiliaryCore(true);

    if (cleanupTunSynchronously) {
        // Exit path: the synchronous removal can wait 32s for the adapter
        // to disappear, freezing shutdown (and Windows may kill the process
        // first anyway). Fire it asynchronously; a leftover adapter is
        // removed by the next launch's pre-start cleanup.
        setTunCleanupState(TunCleanupState::Idle);
        removeStaleTunAdapterAsync([this](const OperationResult& result) {
            emit logMessage(result.message);
        });
    }
    cancelActivation();
    emit statusSyncRequested();
    if (!deps_.mainCore.isRunning() && clearPostStopAction && !cleanupTunSynchronously) {
        // Core already dead (e.g. stop pressed during crash-restart delay):
        // no exit event will arrive to clean TUN or announce stopped.
        if (shouldCleanupTunAfterCoreStop(
                deps_.environment.isWindowsPlatform(), coreTunEnabledAtStart_)
            && tunCleanupState_ == TunCleanupState::Idle) {
            setTunCleanupState(TunCleanupState::Cleaning);
            removeStaleTunAdapterAsync([this](const OperationResult& result) {
                setTunCleanupState(TunCleanupState::Idle);
                emit logMessage(result.message);
            });
        }
        coreTunEnabledAtStart_ = false;
        emit stopped();
    }
}

void ProxySession::handleCoreExited(int exitCode, int status, bool stopRequested, bool auxiliary)
{
    // Read before the main-core branch below moves the phase to Stopped: the early-exit
    // diagnostic needs to know how far the activation had got when the core went away.
    const Phase phaseAtExit = phase_;
    if (!auxiliary) {
        // The session the sidecar served is gone; a pending auxiliary restart
        // must not relaunch it behind the main core's exit handling.
        cancelAuxiliaryRecovery();
        setPhase(Phase::Stopped);
        if (std::holds_alternative<std::monostate>(postStopAction_)) {
            cancelActivation();
        }
        if (stopRequested && !checklist_.visible()) {
            clearChecklist();
        }
    }

    const bool cleanupTunAfterStop = !auxiliary && shouldCleanupTunAfterCoreStop(
        deps_.environment.isWindowsPlatform(),
        coreTunEnabledAtStart_);
    const bool tunEnabledAtCoreExit = !auxiliary && coreTunEnabledAtStart_;
    const bool tunAdapterConflictDetected = !auxiliary && coreTunAdapterConflictDetected_;
    const bool cleanupAlreadyHandledOnImmediateStop = !auxiliary && skipTunCleanupOnNextCoreExit_;
    if (!auxiliary) {
        coreTunEnabledAtStart_ = false;
        coreTunAdapterConflictDetected_ = false;
        skipTunCleanupOnNextCoreExit_ = false;
    }

    const auto* pendingRestart = std::get_if<PostStop::Restart>(&postStopAction_);
    const auto* pendingSwitch = std::get_if<PostStop::SwitchDefaultServer>(&postStopAction_);
    const bool switchAfterStop = !auxiliary
        && stopRequested
        && pendingSwitch != nullptr;
    const bool restartAfterStop = !auxiliary && stopRequested && pendingRestart != nullptr && !switchAfterStop;
    const bool coreUpdateAfterStop = !auxiliary
        && stopRequested
        && std::holds_alternative<PostStop::CoreUpdate>(postStopAction_);
    const bool restartShowOverlay = pendingRestart != nullptr ? pendingRestart->showStartupOverlay : false;
    const QString switchIndexId = pendingSwitch != nullptr ? pendingSwitch->indexId : QString{};
    const bool switchEnableTun = pendingSwitch != nullptr && pendingSwitch->enableTun;
    const bool switchShowOverlay = pendingSwitch != nullptr && pendingSwitch->showStartupOverlay;
    if (restartAfterStop || switchAfterStop || coreUpdateAfterStop) {
        postStopAction_ = std::monostate{};
    }
    if (!auxiliary && coreUpdateStopPending_ && !coreUpdateAfterStop) {
        // The core exited without the stop the update asked for -- it
        // crashed while stopping, or another stop/switch already replaced
        // the post-stop action. No resume is coming for this stop, and the
        // crash-restart policy below may bring the core back, so the update
        // waiting on it is superseded now rather than at its timeout.
        supersedePendingCoreUpdateStop();
    }
    if (!auxiliary) {
        clearAppliedProxyAfterStopped();
    }

    emit statusSyncRequested();
    if (cleanupAlreadyHandledOnImmediateStop) {
        emit stopped();
        return;
    }

    if (cleanupTunAfterStop && stopRequested) {
        if (tunCleanupState_ != TunCleanupState::Idle) {
            emit stopped();
            if (coreUpdateAfterStop && coreUpdateStopPending_) {
                // Another cleanup is already running and this stop will not
                // get a completion callback of its own. The core has exited,
                // which is all the install was waiting for, so resume the
                // update now instead of leaving it to its stop-wait timeout.
                coreUpdateStopPending_ = false;
                if (!shuttingDown_.load()) {
                    emit coreUpdateResumeRequested();
                }
            }
            return;
        }

        setTunCleanupState(TunCleanupState::Cleaning);
        removeStaleTunAdapterAsync([this,
                                    coreUpdateAfterStop,
                                    switchAfterStop,
                                    switchIndexId,
                                    switchEnableTun,
                                    switchShowOverlay,
                                    restartAfterStop,
                                    restartShowOverlay](const OperationResult& result) {
            setTunCleanupState(TunCleanupState::Idle);
            emit logMessage(result.message);
            if (coreUpdateAfterStop && coreUpdateStopPending_) {
                // The resume is sent even when the cleanup failed: the core
                // has exited, which is what the install was waiting for,
                // and a leftover TUN adapter does not block replacing the
                // core files -- the restart after the install re-runs the
                // pre-start cleanup. Withholding the resume on failure
                // left the update waiting out its full stop-wait timeout
                // with the core down. The pending flag is re-read here
                // because a user stop during the cleanup supersedes the
                // update, and its resume must not arrive afterwards.
                coreUpdateStopPending_ = false;
                if (!shuttingDown_.load()) {
                    emit coreUpdateResumeRequested();
                }
                return;
            }
            if (shouldRunPostStopActionAfterTunCleanup(result.success, switchAfterStop, shuttingDown_.load())) {
                emit serverSwitchResumeRequested(switchIndexId, switchEnableTun, switchShowOverlay);
                return;
            }
            if (shouldRunPostStopActionAfterTunCleanup(result.success, restartAfterStop, shuttingDown_.load())) {
                scheduleCoreStartAfterStop(restartShowOverlay);
            }
        });
        if (shuttingDown_.load() || stopRequested) {
            emit stopped();
            return;
        }
    } else if (coreUpdateAfterStop && coreUpdateStopPending_) {
        coreUpdateStopPending_ = false;
        if (!shuttingDown_.load()) {
            emit coreUpdateResumeRequested();
        }
    } else if (switchAfterStop && !shuttingDown_.load()) {
        emit serverSwitchResumeRequested(switchIndexId, switchEnableTun, switchShowOverlay);
    } else if (restartAfterStop && !shuttingDown_.load()) {
        scheduleCoreStartAfterStop(restartShowOverlay);
    }

    if (shuttingDown_.load() || stopRequested) {
        emit stopped();
        return;
    }

    // A TUN adapter conflict is a known, retried cause of its own; the config is not suspect.
    if (!tunAdapterConflictDetected && failStartupIfCoreConfigRejected(phaseAtExit, auxiliary)) {
        return;
    }

    const QProcess::ExitStatus exitStatus = static_cast<QProcess::ExitStatus>(status);
    // Each core's stable-run reset is measured from its own start: the
    // sidecar's age is not the session's, and measuring it from the main
    // core's start would reset its budget on every death after the first
    // minute, making recovery retries unbounded.
    const qint64 startedAt = auxiliary ? auxiliaryStartTime_ : coreStartTime_;
    const qint64 runDuration = startedAt > 0
        ? (QDateTime::currentMSecsSinceEpoch() - startedAt)
        : 0;
    const ProxyCrashRestartPolicy::Decision restartDecision = crashRestartPolicy_.decide(
        exitCode,
        exitStatus,
        auxiliary,
        deps_.environment.isWindowsPlatform(),
        tunEnabledAtCoreExit,
        tunAdapterConflictDetected,
        runDuration);

    // Restart is disabled: the session is over. Both branches below end there, so they share one
    // exit rather than each spelling out the same four steps -- and, before this, they did not.
    // The auxiliary core took a third shape: it still ran the whole exit, undo included, and then
    // announced `stopped` *and* `failed`, so two handlers finished one teardown.
    //
    // One event, never two. `failed` is the whole report of a session that cannot come back; the
    // coordinator closes the teardown on it (and on `stopped`, which the exits that schedule it
    // send close behind). Which core died does not change what the caller has to do.
    if (restartDecision.action == ProxyCrashRestartPolicy::Action::DisableAfterTunConflict
        || restartDecision.action == ProxyCrashRestartPolicy::Action::DisableRestart) {
        if (auxiliary && phase_ == Phase::Proxying && deps_.mainCore.isRunning()) {
            // The sidecar's budget is spent but the session is not: the main
            // core still proxies, so ending the session would take a working
            // proxy down with the TUN path. Escalate instead -- persistent
            // warning plus the intervention prompt -- and stop the sidecar
            // cleanly. Whether TUN traffic blackholes or falls back direct
            // while the adapter is gone is platform behavior this code cannot
            // promise; the prompt says TUN is down, not that it is safe.
            escalateAuxiliaryRecoveryFailure(restartDecision.message);
            return;
        }
        emit logMessage(restartDecision.message);
        if (auxiliary) {
            // The main core is still running into a dead TUN relay; ending
            // the session means stopping it too, or traffic black-holes
            // behind a Proxying UI.
            setPhase(Phase::Stopped);
            cancelActivation();
            clearAppliedProxyAfterStopped();
            deps_.mainCore.stop(true);
        }
        if (shouldCleanupTunAfterCoreStop(
                deps_.environment.isWindowsPlatform(), coreTunEnabledAtStart_ || tunEnabledAtCoreExit)
            && tunCleanupState_ == TunCleanupState::Idle) {
            setTunCleanupState(TunCleanupState::Cleaning);
            removeStaleTunAdapterAsync([this](const OperationResult& result) {
                setTunCleanupState(TunCleanupState::Idle);
                emit logMessage(result.message);
            });
        }
        coreTunEnabledAtStart_ = false;
        // Forget like a failed startup: the exit above already ran its undo, and nothing will be
        // around to retry a write that failed.
        managedSystemProxyActive_ = false;
        clearProxyStateAfterStopped();
        // The main core will never come back, so a TUN sidecar left running would
        // keep intercepting traffic for a core that is gone. Only Xray declares a
        // sidecar, so this is a no-op for the other cores -- and a no-op for the
        // auxiliary's own budget, whose core already exited.
        stopAuxiliaryCore(false);
        emit statusSyncRequested();
        // One event, never two: failed is the whole report, and the host's
        // failed handler already restores terminal proxy and the rest of the
        // session-scoped state (idempotently with the stopped handler).
        emit failed(restartDecision.message, QString());
        return;
    }

    if (restartDecision.action == ProxyCrashRestartPolicy::Action::ScheduleRestart
        && auxiliary
        && phase_ == Phase::Proxying
        && deps_.mainCore.isRunning()) {
        // The user enabled this node expecting it to work, so a sidecar death
        // mid-session is recovered automatically and said out loud while it
        // is down. Only the sidecar restarts, with the same generated TUN
        // config: a full startInternal is refused while the main core runs,
        // which is what made the previously scheduled restart a no-op that
        // left TUN traffic down behind a green health check.
        emit logMessage(restartDecision.message);
        auxiliaryRecoveryActive_ = true;
        auxiliaryRecoveryWarning_ =
            tr("Auxiliary core stopped; TUN traffic is down. Restarting it automatically...");
        // A sidecar warning must not replace a stronger health-watch warning.
        if (currentServerWarning_.isEmpty()) {
            setServerWarning(auxiliaryRecoveryWarning_);
        }
        emit statusSyncRequested();
        scheduleAuxiliaryRestart(restartDecision.delayMs);
        return;
    }

    scheduleCoreRestart(restartDecision.message, restartDecision.auxiliary, restartDecision.delayMs);
}

bool ProxySession::failStartupIfCoreConfigRejected(Phase phaseAtExit, bool auxiliary)
{
    if (!isCoreConfigDiagnosablePhase(phaseAtExit)) {
        return false;
    }
    const std::optional<StartupConfigCheckTarget> target =
        auxiliary ? auxiliaryConfigCheckTarget_ : mainConfigCheckTarget_;
    if (!target.has_value()) {
        return false;
    }

    // Failure path only, so the synchronous run is paid once per broken start instead of once
    // per start. The core already printed its own reason to the log; the check puts the same
    // reason on the checklist and stops the crash-restart loop a rejected config would
    // otherwise go through.
    const OperationResult check = coreConfigCheck_
        ? coreConfigCheck_(target->coreInfo, target->configPath)
        : validateCoreConfigBeforeStart(target->coreInfo, target->configPath);
    activationTiming_.mark(QStringLiteral("config-diagnostic"));
    if (check.success) {
        return false;
    }

    const QString step = auxiliary ? tr("Start TUN runtime") : tr("Validate core config");
    setCheckpointStatus(CoreStartupCheckpointStatus::Failed, step, check.message);
    failStartup(check);
    return true;
}

// Resuming an internal restart after a stop of our own. The delay exists because the old core has
// to be gone before the new one can bind, and a user can press Stop inside it -- so the timer
// carries a token and gives way to a stop that arrives while it is armed. `startInternal()` cannot
// be the only guard: it skips the shutdown where the phase reads Stopping, and a core that is
// already gone no longer blocks it, so a stop landing in the gap resumed the session anyway
// (issue #14, item 2).
void ProxySession::scheduleCoreStartAfterStop(bool showStartupOverlay)
{
    const quint64 resumeId = ++pendingResumeId_;
    QTimer::singleShot(50, this, [this, showStartupOverlay, resumeId]() {
        if (shuttingDown_.load() || resumeId != pendingResumeId_) {
            return;
        }
        startInternal(false, false, showStartupOverlay);
    });
}

void ProxySession::clearAppliedProxyAfterStopped()
{
    outboundReachable_ = false;
    const bool systemProxyEnabled = deps_.activationCoordinator.isSystemProxyEnabled();
    const bool snapshotRestorable =
        isRestorableSystemProxySnapshot(deps_.activationCoordinator.capturedSystemProxySnapshot());

    // Same ownership rule as a failed startup. `systemProxyEnabled` is still consulted, but only
    // so that a proxy something *else* already turned off is not written back over -- it is an
    // AND with ownership, never a substitute for it.
    switch (decideStopProxyAction(
        managedSystemProxyActive_, systemProxyEnabled, snapshotRestorable)) {
    case FailedStartupProxyAction::LeaveAlone:
        return;
    case FailedStartupProxyAction::Restore:
    case FailedStartupProxyAction::Clear:
        if (undoSystemProxyChange(SystemProxyUndoTrigger::CoreStopped)) {
            managedSystemProxyActive_ = false;
        }
        return;
    }
}

void ProxySession::clearProxyStateAfterStopped()
{
    // Ownership is deliberately not touched here: the three callers decide it explicitly,
    // because their intents differ (a dead session forgets, a plain stop hands off) and a
    // state-cleanup helper must not be the place where that decision hides.
    outboundReachable_ = false;
    currentServer_ = {};
    currentGroupLocationId_.clear();
    currentGroupMembers_.clear();
    currentServerLocation_.clear();
    currentServerWarning_.clear();
    healthWatch_->notifyFreshActivation();
}
// --- TUN cleanup ---

void ProxySession::setTunCleanupState(TunCleanupState state)
{
    tunCleanupState_ = state;
}

void ProxySession::removeStaleTunAdapterAsync(const std::function<void(const OperationResult&)>& completion)
{
    // The wait has no timeout, by design -- killing a half-removed adapter
    // helps nobody -- so its start and finish are the only evidence a stall
    // report can offer. One line each, with the elapsed time on the finish.
    emit logMessage(tr("TUN adapter cleanup started.")
        + QStringLiteral(" | ") + activationTag(activationId_));
    const std::weak_ptr<char> guard = lifetimeGuard_;
    QThread* thread = launchBackgroundThread([this, completion, guard]() {
        QElapsedTimer cleanupTimer;
        cleanupTimer.start();
        const OperationResult result = deps_.environment.removeStaleTunAdapter();
        const qint64 elapsedMs = cleanupTimer.elapsed();
        QMetaObject::invokeMethod(this, [this, completion, result, guard, elapsedMs]() {
            if (guard.expired()) {
                return;
            }
            emit logMessage(tr("TUN adapter cleanup finished in %1 ms (success=%2).")
                                .arg(elapsedMs)
                                .arg(result.success ? QStringLiteral("true") : QStringLiteral("false"))
                + QStringLiteral(" | ") + activationTag(activationId_));
            if (completion) {
                completion(result);
            }
        }, Qt::QueuedConnection);
    }, [this](QThread* worker) { trackBackgroundThread(worker); });
    thread->start();
}

void ProxySession::removeStaleTunAdapter()
{
    QElapsedTimer cleanupTimer;
    cleanupTimer.start();
    const OperationResult result = deps_.environment.removeStaleTunAdapter();
    emit logMessage(tr("TUN adapter cleanup finished in %1 ms (success=%2).")
                        .arg(cleanupTimer.elapsed())
                        .arg(result.success ? QStringLiteral("true") : QStringLiteral("false"))
        + QStringLiteral(" | ") + activationTag(activationId_));
    emit logMessage(result.message);
}

void ProxySession::stopAuxiliaryCore(bool immediate)
{
    deps_.auxiliaryCore.stop(immediate);
}

// --- Crash restart ---

void ProxySession::regenerateControlEndpoint()
{
    if (!currentRequest_.controlEndpoint.has_value()) {
        return;
    }
    const Config& config = currentRequest_.config;
    const LoopbackControlEndpoint::Endpoint fresh = LoopbackControlEndpoint::generate(
        {LocalInboundPorts::httpPort(config),
         effectiveLocalPort(config.localPort),
         LocalInboundPorts::locationProbePort(config),
         currentRequest_.controlEndpoint->port});
    if (fresh.isValid()) {
        currentRequest_.controlEndpoint = fresh;
    }
}

void ProxySession::scheduleCoreRestart(const QString& reason, bool auxiliary, int delayMs)
{
    if (shuttingDown_.load()) {
        return;
    }
    if (!reason.isEmpty()) {
        emit logMessage(reason);
    }
    QTimer*& slot = auxiliary ? auxiliaryRestartTimer_ : coreRestartTimer_;
    if (slot == nullptr) {
        slot = new QTimer(this);
        slot->setSingleShot(true);
        QObject::connect(slot, &QTimer::timeout, this, [this, auxiliary]() {
            if (shuttingDown_.load()) {
                return;
            }
            if (!auxiliary) {
                // The control port is probed, not reserved: a squatter
                // winning the race can be why the core just died, so the
                // retry gets a fresh endpoint instead of dying on the
                // same port up to the crash-restart ceiling.
                regenerateControlEndpoint();
            }

            if (!auxiliary && currentRequest_.config.tun().tunModeItem.enableTun) {
                if (tunCleanupState_ != TunCleanupState::Idle) {
                    return;
                }

                setTunCleanupState(TunCleanupState::Cleaning);
                removeStaleTunAdapterAsync([this](const OperationResult& result) {
                    setTunCleanupState(TunCleanupState::Idle);
                    emit logMessage(result.message);
                    if (shouldResumeCoreStartAfterTunCleanup(
                            result.success,
                            true,
                            shuttingDown_.load(),
                            phase_ == Phase::Stopping)) {
                        if (!checklist_.isEmpty()) {
                            setCheckpointStatus(
                                CoreStartupCheckpointStatus::Passed,
                                tr("Environment cleanup"),
                                result.message);
                        }
                        // The crash-restart continuation: keeps the budget it is spending.
                        startInternal(true, true, false, /*crashRestartContinuation=*/true);
                    }
                });
                return;
            }

            if (auxiliary) {
                // Reaching here means the sidecar died outside Proxying (a death
                // while the session was up is recovered auxiliary-only, without
                // touching the main core), so there is no live session to keep:
                // restart the whole thing. With the main core still up,
                // startInternal would be rejected as an overlapping start and TUN
                // would keep pointing at a dead relay, so go through the
                // post-stop path; with it already gone there is no exit event to
                // resume from, and a direct start is the only way back.
                emit logMessage(QCoreApplication::translate("ProxySession",
                    "TUN relay core exited; restarting the whole session."));
                if (deps_.mainCore.isRunning()) {
                    postStopAction_ = PostStop::Restart{false};
                    stopInternal(false, false);
                } else {
                    startInternal(false, false, false, /*crashRestartContinuation=*/true);
                }
                return;
            }
            startInternal(false, false, false, /*crashRestartContinuation=*/true);
        });
    }
    slot->start(delayMs);
}

void ProxySession::cancelPendingCoreRestarts()
{
    if (coreRestartTimer_ != nullptr) {
        coreRestartTimer_->stop();
    }
    if (auxiliaryRestartTimer_ != nullptr) {
        auxiliaryRestartTimer_->stop();
    }
    cancelAuxiliaryRecovery();
}

void ProxySession::cancelAuxiliaryRecovery()
{
    ++auxiliaryRecoveryGeneration_;
    if (auxiliaryRecoveryTimer_ != nullptr) {
        auxiliaryRecoveryTimer_->stop();
    }
    auxiliaryRecoveryActive_ = false;
    auxiliaryRecoveryWarning_.clear();
}

void ProxySession::scheduleAuxiliaryRestart(int delayMs)
{
    if (shuttingDown_.load()) {
        return;
    }
    if (auxiliaryRecoveryTimer_ == nullptr) {
        auxiliaryRecoveryTimer_ = new QTimer(this);
        auxiliaryRecoveryTimer_->setSingleShot(true);
        QObject::connect(auxiliaryRecoveryTimer_, &QTimer::timeout, this, [this]() {
            attemptAuxiliaryRestart(auxiliaryRecoveryGeneration_);
        });
    }
    auxiliaryRecoveryTimer_->start(delayMs);
}

void ProxySession::attemptAuxiliaryRestart(quint64 generation)
{
    if (shuttingDown_.load() || generation != auxiliaryRecoveryGeneration_
        || !auxiliaryRecoveryActive_) {
        return;
    }
    if (phase_ != Phase::Proxying || !deps_.mainCore.isRunning()) {
        // The session moved on (stop, switch, main-core death) while the
        // retry was armed; that path owns the sidecar now.
        cancelAuxiliaryRecovery();
        return;
    }
    if (!auxiliaryLaunchTarget_.has_value()) {
        escalateAuxiliaryRecoveryFailure(
            tr("The auxiliary core cannot be restarted automatically: its launch configuration is no longer available."));
        return;
    }

    // The dead sidecar may have left its adapter behind; remove it before
    // relaunching, the same order a fresh activation uses. The wait is the
    // bounded-diagnostic one: start and finish are logged, and a stop or
    // switch during it retires this attempt through the generation.
    setTunCleanupState(TunCleanupState::Cleaning);
    removeStaleTunAdapterAsync([this, generation](const OperationResult& cleanupResult) {
        setTunCleanupState(TunCleanupState::Idle);
        if (shuttingDown_.load() || generation != auxiliaryRecoveryGeneration_
            || !auxiliaryRecoveryActive_) {
            return;
        }
        if (phase_ != Phase::Proxying || !deps_.mainCore.isRunning()) {
            cancelAuxiliaryRecovery();
            return;
        }
        if (!cleanupResult.success) {
            const ProxyCrashRestartPolicy::Decision decision =
                crashRestartPolicy_.decideAuxiliaryRecoveryFailure(
                    tr("TUN adapter cleanup failed before the auxiliary core could restart."));
            emit logMessage(decision.message);
            if (decision.action == ProxyCrashRestartPolicy::Action::ScheduleRestart) {
                scheduleAuxiliaryRestart(decision.delayMs);
            } else {
                escalateAuxiliaryRecoveryFailure(decision.message);
            }
            return;
        }
        if (!auxiliaryLaunchTarget_.has_value()) {
            escalateAuxiliaryRecoveryFailure(
                tr("The auxiliary core cannot be restarted automatically: its launch configuration is no longer available."));
            return;
        }

        const StartupConfigCheckTarget target = *auxiliaryLaunchTarget_;
        const OperationResult startResult = deps_.auxiliaryCore.start(
            target.coreInfo, target.configPath,
            [this](const QString& line) { emit auxiliaryCoreOutput(line); },
            [this, generation](const QString&) {
                if (generation != auxiliaryRecoveryGeneration_ || !auxiliaryRecoveryActive_) {
                    return;
                }
                auxiliaryRecoveryActive_ = false;
                emit logMessage(tr("Auxiliary core restarted; TUN traffic is back.")
                    + QStringLiteral(" | ") + activationTag(activationId_));
                if (currentServerWarning_ == auxiliaryRecoveryWarning_) {
                    setServerWarning(QString());
                }
                auxiliaryRecoveryWarning_.clear();
                emit statusSyncRequested();
            },
            [](const QString&) {},
            [this](int code, QProcess::ExitStatus st, bool stopped) {
                handleCoreExited(code, static_cast<int>(st), stopped, true);
            });
        if (!startResult.success) {
            const ProxyCrashRestartPolicy::Decision decision =
                crashRestartPolicy_.decideAuxiliaryRecoveryFailure(
                    tr("The auxiliary core failed to restart: %1").arg(startResult.message));
            emit logMessage(decision.message);
            if (decision.action == ProxyCrashRestartPolicy::Action::ScheduleRestart) {
                scheduleAuxiliaryRestart(decision.delayMs);
            } else {
                escalateAuxiliaryRecoveryFailure(decision.message);
            }
            return;
        }
        auxiliaryStartTime_ = QDateTime::currentMSecsSinceEpoch();
    });
}

void ProxySession::escalateAuxiliaryRecoveryFailure(const QString& message)
{
    cancelAuxiliaryRecovery();
    // Stop the sidecar cleanly so nothing half-running keeps intercepting
    // traffic for a TUN path that is declared down. The main core and the
    // system proxy stay up: they still work, and taking them down would
    // punish the user for a sidecar they cannot fix from here.
    stopAuxiliaryCore(false);
    const QString warning = tr(
        "Auxiliary core stopped and could not be restarted automatically; TUN traffic is down. Restart the proxy or check the node.");
    setServerWarning(warning);
    emit logMessage(message);
    emit logMessage(warning + QStringLiteral(" | ") + activationTag(activationId_));
    emit statusSyncRequested();
    emit auxiliaryRecoveryFailed(warning);
}

// --- Node health watch --- lives in ProxyHealthWatchdog (a QObject child of this session).

// --- Server location ---

void ProxySession::setServerLocation(QString location, QString countryCode)
{
    location = location.trimmed();
    countryCode = countryCode.trimmed().toUpper();
    if (currentServerLocation_ == location && currentServerCountryCode_ == countryCode) {
        return;
    }
    currentServerLocation_ = std::move(location);
    currentServerCountryCode_ = std::move(countryCode);
    emit serverLocationChanged(currentServerLocation_, currentServerCountryCode_);
    emit statusSyncRequested();
}

void ProxySession::setServerWarning(QString warning)
{
    warning = warning.trimmed();
    if (currentServerWarning_ == warning) {
        return;
    }
    currentServerWarning_ = std::move(warning);
    emit statusSyncRequested();
}

void ProxySession::clearServerLocation()
{
    if (currentServerLocation_.isEmpty() && currentServerCountryCode_.isEmpty() && currentServerWarning_.isEmpty()) {
        return;
    }
    currentServerLocation_.clear();
    currentServerCountryCode_.clear();
    currentServerWarning_.clear();
    emit statusSyncRequested();
}

// --- Utilities ---

bool ProxySession::updateSystemProxyMode(SystemProxyMode mode) const
{
    return deps_.activationCoordinator.updateSystemProxyMode(mode);
}

// Puts the user's own proxy settings back, or clears when there is nothing to put back.
//
// `trigger` selects which pair of sentences the panel shows, rather than being spliced into one.
// Whole sentences are what the translation file carries: a "%1" that receives an English phrase
// cannot be translated into Chinese word order, so a fragment would ship as half-translated text.
// Returns false when the registry write failed; the caller decides what to do about it.
bool ProxySession::undoSystemProxyChange(SystemProxyUndoTrigger trigger)
{
    const SystemProxySnapshot snapshot = deps_.activationCoordinator.capturedSystemProxySnapshot();
    if (isRestorableSystemProxySnapshot(snapshot)) {
        const bool restored = deps_.activationCoordinator.restoreSystemProxySnapshot(snapshot);
        if (restored) {
            emit logMessage(trigger == SystemProxyUndoTrigger::CoreStopped
                ? tr("System proxy restored because the core stopped.")
                : tr("System proxy restored because core startup failed."));
        } else {
            emit logMessage(trigger == SystemProxyUndoTrigger::CoreStopped
                ? tr("Failed to restore the system proxy after the core stopped.")
                : tr("Failed to restore the system proxy after core startup failed."));
            // The snapshot survives a failed restore, so the next launch's recovery is the retry.
            emit systemProxyUndoFailed(
                tr("Failed to restore your system proxy. It will be retried on the next launch."));
        }
        return restored;
    }

    const bool cleared = updateSystemProxyMode(SystemProxyMode::ForcedClear);
    if (cleared) {
        emit logMessage(trigger == SystemProxyUndoTrigger::CoreStopped
            ? tr("System proxy disabled because the core stopped.")
            : tr("System proxy disabled because core startup failed."));
    } else {
        emit logMessage(trigger == SystemProxyUndoTrigger::CoreStopped
            ? tr("Failed to disable system proxy after the core stopped.")
            : tr("Failed to disable system proxy after core startup failed."));
        // No snapshot survived to this branch, so nothing retries: the registry keeps pointing
        // wherever it pointed, and the user is the one who can change that.
        emit systemProxyUndoFailed(
            tr("Failed to turn off the system proxy; it may still point at this app. Turn it off manually."));
    }
    return cleared;
}

void ProxySession::trackBackgroundThread(QThread* thread)
{
    backgroundThreads_.track(thread);
}
