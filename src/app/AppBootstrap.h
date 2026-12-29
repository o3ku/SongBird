#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

#include <QList>
#include <QPointer>
#include <QString>
#include <QStringList>

#include "appcore/BackgroundTaskCoordinator.h"
#include "common/CoreLogAggregator.h"
#include "common/LogSeverity.h"
#include "common/OperationResult.h"
#include "common/SystemProxyMode.h"
#include "domain/models/RuntimeState.h"
#include "domain/models/Config.h"
#include "common/LoopbackControlEndpoint.h"
#include "runtime/CoreInfo.h"
#include "runtime/GroupPlan.h"
#include "services/ExportService.h"

class ClientConfigWriter;
class ProxySession;
class AppUpdateCheckCoordinator;
class AppRuntimeResolver;
class RuntimeStateSnapshotBuilder;
class ApplicationRestartCoordinator;
class ConfigBackupCoordinator;
class CoreUpdateCoordinator;
class BackgroundThreadTracker;
class DefaultServerSwitchCoordinator;
class GeoResourceUpdateCoordinator;
class IUserFeedback;
class IProxyActivationCoordinator;
class IRuntimeEnvironment;
class IRuntimeProfileResolver;
class MainWindow;
class ServerCollectionCoordinator;
class ServerEditorCoordinator;
class SettingsApplyCoordinator;
class SettingsDialog;
class SettingsWorkflowCoordinator;
class SpeedTestCoordinator;
class SystemProxyCoordinator;
class SubscriptionWorkflowCoordinator;
class UwpLoopbackDialog;
class JsonConfigRepository;
class TunModeCoordinator;
class QObject;
class QThread;
class QWidget;
class QtCoreProcessHost;
class RoutingService;
class ConfigBackupService;
class GeoResourceUpdateService;
class AppUpdateInstallService;
class CoreProcessCleanupService;
class CoreDiscoveryService;
class OutboundLocationProbeService;
class TunRuntimeService;
struct CoreUpdateConfig;
struct SpeedTestRequestItem;
class ServerService;
class SpeedTestController;
class SubscriptionService;
class SubscriptionUpdateService;
class TrayController;
class IAutoRunService;
class ISystemProxyService;
struct AppBootstrapObjects;

class AppBootstrap {
public:
    explicit AppBootstrap(
        QString configPath = {},
        bool startHidden = false,
        bool skipCoreChecks = false);
    ~AppBootstrap();

    bool run();

private:
    // Composition phases of run(), split by domain. Each one only constructs
    // objects_ entries and injects callbacks; none of them touch the UI or
    // start work. See the corresponding *Wiring.cpp files.
    void wireCoreServices();
    void wireProxyStack();
    void wireUiObjects();
    void wireUpdateCoordinators(const std::function<void(QThread*)>& trackBackgroundThread);
    void wireServerCoordinators();
    void wireShutdownHooks();

    void wireMainWindow();
    void wireProxySessionSignals();
    void wireRuntimeStateSignals();
    void wireBackgroundTaskSignals();
    void wireMainWindowCommands();
    void wireTraySignals();
    // What a user's server click means right now (single node, group switch, or nothing) --
    // shared by the main window's and the tray's server-selection entries so the two stay in
    // step. Deliberately NOT inside DefaultServerSwitchCoordinator: the auto-switch failure
    // fallback switches to a specific node on purpose, even inside the group it came from.
    void routeServerActivationGesture(const QString& indexId, const QString& viewedLocationId = {});
    // A group activation failed because its target cannot run (ProxySession::failed with a
    // spentGroupTargetId): spendFailedGroupTarget clears the target at once; the offer, queued
    // and only when no queued switch replayed, asks whether to fall back to subscription
    // grouping with the current single node (SessionFailureFallbackCoordinator decides).
    void spendFailedGroupTarget(const QString& locationId);
    void offerSubscriptionModeAfterGroupTargetFailure(const QString& locationId, const QString& reason);
    // Group activation display state, owned by the poller connection: the member the core's
    // auto-select group is currently on ("" while the core has not answered or a single-node
    // session runs).
    QString currentInCoreServerId_;
    QString currentInCoreServerName_;
    void wireWorkflowCoordinators(const std::function<void(QThread*)>& trackBackgroundThread);

