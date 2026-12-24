#pragma once

#include <memory>

#include "services/ProxyGroupStatusPoller.h"

class AppRuntimeResolver;
class AppUpdateCheckCoordinator;
class AppUpdateInstallService;
class ApplicationRestartCoordinator;
class BackgroundTaskCoordinator;
class BackgroundThreadTracker;
class ClientConfigWriter;
class ConfigBackupCoordinator;
class ConfigBackupService;
class CoreDiscoveryService;
class CoreProcessCleanupService;
class CoreUpdateCoordinator;
class ProxyGroupStatusPoller;
class DefaultServerSwitchCoordinator;
class SessionFailureFallbackCoordinator;
class GeoResourceUpdateCoordinator;
class GeoResourceUpdateService;
class IProxyActivationCoordinator;
class IRuntimeEnvironment;
class IUserFeedback;
class JsonConfigRepository;
class LogFileWriter;
class MainWindow;
class OutboundLivenessProbeService;
class OutboundLocationProbeService;
class ProcessMemoryTrimCoordinator;
class ProxySession;
class QtCoreProcessHost;
class RoutingService;
class RuntimeState;
class RuntimeStateSnapshotBuilder;
class ServerCollectionCoordinator;
class ServerEditorCoordinator;
class ServerService;
class SettingsApplyCoordinator;
class SettingsWorkflowCoordinator;
class AutoSwitchCoordinator;
class SpeedTestController;
class SpeedTestCoordinator;
class SubscriptionService;
class SubscriptionWorkflowCoordinator;
class SystemProxyCoordinator;
class TrayController;
class TunModeCoordinator;
class NetworkCheckCoordinator;
class UdpRelayDiagnosisCoordinator;
class TunRuntimeService;
class IAutoRunService;
class ISystemProxyService;
class ITerminalProxyService;
class CoreControlApiClient;
class IThemePreferenceService;

struct AppBootstrapObjects {
    ~AppBootstrapObjects();

    // Members are destroyed in REVERSE declaration order, so declaration order
    // is load bearing:
    //   * `repository` stays first because the services below hold references
    //     to it and must be destroyed before it.
    //   * `mainWindow` must be declared before everything it is used as a
    //     QObject parent for (see the coordinators below). Those objects are
    //     owned twice — by a unique_ptr here and by mainWindow's child list —
    //     so if mainWindow were destroyed first, ~QObject would delete them and
    //     the unique_ptrs would then free the same pointers again.
    //   * `logFileWriter` sits above `mainWindow` because the window borrows it:
    //     every line the panel shows is appended to the file first, so the writer
    //     has to outlive the window. Note that check-appbootstrap-member-order
    //     cannot see this one — the window is handed the writer through a setter
    //     rather than a constructor argument, and the script only reads
    //     make_unique() arguments. Moving either of these two lines past the other
    //     is a use-after-free during shutdown that no test observes.
    // Adding new members at the end is safe; inserting one above `mainWindow`
    // requires re-checking this order.