    // Startup steps, run in this order by run() through StartupSequencer. They
    // are the bodies that used to be inlined in run(); keeping them named is
    // what lets run() stay a pure assembly step.
    void initializeTray();
    void logStartupBanner();
    void adoptManagedSystemProxyOnStartup();
    void presentMainWindowOnStartup();
    void scheduleAppUpdateChecks();
    // The scheduled subscription refresh's tick: every SubscriptionAutoUpdateLogic::kCheckIntervalMs
    // (plus one early check after startup), refresh the subscriptions the logic names as due.
    // The refresh itself is the manual update path (updateByIds), which already no-ops while
    // another background task holds the slot -- the tick's own guards only keep it from racing
    // a proxy activation.
    void scheduleSubscriptionAutoUpdate();
    void offerCoreDownloadOnStartup();

    void syncWindow();
    void syncStatusIndicators();
    // Shows the server warning while the session runs with the system proxy
    // off, and clears it -- only when it is the warning set here -- once the
    // proxy is back or the session ends. Called at the top of
    // syncStatusIndicators() so the warning is already in the snapshot built
    // below.
    void syncExternalSystemProxyOffWarning(bool systemProxyEnabled);
    bool reloadConfig();
    void applyStartupSystemProxyPreference();
    void appendStartupResourceCheckResults();
    // LAN-without-password warning, once per enablement. Called at startup
    // and after a settings save, so turning LAN on (or clearing the inbound
    // credentials) while running warns then, not at the next launch.
    void warnIfLanWithoutPassword();
    // Removes generated core configs (stop and exit), preserving any custom
    // server source file that happens to sit at a generated-looking path.
    void removeGeneratedRuntimeConfigs();
    // Severity is derived from the result: success is Info, a cancellation is a
    // Warning, and anything else is an Error. The two-argument overload exists
    // for the handful of lines whose wording and outcome disagree -- "the node
    // was set, but verify it yourself" is a failure of activation yet not an
    // error the user can act on.
    void appendResult(const OperationResult& result);
    void appendResult(const OperationResult& result, LogSeverity severity);
    // One raw core line, through the aggregator: verbatim for the first few
    // occurrences of a fingerprint in a minute, counted after that, with one
    // summary line when the window expires. See CoreLogAggregator.
    void appendCoreOutput(const QString& sourceTag, const QString& line, LogSeverity severity);
    void flushCoreLogSummaries();
    // Terminal proxy environment variables, tied to the session lifecycle:
    // applied when a session activates (and the preference is on) and
    // immediately when the preference is toggled while running, restored
    // when it stops or the app exits. Leftover cleanup runs once after the
    // first config load, for a previous session that died while proxying.
    // restoreTerminalProxy() reports whether the environment is back to the
    // user's values; on failure the snapshot is kept for a later retry.
    void applyTerminalProxyPreference();
    void applyLogToFilePreference();
    bool restoreTerminalProxy();
    void cleanupTerminalProxyLeftover();
    // Location-group core selection: when the location view and the
    // auto-switch preference are both on, the core picks within the group
    // (urltest/url-test/balancer) and the app only observes via the
    // loopback control API. Fixed-node mode never builds a plan.
    //
    // The gate reads the window's current state, captured into a config
    // copy at decision time -- not config_'s persisted UI fields, which
    // only catch up at the next checkpoint save. Switching the grouping
    // toggle or the location tab and pressing START immediately must
    // start in the mode on screen, not the mode last saved.
    Config currentUiSnapshot() const;
    QString currentSelectedLocationId() const;
    bool groupModeEnabled(const Config& uiSnapshot) const;
    void startControlApiPolling();
    void stopControlApiPolling();
    QString groupModeStatusText() const;
    // Builds the group plan + control endpoint for the next start.
    // Empty plan = fixed-node mode. Preparing a plan does not make group
    // mode active: groupPlanActive_ follows the backend's rendered
    // outcome (syncGroupPlanActiveFromSession), because a plan can still
    // fall back to the fixed node on the launch core.
    std::optional<GroupPlan> prepareGroupPlan();
    std::optional<LoopbackControlEndpoint::Endpoint> prepareControlEndpoint(bool groupPrepared);
    void syncGroupPlanActiveFromSession();
    bool groupPlanActuallyActive() const;
    void showOperationMessage(
        const QString& title,
        const OperationResult& result,
        QWidget* parent = nullptr,
        bool showDialog = true);
    void persistUiState();
    // Writes the pending app update marker (empty version clears it) through a
    // state-file-only save and reports whether it landed. The marker must not
    // depend on the primary config being writable: recording it is what lets
    // the next start report a failed install, and clearing it is what makes
    // that report happen exactly once.
    bool writePendingAppUpdateMarker(const QString& version, qint64 startedAtMs);
    bool isProxyActivationInProgress() const;
    void cancelBackgroundTasksForProxyStartup();
    void cancelActiveBackgroundTask();
    void startManagedProxyCoreInternal(
        bool skipTunCleanup,
        bool showStartupOverlay = false);
    void stopCore(bool immediate = false);
    void restartCoreIfRunning(const QString& reason, bool showStartupOverlay = false);
    // Group mode: records the anchor the group start is going to use as config.currentIndexId,
    // so the node the app-level auto-switch treats as "the failed one" is a member of the group.
    void recordLocationGroupAnchorAsCurrentNode();
    bool saveSystemProxyMode(SystemProxyMode mode);
    void setSystemProxyMode(
        SystemProxyMode mode,
        bool skipTunCleanup = false,
        bool immediateStop = false,
        bool showStartupOverlay = false);
    void setAutoRunEnabled(bool enabled);
    void clearProxyStateAfterCoreStopped();
    void cleanupRuntimeForExit(bool windowsShutdown);
    void enableSystemProxy(bool showStartupOverlay = false);
    void retryCoreStartup(bool showStartupOverlay = true);
    // The "auto switch in group" preference (config.ui().autoSwitchInGroup): after a session
    // failure that the crash-restart path could not recover, hands the decision to
    // AutoSwitchCoordinator -- warm-probe target first, one probe round second, round-robin
    // neighbour last, with a per-group exhaustion ceiling. No-op when the preference is off,
    // the location view holds no selection, or the group has no other node.
    void autoSwitchWithinGroupOnFailure();
    // One AutoSwitchCoordinator probe batch: BackgroundTaskCoordinator token (startup scope)
    // plus the SpeedTestController run it gates. A member of AppBootstrap rather than a lambda
    // so the token/cancel rules live in one named, reviewable place.
    bool runAutoSwitchProbe(
        QObject* completionContext,
        const QList<SpeedTestRequestItem>& items,
        std::function<void()> onFinished);
    void disableSystemProxy();
    void setTunEnabled(bool enabled);
    void importFromClipboard();
    void updateCurrentSubscription(const QString& subscriptionId);
    void updateCurrentSubscriptionViaProxy(const QString& subscriptionId);
    void handleRoutingSelectionResult(
        const OperationResult& result,
        const QString& previousRoutingModeId);
    void autoBackupCurrentConfig();
    void restoreConfigFromBackup();
    void checkAppUpdates(bool manual);
    // Consumes the pending-update marker recorded before quitting for an update: if the
    // install did not land, reports it once (tray + log) instead of leaving the failure
    // buried in updates/update-songbird.log.
    void reportPendingAppUpdateOutcome();
    void openSettingsDialog(int initialTab = 0);
    void applySettingsDialogResult(const Config& updatedConfig);
    void openAboutDialog();
    void openShortcutsCheatSheet();
    // Applies config_.ui().themeName to the application, resolving a "System"
    // preference through the platform service first.
    void applyConfiguredTheme();
    // Subscribes to the OS light/dark broadcast so a "System" theme follows a
    // change made while the app is running. No-op where there is no broadcast.
    void setupSystemThemeWatcher();
    // Subscribes to the Internet Settings broadcast so a system proxy turned
    // off outside the app is noticed promptly. Windows-only; the watcher only
    // triggers a status sync and never re-applies the proxy.
    void setupSystemProxyChangeWatcher();
    void openUwpLoopbackDialog();
    void openExternalUrl(const QString& url);
    bool askRestartAsAdministratorForTun() const;
    bool promptRestartAsAdministratorForTun();
    void promptRestartForLanguageChange();
    bool promptRestartForDownloadedAppUpdate(
        const QString& newExecutablePath, const QString& version, QWidget* parent);
    bool promptOpenDownloadedAppUpdatePackage(const QString& packagePath, QWidget* parent);
    bool restartApplication(bool requireAdministrator);
    bool isCoreRunning() const;
    bool isCoreReady() const;
    const VmessItem* findServerById(const QString& indexId) const;
    const VmessItem* resolveActiveServer() const;
    std::optional<VmessItem> findServerSnapshotById(const QString& indexId) const;
    std::optional<VmessItem> resolveActiveServerSnapshot() const;
    QString resolveConfigPath() const;
    QString resolveCustomConfigDirectory() const;
    QString resolveCustomConfigPath(const QString& address) const;
    QString resolveRuntimeConfigPath(const VmessItem& server) const;
    CoreType resolveLaunchCoreType(const VmessItem& server) const;
    CoreInfo resolveCoreInfo(const VmessItem& server) const;
    CoreType resolveEffectiveCoreType(const VmessItem& server) const;
    QStringList resolveCoreCandidates(CoreType coreType) const;
    QString locateFirstExistingFile(const QStringList& candidates) const;
    void refreshExistingCoreTypes();
    QList<CoreType> detectExistingCoreTypes() const;
    QString detectCoreVersion(CoreType coreType) const;
    QString resolveCoreInstallDirectory(CoreType coreType) const;
    bool updateSystemProxyMode(SystemProxyMode mode) const;
    OperationResult removeStaleTunAdapterIfPresent() const;
    void cleanupOrphanCoreProcesses();
    void cleanupCoreProcessesUsingConfiguredPorts();

    QString systemProxyUndoWarning_;
    QString configPath_;
    bool startHidden_ = false;
    bool skipCoreChecks_ = false;
    Config config_;
    // Stateless and cheap to construct, so it lives here rather than in AppBootstrapObjects: it owns
    // no QObject, borrows nothing, and therefore has no destruction-order constraint to respect.
    ExportService exportService_;
    // Same reasoning as exportService_: no QObject, borrows nothing, no
    // destruction-order constraint. Collapses repeated core log lines before
    // they reach the panel and the log file.
    CoreLogAggregator coreLogAggregator_;
    std::unique_ptr<AppBootstrapObjects> objects_;
    QList<CoreType> existingCoreTypes_;
    // The theme applyConfiguredTheme() last put on the application. syncWindow() runs on every
    // node switch, and re-applying an unchanged theme re-polishes every widget
    // (QApplication::setStyleSheet does not compare), so an unchanged name is skipped.
    QString appliedThemeName_;
    SystemProxyMode systemProxyMode_ = SystemProxyMode::ForcedClear;
    bool uiReady_ = false;
    bool uiStateRestored_ = false;
    bool shutdownUiStatePersisted_ = false;
    bool windowsShutdownRequested_ = false;
    bool setCurrentActivationPending_ = false;
    bool terminalProxyApplied_ = false;
    bool terminalProxyLeftoverChecked_ = false;
    bool lanProxyWarningShown_ = false;
    // Group name of the prepared plan, for polling and status text once
    // the backend has actually rendered it. The control endpoint itself
    // lives on the session's request (a crash restart regenerates it),
    // so it is read back from there instead of cached here.
    QString controlApiGroupName_;
    QString coreSelectedNodeId_;
    // Rendered truth, synced from ProxySession: true only while the
    // running (or last) config really carries the group. A prepared plan
    // that fell back to the fixed node leaves this false, so auto-switch
    // and health probing are not suppressed and no group status or group
    // polling happens for a group that does not exist.
    bool groupPlanActive_ = false;
    // Node count of the prepared plan, logged when activation confirms
    // the group really rendered; 0 = nothing pending.
    int pendingGroupNodeCount_ = 0;
    bool directoryWritableChecked_ = false;
    QPointer<UwpLoopbackDialog> uwpLoopbackDialog_;
    std::shared_ptr<char> lifetimeGuard_ = std::make_shared<char>();
    std::atomic_bool shuttingDown_{false};
};