    std::unique_ptr<JsonConfigRepository> repository;
    std::unique_ptr<ServerService> serverService;
    std::unique_ptr<ConfigBackupService> configBackupService;
    std::unique_ptr<RoutingService> routingService;
    std::unique_ptr<SpeedTestController> speedTestController;
    std::unique_ptr<SubscriptionService> subscriptionService;
    std::unique_ptr<GeoResourceUpdateService> geoResourceUpdateService;
    std::unique_ptr<ClientConfigWriter> clientConfigWriter;
    std::unique_ptr<QtCoreProcessHost> coreProcessHost;
    std::unique_ptr<AppUpdateInstallService> appUpdateInstallService;
    std::unique_ptr<CoreProcessCleanupService> coreProcessCleanupService;
    std::unique_ptr<CoreDiscoveryService> coreDiscoveryService;
    std::unique_ptr<OutboundLocationProbeService> outboundLocationProbeService;
    std::unique_ptr<OutboundLivenessProbeService> outboundLivenessProbeService;
    std::unique_ptr<TunRuntimeService> tunRuntimeService;
    std::unique_ptr<RuntimeState> runtimeState;
    std::unique_ptr<QtCoreProcessHost> auxiliaryCoreProcessHost;
    std::unique_ptr<IAutoRunService> autoRunService;
    std::unique_ptr<ISystemProxyService> systemProxyService;
    std::unique_ptr<BackgroundTaskCoordinator> backgroundTasks;
    std::unique_ptr<BackgroundThreadTracker> backgroundThreadTracker;
    std::unique_ptr<ConfigBackupCoordinator> configBackupCoordinator;
    std::unique_ptr<AppRuntimeResolver> appRuntimeResolver;
    std::unique_ptr<RuntimeStateSnapshotBuilder> runtimeStateSnapshotBuilder;
    std::unique_ptr<IRuntimeEnvironment> runtimeEnvironment;
    std::unique_ptr<IProxyActivationCoordinator> proxyActivationCoordinator;
    std::unique_ptr<ProxySession> proxySession;
    std::unique_ptr<IUserFeedback> userFeedback;
    std::unique_ptr<ApplicationRestartCoordinator> applicationRestartCoordinator;
    // Declared before mainWindow, which borrows it. See the ordering note at the
    // top of this struct.
    std::unique_ptr<LogFileWriter> logFileWriter;
    // Declared here, before the coordinators that are parented to it, so it is
    // destroyed after them. See the ordering note at the top of this struct.
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<AppUpdateCheckCoordinator> appUpdateCheckCoordinator;
    std::unique_ptr<CoreUpdateCoordinator> coreUpdateCoordinator;
    std::unique_ptr<DefaultServerSwitchCoordinator> defaultServerSwitchCoordinator;
    std::unique_ptr<GeoResourceUpdateCoordinator> geoResourceUpdateCoordinator;
    std::unique_ptr<ServerCollectionCoordinator> serverCollectionCoordinator;
    std::unique_ptr<ServerEditorCoordinator> serverEditorCoordinator;
    std::unique_ptr<SettingsApplyCoordinator> settingsApplyCoordinator;
    std::unique_ptr<SettingsWorkflowCoordinator> settingsWorkflowCoordinator;
    std::unique_ptr<SpeedTestCoordinator> speedTestCoordinator;
    std::unique_ptr<SystemProxyCoordinator> systemProxyCoordinator;
    std::unique_ptr<SubscriptionWorkflowCoordinator> subscriptionWorkflowCoordinator;
    std::unique_ptr<TunModeCoordinator> tunModeCoordinator;
    std::unique_ptr<TrayController> trayController;
    // The OS light/dark preference, read when the stored theme is "System".
    // Nothing borrows it.
    std::unique_ptr<IThemePreferenceService> themePreferenceService;
    // Appended last: it borrows backgroundTasks, speedTestController and mainWindow through
    // AppBootstrap lambdas, so it must be destroyed before them -- see the ordering note at the
    // top of this struct.
    std::unique_ptr<AutoSwitchCoordinator> autoSwitchCoordinator;
    // Appended after autoSwitchCoordinator: borrows nothing, only
    // AppBootstrap calls it.
    std::unique_ptr<ITerminalProxyService> terminalProxyService;
    // Appended after autoSwitchCoordinator: QObject owned here, only
    // AppBootstrap connects to it.
    std::unique_ptr<CoreControlApiClient> coreControlApiClient;
    // Appended after autoSwitchCoordinator: it borrows nothing but the main window as
    // parent, and AppBootstrap drives its lifecycle from syncStatusIndicators().
    std::unique_ptr<ProxyGroupStatusPoller> proxyGroupStatusPoller;
    // Appended after autoSwitchCoordinator: it is parented to mainWindow and borrows the
    // config through AppBootstrap lambdas, so it has to be destroyed before both. Constructed in
    // AppBootstrapMainWindowWiring (wireMainWindow), the phase that owns the session signals it
    // hangs off.
    std::unique_ptr<UdpRelayDiagnosisCoordinator> udpRelayDiagnosisCoordinator;
    // Parented to mainWindow (so it dies with the window) and appended here for the same reason
    // as the two above it: it borrows the config through AppBootstrap lambdas.
    std::unique_ptr<NetworkCheckCoordinator> networkCheckCoordinator;
    // Appended after autoSwitchCoordinator: it filters the main window's show/hide events and
    // listens to backgroundTasks, so it has to be destroyed before both (destroying it also
    // removes its event filter). Constructed in wireBackgroundTaskSignals.
    std::unique_ptr<ProcessMemoryTrimCoordinator> processMemoryTrimCoordinator;
    // Appended last: it borrows defaultServerSwitchCoordinator, autoSwitchCoordinator, the
    // session and the config through AppBootstrap lambdas, so it is destroyed before all of them.
    // Constructed in wireProxySessionSignals, beside the failed() connection it answers.
    std::unique_ptr<SessionFailureFallbackCoordinator> sessionFailureFallbackCoordinator;
};
