set(SONGBIRD_SHARED_SOURCES
    appcore/StartupAdminElevation.h
    appcore/FunctionRuntimeAdapters.h
    appcore/FunctionRuntimeAdapters.cpp
    appcore/ActivationTiming.h
    appcore/CoreListenReadiness.h
    appcore/CoreListenReadiness.cpp
    appcore/CoreProcessCleanupService.h
    appcore/CoreProcessCleanupService.cpp
    appcore/CoreDiscoveryService.h
    appcore/CoreDiscoveryService.cpp
    appcore/CoreStartupCheckpoint.h
    appcore/CoreStartupChecklist.h
    appcore/CoreStartupChecklist.cpp
    appcore/OutboundLivenessProbeService.h
    appcore/OutboundLivenessProbeService.cpp
    appcore/OutboundLocationProbeService.h
    appcore/OutboundLocationProbeService.cpp
    appcore/BackgroundTaskCoordinator.h
    appcore/BackgroundTaskCoordinator.cpp
    appcore/BackgroundThreadTracker.h
    appcore/BackgroundThreadTracker.cpp
    appcore/ProxyRuntimeInterfaces.h
    appcore/IUserFeedback.h
    appcore/PostStopAction.h
    appcore/ProxySessionHost.h
    appcore/ProxyCrashRestartPolicy.h
    appcore/ProxyCrashRestartPolicy.cpp
    appcore/ProxyHealthWatchPolicy.h
    appcore/ProxyHealthWatchPolicy.cpp
    appcore/ProxyHealthWatchdog.h
    appcore/ProxyHealthWatchdog.cpp
    appcore/StartupResourceBroker.h
    appcore/StartupResourceBroker.cpp
    appcore/OfflineBundlePolicy.h
    appcore/SystemProxyOwnershipPolicy.h
    appcore/CountryNameInference.h
    appcore/CountryNameInference.cpp
    appcore/LocationCatalog.h
    appcore/LocationCatalog.cpp
    appcore/LocationGroupLaunch.h
    domain/models/RuntimeState.h
    domain/models/RuntimeState.cpp
    appcore/AppRuntimeResolver.h
    appcore/AppRuntimeResolver.cpp
    appcore/ProxySession.h
    appcore/ProxySession.cpp
    appcore/TunSettingsApplyDecision.h
    appcore/TunRuntimeState.h
    appcore/TunRuntimeService.h
    appcore/TunRuntimeService.cpp
    common/AppPaths.h
    common/CorePidFile.h
    common/InstanceKey.h
    common/GeneratedRuntimeConfigCleanup.h
    common/AppDataMigration.h
    common/AppDataMigration.cpp
    common/BackgroundThreadLaunch.h
    common/SingBoxPaths.h
    common/OperationResult.h
    common/EndpointParser.h
    common/DownloadIntegrity.h
    common/GitHubReleaseParsing.h
    common/GitHubReleaseParsing.cpp
    common/ReleaseChecksum.h
    common/ReleaseChecksum.cpp
    common/JsonFile.h
    common/JsonThreeWayMerge.h
    common/LogFileWriter.h
    common/LogFileWriter.cpp
    common/CoreLogAggregator.h
    common/CoreLogAggregator.cpp
    common/LogSeverity.h
    common/LogSeverity.cpp
    common/LocalInboundPorts.h
    common/NetworkCheckParsing.h
    common/NetworkCheckPolicy.h
    common/NetworkCheckReport.h
    common/NetworkCheckText.h
    common/LocalPortConflictCheck.h
    common/LocalPortOption.h
    common/LoopbackControlEndpoint.h
    common/LoopbackControlEndpoint.cpp
    common/TunRouteExclusion.h
    common/PortValidator.h
    common/RoutingValuePattern.h
    common/RoutingValuePattern.cpp
    common/ProcessRunner.h
    common/ProcessRunner.cpp
    common/SealedValue.h
    common/ServerDisplayName.h
    common/StartupSequencer.h
    platform/SingleInstanceGuard.h
    platform/SingleInstanceGuard.cpp
    common/SubscriptionOrder.h
    common/SubscriptionOrder.cpp
    common/SystemProxyExceptions.h
    common/SystemProxyExceptions.cpp
    common/SystemProxyMode.h
    common/SystemProxySnapshot.h
    common/TerminalProxySnapshot.h
    common/SystemProxySnapshot.cpp
    common/TextElision.h
    common/ThreadShutdown.h
    common/ThreadShutdown.cpp
    common/UserAgent.h
    domain/models/Config.h
    domain/models/RoutingProfiles.h
    domain/models/RoutingProfiles.cpp
    domain/models/RoutingItem.h
    domain/models/RoutingRule.h
    domain/models/SubItem.h
    domain/models/VmessItem.h
    platform/ISystemProxyService.h
    platform/ISecretStore.h
    platform/SecretStoreFactory.h
    platform/ITerminalProxyService.h
    platform/TerminalProxyPolicy.h
    platform/TerminalProxyPolicy.cpp
    platform/PlatformServices.h
    runtime/CoreInfo.h
    runtime/CoreLaunchCompatDecision.h
    runtime/ProtocolCoreCompat.h
    runtime/AuxiliaryTunConfig.h
    runtime/CoreVersionCache.h
    runtime/CoreVersionCache.cpp
    runtime/CoreConfigPreflight.h
    runtime/CoreConfigPreflight.cpp
    runtime/TunAdapterNames.h
    runtime/GroupPlan.h
    runtime/ClientConfigWriter.h
    runtime/ClientConfigWriter.cpp
    runtime/XrayTlsCompatibility.h
    runtime/XrayTlsCompatibility.cpp
    runtime/DnsAddressParser.h
    runtime/DnsAddressParser.cpp
    runtime/DnsConfigFragments.h
    runtime/DnsConfigFragments.cpp
    runtime/DnsHosts.h
    runtime/DnsHosts.cpp
    runtime/LegacyDnsConfigBuilder.h
    runtime/LegacyDnsConfigBuilder.cpp
    runtime/SingBoxFakeIpFilter.h
    runtime/SingBoxFakeIpFilter.cpp
    runtime/SingBoxDnsConfigSupport.h
    runtime/SingBoxDnsConfigSupport.cpp
    runtime/SingBoxDnsRuleConfig.h
    runtime/SingBoxDnsRuleConfig.cpp
    runtime/SingBoxDnsConfigBuilder.h
    runtime/SingBoxDnsConfigBuilder.cpp
    runtime/ProtocolConfigMapper.h
    runtime/ProtocolConfigMapper.cpp
    runtime/RoutingConfigFragments.h
    runtime/RoutingConfigFragments.cpp
    runtime/RoutingRuleJsonMapper.h
    runtime/RoutingRuleJsonMapper.cpp
    runtime/RoutingRuleJsonSupport.h
    runtime/RoutingRuleJsonSupport.cpp
    runtime/SingBoxRoutingRuleMapper.h
    runtime/SingBoxRoutingRuleMapper.cpp
    runtime/core/ICoreBackend.h
    runtime/core/CoreAssetPlatform.h
    runtime/core/CoreAssetPlatform.cpp
    runtime/core/CoreDescriptor.h
    runtime/core/CoreDescriptorRegistry.h
    runtime/core/CoreCatalog.h
    runtime/core/CoreBackendRegistry.h
    backends/CoreBackendRegistry.cpp
    backends/mihomo/MihomoConfigFragments.h
    backends/mihomo/MihomoConfigFragments.cpp
    backends/mihomo/MihomoCoreBackend.h
    backends/mihomo/MihomoCoreBackend.cpp
    backends/singbox/SingBoxConfigFragments.h
    backends/singbox/SingBoxConfigFragments.cpp
    backends/singbox/SingBoxTunCompatConfigFragments.h
    backends/singbox/SingBoxTunCompatConfigFragments.cpp
    backends/singbox/SingBoxOutboundConfigFragments.h
    backends/singbox/SingBoxOutboundConfigFragments.cpp
    backends/singbox/SingBoxOutboundConfigSupport.h
    backends/singbox/SingBoxOutboundConfigSupport.cpp
    backends/singbox/SingBoxTlsConfigFragments.h
    backends/singbox/SingBoxTlsConfigFragments.cpp
    backends/singbox/SingBoxTransportConfigFragments.h
    backends/singbox/SingBoxTransportConfigFragments.cpp
    backends/singbox/SingBoxRoutingConfigFragments.h
    backends/singbox/SingBoxRoutingConfigFragments.cpp
    backends/singbox/SingBoxCoreBackend.h
    backends/singbox/SingBoxCoreBackend.cpp
    backends/xray/XrayConfigFragments.h
    backends/xray/XrayConfigFragments.cpp
    backends/xray/XrayOutboundConfigFragments.h
    backends/xray/XrayOutboundConfigFragments.cpp
    backends/xray/XrayStreamConfigFragments.h
    backends/xray/XrayStreamConfigFragments.cpp
    backends/xray/XrayTransportConfigFragments.h
    backends/xray/XrayTransportConfigFragments.cpp
    backends/xray/XraySecurityConfigFragments.h
    backends/xray/XraySecurityConfigFragments.cpp
    backends/xray/XrayCoreBackend.h
    backends/xray/XrayCoreBackend.cpp
    runtime/ICoreProcessHost.h
    runtime/ICoreProcessHost.cpp
    runtime/CoreProcessOutputBuffer.h
    runtime/CoreProcessOutputBuffer.cpp
    runtime/QtCoreProcessHost.h
    runtime/QtCoreProcessHost.cpp
    persistence/IConfigRepository.h
    persistence/JsonConfigRepository.h
    persistence/JsonConfigRepository.cpp
    persistence/JsonConfigCollectionSerialization.h
    persistence/JsonConfigCollectionSerialization.cpp
    persistence/JsonConfigServerSerialization.h
    persistence/JsonConfigServerSerialization.cpp
    persistence/JsonConfigRoutingSerialization.h
    persistence/JsonConfigRoutingSerialization.cpp
    persistence/JsonConfigSubscriptionSerialization.h
    persistence/JsonConfigSubscriptionSerialization.cpp
    persistence/JsonConfigPolicySerialization.h
    persistence/JsonConfigPolicySerialization.cpp
    persistence/JsonConfigRootSerialization.h
    persistence/JsonConfigRootSerialization.cpp
    persistence/JsonConfigSerialization.h
    persistence/JsonConfigSerialization.cpp
    persistence/JsonConfigStateSerialization.h
    persistence/JsonConfigStateSerialization.cpp
    persistence/JsonConfigTunSerialization.h
    persistence/JsonConfigTunSerialization.cpp
    persistence/JsonConfigUiSerialization.h
    persistence/JsonConfigUiSerialization.cpp
    services/ConfigBackupService.h
    services/ConfigBackupService.cpp
    services/CoreControlApiClient.h
    services/CoreControlApiClient.cpp
    services/CoreControlApiParsing.h
    services/ConfigBackupStateDocument.h
    services/ConfigBackupStateDocument.cpp
    services/ServerService.h
    services/ServerService.cpp
    services/ProxyGroupStatusPoller.h
    services/ProxyGroupStatusPoller.cpp
    services/ServerCustomConfigStore.h
    services/ServerCustomConfigStore.cpp
    services/ServerListOperations.h
    services/ServerListOperations.cpp
    services/ServiceTimeouts.h
    services/CoreUpdateOperations.h
    services/CoreUpdateOperations.cpp
    services/CoreUpdateService.h
    services/CoreUpdateService.cpp
    services/CoreUpdateInstallFiles.h
    services/CoreUpdateInstallFiles.cpp
    services/CoreUpdatePackageDownload.h
    services/CoreUpdatePackageDownload.cpp
    services/CoreUpdatePackageInstallation.h
    services/CoreUpdatePackageInstallation.cpp
    services/CoreUpdateReleaseMetadata.h
    services/CoreUpdateReleaseMetadata.cpp
    services/CoreUpdateReleaseResolution.h
    services/CoreUpdateReleaseResolution.cpp
    services/CoreUpdateVersion.h
    services/CoreUpdateVersion.cpp
    services/SpeedTestBatchConfig.h
    services/SpeedTestBatchConfig.cpp
    services/SpeedTestPortReservation.h
    services/SpeedTestPortReservation.cpp
    services/SpeedTestRuntimeProcess.h
    services/SpeedTestRuntimeProcess.cpp
    services/SpeedTestRuntimeRunner.h
    services/SpeedTestRuntimeRunner.cpp
    services/SpeedTestBatchRuntimeRunner.h
    services/SpeedTestBatchRuntimeRunner.cpp
    services/SpeedTestUrlProbe.h
    services/SpeedTestUrlProbe.cpp
    services/SpeedTestRequestItem.h
    services/ProxyAvailabilityCheckService.h
    services/ProxyAvailabilityCheckService.cpp
    services/GeoResourceUpdateService.h
    services/GeoResourceUpdateService.cpp
    services/GeoResourceDownload.h
    services/GeoResourceDownload.cpp
    services/SubscriptionService.h
    services/SubscriptionService.cpp
    services/SubscriptionUpdateService.h
    services/SubscriptionUpdateService.cpp
    services/SubscriptionUpdateOrder.h
    services/SubscriptionUpdateOrder.cpp
    services/SubscriptionUpdateFailureSummary.h
    services/SubscriptionUpdateFailureSummary.cpp
    services/SubscriptionUpdateTime.h
    services/SubscriptionUpdateTime.cpp
    subscription/CustomConfigTextParser.h
    subscription/CustomConfigTextParser.cpp
    subscription/ClashSubscriptionParser.h
    subscription/ClashSubscriptionParser.cpp
    subscription/ClashProxyItemParser.h
    subscription/ClashProxyItemParser.cpp
    subscription/ClashYamlProxyParser.h
    subscription/ClashYamlProxyParser.cpp
    subscription/ClashYamlBuilder.h
    subscription/ClashYamlBuilder.cpp
    subscription/NodeFingerprint.h
    subscription/ShareUrlParser.h
    subscription/ShareUrlParser.cpp
    subscription/ShareUrlProtocolParsers.h
    subscription/ShareUrlProtocolParsers.cpp
    subscription/ShareUrlSingBoxProtocolParsers.cpp
    subscription/ShareUrlVmessParser.h
    subscription/ShareUrlVmessParser.cpp
    subscription/ShareUrlParserSupport.h
    subscription/ShareUrlParserSupport.cpp
    subscription/SubscriptionContentParser.h
    subscription/SubscriptionContentParser.cpp
    subscription/SubscriptionSingBoxParser.h
    subscription/SubscriptionSingBoxParser.cpp
    subscription/SubscriptionJsonSupport.h
    subscription/SubscriptionJsonSupport.cpp
    subscription/SubscriptionYamlParser.h
    subscription/SubscriptionYamlParser.cpp
    subscription/SubscriptionYamlQuoteStateMachine.h
    subscription/SubscriptionYamlQuoteStateMachine.cpp
    subscription/SubscriptionYamlScalarValueParser.h
    subscription/SubscriptionYamlScalarValueParser.cpp
    subscription/SubscriptionYamlFlowValueParser.h
    subscription/SubscriptionYamlFlowValueParser.cpp
    subscription/SubscriptionYamlEscape.h
    subscription/SubscriptionYamlEscape.cpp
    subscription/SubscriptionImportTextParser.h
    subscription/SubscriptionImportTextParser.cpp
    ui/dialogs/RoutingCustomRuleSupport.h
    ui/dialogs/RoutingCustomRuleSupport.cpp
    ui/dialogs/RoutingSettingsPageWidget.h
    ui/dialogs/RoutingSettingsPageWidget.cpp
    ui/theme/AppTheme.h
    ui/theme/AppTheme.cpp
    ui/theme/AppThemePalette.h
    ui/theme/AppThemePalette.cpp
    ui/theme/AppThemeStyle.h
    ui/theme/AppThemeStyle.cpp
    ui/theme/ServerTableTheme.h
    ui/theme/ServerTableTheme.cpp
    platform/IThemePreferenceService.h
    platform/NullThemePreferenceService.h
    platform/null/NullAutoRunService.h
    platform/null/NullSystemProxyService.h
    platform/null/NullTerminalProxyService.h
    resources/app_icons.qrc
    resources/themes.qrc
    resources/location_icons.qrc
)

# The platform services the composition root constructs. Only the implementation is
# platform-specific -- ISystemProxyService itself is not -- so the shared object library
# receives exactly one of them and the composition root can name the interface alone.
if(WIN32)
    list(APPEND SONGBIRD_SHARED_SOURCES
        platform/windows/WindowsJobObject.h
        platform/windows/WindowsJobObject.cpp
        platform/windows/WindowsSecretStore.h
        platform/windows/WindowsSecretStore.cpp
        platform/windows/SecretStoreFactory.cpp
        platform/windows/WindowsSystemProxyService.h
        platform/windows/WindowsSystemProxyService.cpp
        platform/windows/WindowsSystemProxyChangeWatcher.h
        platform/windows/WindowsSystemProxyChangeWatcher.cpp
        platform/windows/WindowsTerminalProxyService.h
        platform/windows/WindowsTerminalProxyService.cpp
        platform/windows/WindowsThemePreferenceService.h
        platform/windows/WindowsThemePreferenceService.cpp
    )
elseif(APPLE)
    list(APPEND SONGBIRD_SHARED_SOURCES
        platform/macos/MacSecretStore.h
        platform/macos/MacSecretStore.cpp
        platform/macos/SecretStoreFactory.cpp
        platform/macos/MacSystemProxyService.h
        platform/macos/MacSystemProxyService.cpp
    )
else()
    # Linux builds use the platform/null/ stand-ins (see AGENTS.md); there is
    # no OS secret store here, so the factory returns the unavailable store
    # and credentials stay plaintext with a recorded warning.
    list(APPEND SONGBIRD_SHARED_SOURCES
        platform/null/NullSecretStore.h
        platform/null/SecretStoreFactory.cpp
    )
endif()

# Everything below main() that only the application (and the tests that drive it) compiles:
# the composition root and the UI. It is an object library so the test targets link the same
# objects instead of compiling the same files again under each of them -- 136 such references
# across the suites were more than half of the CI's compile units.
set(SONGBIRD_APP_SOURCES
    app/AppBootstrap.h
    app/AppBootstrap.cpp
    app/AppBootstrapObjects.h
    app/SubscriptionImportFailure.h
    app/SubscriptionImportFailure.cpp
    app/StartupBanner.h
    app/StartupWindowPolicy.h
    app/AppBootstrapObjects.cpp
    app/AppBootstrapWorkflowWiring.cpp
    app/AppBootstrapServiceWiring.cpp
    app/AppBootstrapProxyWiring.cpp
    app/AppBootstrapUiWiring.cpp
    app/AppBootstrapUpdateWiring.cpp
    app/AppBootstrapServerWiring.cpp
    app/AppBootstrapShutdownWiring.cpp
    app/AppBootstrapMainWindowWiring.cpp
    app/UiThreadInvocation.h
    app/AppUpdateCheckCoordinator.h
    app/AppUpdateCheckCoordinator.cpp
    app/AppUpdateCheckPresentation.h
    app/AppUpdateCheckPresentation.cpp
    app/AppUpdateInstallService.h
    app/AppUpdateInstallService.cpp
    app/AppUpdateInstallOutcome.h
    app/AppUpdateInstallOutcome.cpp
    app/ApplicationRestartCoordinator.h
    app/ApplicationRestartCoordinator.cpp
    app/ConfigPathResolver.h
    app/ConfigBackupCoordinator.h
    app/ConfigBackupCoordinator.cpp
    app/DefaultServerSwitchCoordinator.h
    app/DefaultServerSwitchCoordinator.cpp
    app/SessionFailureFallbackCoordinator.h
    app/SessionFailureFallbackCoordinator.cpp
    app/CoreUpdateCoordinator.h
    app/CoreUpdateCoordinator.cpp
    app/CoreUpdatePendingState.h
    app/CoreUpdatePendingState.cpp
    app/GeoResourceUpdateCoordinator.h
    app/GeoResourceUpdateCoordinator.cpp
    app/ServerCollectionCoordinator.h
    app/ServerCollectionCoordinator.cpp
    app/ServerEditorCoordinator.h
    app/ServerEditorCoordinator.cpp
    app/SystemProxyCoordinator.h
    app/SystemProxyCoordinator.cpp
    app/SubscriptionWorkflowCoordinator.h
    app/SubscriptionWorkflowCoordinator.cpp
    app/RuntimeStateSnapshotBuilder.h
    app/RuntimeStateSnapshotBuilder.cpp
    app/SettingsDialogRunner.h
    app/SettingsDialogRunner.cpp
    app/SettingsApplyCoordinator.h
    app/SettingsApplyCoordinator.cpp
    app/SettingsWorkflowCoordinator.h
    app/SettingsWorkflowCoordinator.cpp
    app/AutoSwitchGroupLogic.h
    app/SubscriptionAutoUpdateLogic.h
    app/UdpRelayDiagnosisLogic.h
    app/UdpRelayProbe.h
    app/UdpRelayProbe.cpp
    app/UdpRelayDiagnosisCoordinator.h
    app/UdpRelayDiagnosisCoordinator.cpp
    app/NetworkCheckCoordinator.h
    app/NetworkCheckCoordinator.cpp
    app/ProcessMemoryTrimCoordinator.h
    app/ProcessMemoryTrimCoordinator.cpp
    platform/ProcessMemory.h
    app/AutoSwitchCoordinator.h
    app/AutoSwitchCoordinator.cpp
    app/SpeedTestCoordinator.h
    app/SpeedTestCoordinator.cpp
    app/SingleInstanceBootstrap.h
    app/SingleInstanceBootstrap.cpp
    app/TunAdminMessages.h
    app/TunModeCoordinator.h
    app/TunModeCoordinator.cpp
    common/DataSizeFormatter.h
    common/GitHubMirrorHelper.h
    common/GitHubUrls.h
    common/UrlProbeLatency.h
    platform/IAutoRunService.h
    platform/IUwpLoopbackService.h
    platform/UwpPackageInfo.h
    backends/mihomo/MihomoCoreDescriptor.h
    backends/singbox/SingBoxCoreDescriptor.h
    backends/xray/XrayCoreDescriptor.h
    services/AppUpdateService.h
    services/AppUpdateService.cpp
    services/AppUpdateReleaseMetadata.h
    services/AppUpdateReleaseMetadata.cpp
    services/RoutingService.h
    services/RoutingService.cpp
    services/SpeedTestWorker.h
    services/SpeedTestWorker.cpp
    services/SpeedTestController.h
    services/SpeedTestController.cpp
    services/ExportService.h
    services/ExportService.cpp
    subscription/ShareUrlBuilder.h
    subscription/ShareUrlBuilder.cpp
    subscription/ShareUrlProtocolBuilders.h
    subscription/ShareUrlProtocolBuilders.cpp
    subscription/ShareUrlBuilderSupport.h
    subscription/ShareUrlBuilderSupport.cpp
    subscription/SubscriptionUrlImportService.h
    subscription/SubscriptionUrlImportService.cpp
    third_party/qrcodegen/qrcodegen.hpp
    third_party/qrcodegen/qrcodegen.cpp
    ui/dialogs/AddServerDialog.h
    ui/dialogs/AddServerDialog.cpp
    ui/dialogs/AddServerDialogServerMapping.cpp
    ui/dialogs/AddServerDialogUi.cpp
    ui/dialogs/AddServerDialogOptions.h
    ui/dialogs/AddServerDialogOptions.cpp
    ui/dialogs/CustomServerDialog.h
    ui/dialogs/CustomServerDialog.cpp
    ui/dialogs/AboutDialog.h
    ui/dialogs/AboutDialog.cpp
    ui/dialogs/ShortcutsCheatSheetDialog.h
    ui/dialogs/ShortcutsCheatSheetDialog.cpp
    ui/dialogs/DnsSettingsPageWidget.h
    ui/dialogs/DnsSettingsPageWidget.cpp
    ui/dialogs/GeneralSettingsPageWidget.h
    ui/dialogs/GeneralSettingsPageWidget.cpp
    ui/dialogs/CoreSettingsPageWidget.h
    ui/dialogs/CoreSettingsPageWidget.cpp
    ui/dialogs/CoreSettingsPageWidgetUi.cpp
    ui/dialogs/CoreSettingsPageSupport.h
    ui/dialogs/CoreSettingsPageSupport.cpp
    ui/dialogs/SubscriptionSettingsPageWidget.h
    ui/dialogs/SubscriptionSettingsPageWidget.cpp
    ui/dialogs/SettingsAdvancedSection.h
    ui/dialogs/SettingsAdvancedSection.cpp
    ui/dialogs/SettingsDialog.h
    ui/dialogs/SettingsDialog.cpp
    ui/dialogs/NetworkCheckDialog.h
    ui/dialogs/NetworkCheckDialog.cpp
    ui/dialogs/TunSettingsPageWidget.h
    ui/dialogs/TunSettingsPageWidget.cpp
    ui/dialogs/UwpLoopbackDialog.h
    ui/dialogs/UwpLoopbackDialog.cpp
    ui/dialogs/UwpLoopbackDialogSupport.h
    ui/dialogs/UwpLoopbackDialogSupport.cpp
    ui/mainwindow/MainWindow.h
    ui/mainwindow/MainWindow.cpp
    ui/mainwindow/ToolbarWidgets.h
    ui/mainwindow/ToolbarWidgets.cpp
    ui/mainwindow/MainWindowToolbarActions.h
    ui/mainwindow/MainWindowToolbarActions.cpp
    ui/mainwindow/MainWindowConfigState.h
    ui/mainwindow/MainWindowConfigState.cpp
    ui/mainwindow/MainWindowServerSelectionSupport.h
    ui/mainwindow/MainWindowServerSelectionSupport.cpp
    ui/mainwindow/LogPanelWidget.h
    ui/mainwindow/LogPanelWidget.cpp
    ui/mainwindow/ConnectionsPanelWidget.h
    ui/mainwindow/ConnectionsPanelWidget.cpp
    ui/mainwindow/LogPanelSupport.h
    ui/mainwindow/LogPanelSupport.cpp
    ui/mainwindow/BackgroundTaskActionsController.h
    ui/mainwindow/BackgroundTaskActionsController.cpp
    ui/mainwindow/RoutingModeController.h
    ui/mainwindow/RoutingModeController.cpp
    ui/mainwindow/SubscriptionViewSupport.h
    ui/mainwindow/SubscriptionViewSupport.cpp
    ui/mainwindow/LocationTabBar.h
    ui/mainwindow/LocationTabBar.cpp
    ui/mainwindow/SubscriptionViewController.h
    ui/mainwindow/SubscriptionViewController.cpp
    ui/mainwindow/ServerWorkspaceWidget.h
    ui/mainwindow/ServerWorkspaceWidget.cpp
    ui/mainwindow/ServerEmptyStatePolicy.h
    ui/mainwindow/ServerTableColumnLayoutPolicy.h
    ui/mainwindow/ServerTableEmptyStateWidget.h
    ui/mainwindow/ServerTableEmptyStateWidget.cpp
    ui/mainwindow/MainWindowShortcutController.h
    ui/mainwindow/MainWindowShortcutController.cpp
    ui/mainwindow/MainWindowTitleSupport.h
    ui/mainwindow/MainWindowTitleSupport.cpp
    ui/mainwindow/WindowLayoutStateSupport.h
    ui/mainwindow/WindowLayoutStateSupport.cpp
    ui/mainwindow/WindowLayoutStateController.h
    ui/mainwindow/WindowLayoutStateController.cpp
    ui/mainwindow/ServerListController.h
    ui/mainwindow/ServerListController.cpp
    ui/mainwindow/SharePanelWidget.h
    ui/mainwindow/SharePanelWidget.cpp
    ui/mainwindow/StartupOverlayWidget.h
    ui/mainwindow/StartupOverlayWidget.cpp
    ui/mainwindow/ProxyToolbarController.h
    ui/mainwindow/ProxyToolbarController.cpp
    ui/mainwindow/ServerSelectionController.h
    ui/mainwindow/ServerSelectionController.cpp
    ui/mainwindow/ServerActionsController.h
    ui/mainwindow/ServerActionsController.cpp
    ui/mainwindow/StatusBarSupport.h
    ui/mainwindow/StatusBarSupport.cpp
    ui/mainwindow/StatusBarController.h
    ui/mainwindow/StatusBarController.cpp
    ui/mainwindow/LogItemDelegate.h
    ui/mainwindow/LogItemDelegate.cpp
    ui/mainwindow/ServerTableView.h
    ui/mainwindow/ServerTableView.cpp
    ui/models/LogFilterProxyModel.h
    ui/models/LogFilterProxyModel.cpp
    ui/models/LogListModel.h
    ui/models/LogListModel.cpp
    ui/models/ServerFilterProxyModel.h
    ui/models/ServerFilterProxyModel.cpp
    ui/models/ServerTableModel.h
    ui/models/ServerTableModel.cpp
    ui/models/ServerTableResultStyle.h
    ui/models/ServerTableResultMetric.h
    ui/qr/QrCodeRenderer.h
    ui/qr/QrCodeRenderer.cpp
    resources/toolbar_icons.qrc
    ui/tray/TrayController.h
    ui/tray/TrayController.cpp
    ui/tray/TrayMenuSupport.h
    ui/tray/TrayMenuSupport.cpp
)

# The remaining platform services. The UWP loopback exemption has no macOS counterpart -- it
# exists because Windows sandboxes packaged apps away from the loopback interface, which no
# other platform does -- so the composition root gates it on Q_OS_WIN instead of an
# implementation existing here.
if(WIN32)
    list(APPEND SONGBIRD_APP_SOURCES
        platform/windows/ProcessMemory.cpp
        platform/windows/WindowsAutoRunService.h
        platform/windows/WindowsAutoRunService.cpp
        platform/windows/WindowsUwpLoopbackService.h
        platform/windows/WindowsUwpLoopbackService.cpp
        platform/windows/WindowsUwpLoopbackSupport.h
        platform/windows/WindowsUwpLoopbackSupport.cpp
    )
elseif(APPLE)
    list(APPEND SONGBIRD_APP_SOURCES
        platform/macos/MacAutoRunService.h
        platform/macos/MacAutoRunService.cpp
        # macOS has no heap or working-set hand-back worth making; it shares the no-op.
        platform/null/ProcessMemory.cpp
    )
else()
    list(APPEND SONGBIRD_APP_SOURCES
        platform/null/ProcessMemory.cpp
    )
endif()

if(WIN32 AND MSVC)
    # The Windows resource script is generated so the version stamp in VERSIONINFO comes
    # from project(VERSION) (through SONGBIRD_DISPLAY_VERSION) instead of a second literal
    # in the tree; check-version-consistency guards that single source.
    set(SONGBIRD_RC_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/resources/logo.ico")
    set(SONGBIRD_RC_FILEVERSION "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
    set(SONGBIRD_RC_FILEVERSION_STRING "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.0")
    configure_file(
        resources/SongBird.rc.in
        ${CMAKE_CURRENT_BINARY_DIR}/SongBird.rc
        @ONLY
    )
    list(APPEND SONGBIRD_APP_SOURCES
        ${CMAKE_CURRENT_BINARY_DIR}/SongBird.rc
    )
endif()

set(SONGBIRD_TRANSLATION_TS_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/../translations/SongBird_zh_CN.ts
)

set(SONGBIRD_QT_TRANSLATION_QM_FILES)
if(TARGET Qt${QT_VERSION_MAJOR}::qmake)
    get_target_property(SONGBIRD_QMAKE_EXECUTABLE Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
endif()
if(SONGBIRD_QMAKE_EXECUTABLE)
    execute_process(
        COMMAND "${SONGBIRD_QMAKE_EXECUTABLE}" -query QT_INSTALL_TRANSLATIONS
        OUTPUT_VARIABLE SONGBIRD_QT_TRANSLATIONS_DIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
endif()
if(NOT SONGBIRD_QT_TRANSLATIONS_DIR AND QT_VERSION_MAJOR EQUAL 5)
    message(WARNING "Qt translations directory not found. Set SONGBIRD_QT_TRANSLATIONS_DIR manually or ensure qmake is discoverable.")
endif()

# Pre-compiled .qm files kept in the repository. They exist because the Qt used by CI
# (vcpkg's static qt5-base) ships neither lrelease nor Qt's own .qm files, and the
# release pipeline used to skip .qm embedding entirely in that case -- silently
# shipping an English-only binary. Committing the compiled output makes the
# localization independent of which Qt a build happens to find. Regenerate after
# editing a .ts:
#     lrelease translations/SongBird_zh_CN.ts -qm translations/compiled/SongBird_zh_CN.qm
# scripts/check-translations-fresh.ps1 (ctest: translations-fresh) fails when the
# checked-in .qm no longer matches the .ts it was built from.
set(SONGBIRD_COMPILED_TRANSLATIONS_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../translations/compiled"
)

# Qt's own translations. Prefer the copy shipped with the Qt installation so a locally
# installed Qt stays authoritative, and fall back to the checked-in copy.
foreach(SONGBIRD_QT_QM_NAME qt_zh_CN.qm qtbase_zh_CN.qm)
    if(SONGBIRD_QT_TRANSLATIONS_DIR AND EXISTS "${SONGBIRD_QT_TRANSLATIONS_DIR}/${SONGBIRD_QT_QM_NAME}")
        list(APPEND SONGBIRD_QT_TRANSLATION_QM_FILES "${SONGBIRD_QT_TRANSLATIONS_DIR}/${SONGBIRD_QT_QM_NAME}")
    elseif(EXISTS "${SONGBIRD_COMPILED_TRANSLATIONS_DIR}/${SONGBIRD_QT_QM_NAME}")
        list(APPEND SONGBIRD_QT_TRANSLATION_QM_FILES "${SONGBIRD_COMPILED_TRANSLATIONS_DIR}/${SONGBIRD_QT_QM_NAME}")
    endif()
endforeach()

set(SONGBIRD_TRANSLATION_QM_FILES)
if(SONGBIRD_HAS_LINGUISTTOOLS)
    if(QT_VERSION_MAJOR GREATER_EQUAL 6)
        qt_add_translation(SONGBIRD_TRANSLATION_QM_FILES ${SONGBIRD_TRANSLATION_TS_FILES})
    else()
        qt5_add_translation(SONGBIRD_TRANSLATION_QM_FILES ${SONGBIRD_TRANSLATION_TS_FILES})
    endif()

    add_custom_target(songbird_translations ALL DEPENDS ${SONGBIRD_TRANSLATION_QM_FILES})
else()
    # No lrelease available: fall back to the checked-in .qm so the build still
    # produces a localized binary instead of silently producing an English one.
    foreach(SONGBIRD_TS_FILE ${SONGBIRD_TRANSLATION_TS_FILES})
        get_filename_component(SONGBIRD_TS_NAME "${SONGBIRD_TS_FILE}" NAME_WE)
        set(SONGBIRD_COMPILED_QM "${SONGBIRD_COMPILED_TRANSLATIONS_DIR}/${SONGBIRD_TS_NAME}.qm")
        if(EXISTS "${SONGBIRD_COMPILED_QM}")
            list(APPEND SONGBIRD_TRANSLATION_QM_FILES "${SONGBIRD_COMPILED_QM}")
        else()
            message(WARNING
                "Qt LinguistTools is unavailable and ${SONGBIRD_COMPILED_TRANSLATIONS_DIR}/${SONGBIRD_TS_NAME}.qm "
                "does not exist either, so the UI will stay English-only. Run lrelease on "
                "${SONGBIRD_TS_FILE} and commit the result."
            )
        endif()
    endforeach()
endif()

# Generate a .qrc that embeds the compiled .qm files into the executable. This
# deliberately sits outside the LinguistTools branch above: it used to live inside it,
# which meant the entire embedding step was skipped without any message whenever
# lrelease was missing.
if(SONGBIRD_TRANSLATION_QM_FILES OR SONGBIRD_QT_TRANSLATION_QM_FILES)
    set(SONGBIRD_TRANSLATIONS_QRC "${CMAKE_CURRENT_BINARY_DIR}/translations.qrc")
    file(WRITE "${SONGBIRD_TRANSLATIONS_QRC}" "<RCC>\n    <qresource prefix=\"/translations\">\n")
    foreach(qm_file ${SONGBIRD_TRANSLATION_QM_FILES})
        get_filename_component(qm_name "${qm_file}" NAME)
        file(APPEND "${SONGBIRD_TRANSLATIONS_QRC}" "        <file alias=\"${qm_name}\">${qm_file}</file>\n")
    endforeach()
    foreach(qm_file ${SONGBIRD_QT_TRANSLATION_QM_FILES})
        get_filename_component(qm_name "${qm_file}" NAME)
        file(APPEND "${SONGBIRD_TRANSLATIONS_QRC}" "        <file alias=\"${qm_name}\">${qm_file}</file>\n")
    endforeach()
    file(APPEND "${SONGBIRD_TRANSLATIONS_QRC}" "    </qresource>\n</RCC>\n")

    # Ensure .qm files exist before rcc processes the .qrc
    set_source_files_properties("${SONGBIRD_TRANSLATIONS_QRC}" PROPERTIES
        OBJECT_DEPENDS "${SONGBIRD_TRANSLATION_QM_FILES}"
    )

    list(APPEND SONGBIRD_APP_SOURCES "${SONGBIRD_TRANSLATIONS_QRC}")
else()
    message(WARNING
        "No translations will be embedded: neither Qt LinguistTools nor any compiled .qm file was "
        "found. The shipped executable will show an English-only UI."
    )
endif()


add_library(songbird_core_descriptors OBJECT
    runtime/core/CoreDescriptor.h
    runtime/core/CoreDescriptorRegistry.h
    runtime/core/CoreDescriptorRegistry.cpp
    backends/singbox/SingBoxCoreDescriptor.h
    backends/singbox/SingBoxCoreDescriptor.cpp
    backends/mihomo/MihomoCoreDescriptor.h
    backends/mihomo/MihomoCoreDescriptor.cpp
    backends/xray/XrayCoreDescriptor.h
    backends/xray/XrayCoreDescriptor.cpp
)

target_include_directories(songbird_core_descriptors
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(songbird_core_descriptors
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
)

if(MSVC)
    target_compile_options(songbird_core_descriptors PRIVATE /Z7)
endif()

# Code shared by the application and the test targets. It is compiled once
# into one object library and linked into the executable and the tests, so a new
# shared source only has to be registered in SONGBIRD_SHARED_SOURCES.
add_library(songbird_shared_objs OBJECT
    ${SONGBIRD_SHARED_SOURCES}
)

target_include_directories(songbird_shared_objs
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(songbird_shared_objs
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
)

if(MSVC)
    target_compile_options(songbird_shared_objs PRIVATE /Z7)
endif()

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_add_executable(songbird
        MANUAL_FINALIZATION
        WIN32
        app/main.cpp
    )
else()
    add_executable(songbird WIN32 app/main.cpp)
endif()

target_include_directories(songbird
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Keep QtNetwork's bearer plugins out of a static Qt5 link. A static Qt 5.14+ imports every
# plugin type a linked module declares, and for QtNetwork that is "bearer" (generic +
# nativewifi on Windows): each QNetworkAccessManager then brings up a
# QNetworkConfigurationManager whose engines poll the interfaces from their own thread every
# ten seconds, and nativewifi loads wlanapi. Nothing here uses the bearer API (it is
# deprecated in 5.15 and gone in Qt 6), and without it QNAM stops second-guessing
# reachability when the TUN adapter comes and goes. A shared Qt (the Linux and macOS builds)
# loads plugins at run time and has nothing to exclude, so the call is limited to a static
# Qt5 Core. A function, not inline code, so tests/ applies the same rule to its executables.
function(songbird_exclude_qt_bearer_plugins target_name)
    if(NOT QT_VERSION_MAJOR EQUAL 5 OR NOT COMMAND qt5_import_plugins OR NOT TARGET Qt5::Core)
        return()
    endif()
    get_target_property(_songbird_qt_core_type Qt5::Core TYPE)
    if(_songbird_qt_core_type STREQUAL "STATIC_LIBRARY")
        qt5_import_plugins(${target_name} EXCLUDE_BY_TYPE bearer)
    endif()
endfunction()

songbird_exclude_qt_bearer_plugins(songbird)
songbird_exclude_qt_bearer_plugins(songbird_shared_objs)

add_library(songbird_app_objs OBJECT
    ${SONGBIRD_APP_SOURCES}
)

target_include_directories(songbird_app_objs
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(songbird_app_objs
    PUBLIC
        songbird_shared_objs
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
)

if(MSVC)
    target_compile_options(songbird_app_objs PRIVATE /Z7)
endif()

# Static Qt (the CI bundle) turns Q_IMPORT_PLUGIN into per-target import objects; without
# this the object library emits the bearer plugins the executable and the tests exclude.
songbird_exclude_qt_bearer_plugins(songbird_app_objs)
target_sources(songbird PRIVATE $<TARGET_OBJECTS:songbird_app_objs>)
target_compile_definitions(songbird
    PRIVATE
        SONGBIRD_APP_VERSION="${SONGBIRD_DISPLAY_VERSION}"
)

target_link_libraries(songbird
    PRIVATE
        songbird_core_descriptors
        songbird_shared_objs
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
)

set_target_properties(songbird PROPERTIES
    OUTPUT_NAME "SongBird"
)

if(APPLE)
    # A macOS build has to be a bundle: the .app carries the Info.plist that the window
    # server and the Gatekeeper assessment read, and it is what makes the process a GUI
    # application instead of a background one. The MACOSX_BUNDLE keyword is deliberately
    # not added to add_executable above -- it is a Windows-only keyword there -- so the
    # property is set here, where it applies to whichever branch created the target.
    set_target_properties(songbird PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "SongBird"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.songbird.app"
        # CFBundleVersion is compared as a sequence of integers and may not carry a suffix,
        # so it stays numeric; the beta label goes into the two human-readable fields.
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${SONGBIRD_DISPLAY_VERSION}"
        MACOSX_BUNDLE_INFO_STRING "SongBird ${SONGBIRD_DISPLAY_VERSION}"
    )
endif()

# Off by default. A UPX-packed executable is unpacked into freshly allocated, writable memory
# at start-up, so the whole image (code, read-only data, Qt's resources) becomes private,
# committed memory of every SongBird process instead of file-backed pages that Windows can
# share, page in on demand and discard under pressure. A smaller download is not worth a
# Private Bytes figure that grows by roughly the size of the executable.
option(SONGBIRD_ENABLE_UPX "Compress release SongBird executable with UPX when upx is available" OFF)
set(SONGBIRD_UPX_BUILD_TYPES "Release;MinSizeRel" CACHE STRING "Build types that run UPX on SongBird executable")
# Never on macOS. UPX rewrites the Mach-O header of the bundle's main executable, and macOS
# refuses to run an arm64 binary whose signature no longer covers its contents -- so a UPX
# pass there does not produce a smaller application, it produces one that does not start.
if(SONGBIRD_ENABLE_UPX AND NOT APPLE)
    find_program(SONGBIRD_UPX_EXECUTABLE NAMES upx upx.exe)
    if(SONGBIRD_UPX_EXECUTABLE)
        message(STATUS "UPX found: ${SONGBIRD_UPX_EXECUTABLE}")
        if(CMAKE_BUILD_TYPE IN_LIST SONGBIRD_UPX_BUILD_TYPES)
            add_custom_command(TARGET songbird POST_BUILD
                COMMAND "${SONGBIRD_UPX_EXECUTABLE}" -9 "$<TARGET_FILE:songbird>"
                COMMENT "Compressing SongBird executable with UPX"
                VERBATIM
            )
        else()
            message(STATUS "UPX compression skipped for build type: ${CMAKE_BUILD_TYPE}")
        endif()
    else()
        message(STATUS "UPX not found; SongBird executable compression disabled.")
    endif()
endif()

if(TARGET songbird_translations)
    add_dependencies(songbird songbird_translations)
endif()

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_finalize_executable(songbird)
endif()

if(WIN32)
    # Ws2_32 provides ntohs, used when decoding TCP port numbers from GetExtendedTcpTable.
    # The Win32 imports live in shared sources (CoreProcessCleanupService, TunRuntimeService,
    # WindowsSystemProxyService), so they are attached to songbird_shared_objs as well and
    # reach every consumer — including the test targets that link it.
    # Crypt32 provides the DPAPI entry points the Windows secret store uses.
    target_link_libraries(songbird_shared_objs PUBLIC Advapi32 Shell32 Wininet User32 Iphlpapi Ws2_32 Crypt32)
    target_link_libraries(songbird PRIVATE Advapi32 Shell32 Wininet User32 Iphlpapi Ws2_32 Crypt32)
endif()

if(APPLE)
    # The Security framework provides the Keychain entry points the macOS
    # secret store uses. Attached to the shared objects so the test targets
    # that link it get it too.
    target_link_libraries(songbird_shared_objs PUBLIC "-framework Security")
    # The secret store also uses CoreFoundation types and calls
    # (CFDictionaryCreateMutable, CFDataCreate, CFRelease). They live in
    # CoreFoundation, not Security: without this the macOS link fails with
    # undefined symbols (_CFDataCreate, _CFDictionaryCreateMutable) even
    # though every file compiles.
    target_link_libraries(songbird_shared_objs PUBLIC "-framework CoreFoundation")
endif()

if(WIN32)
    # Feed the app manifests to the linker instead of embedding them in .rc files.
    # /MANIFEST:EMBED is not optional: the linker rejects /MANIFESTINPUT: without it
    # (LNK1220: 'MANIFESTINPUT' requires '/MANIFEST:EMBED' specification), so the pair
    # has to travel together.
    #
    # /INCREMENTAL:NO is the other half of that pair, and it is why these two targets
    # are never incrementally linked. MSVC's defaults pass /INCREMENTAL for Debug and
    # RelWithDebInfo, and that combination cannot produce a manifest: the post-link
    # manifest step has no input to work from and dies with
    # "mt.exe : command line error c10100a7: No manifest inputs were specified".
    # The linker itself succeeds and writes the executable; only the step after it
    # fails, so the symptom is a target that links and then reports FAILED. The
    # non-incremental configurations are unaffected, which is why only a Debug tree
    # shows this at all.
    #
    # The price is one full link per relink of the app binary, which is cheap here:
    # songbird takes 1.65 s instead of 1.05 s (212 objects, measured on msvc-tests),
    # and the first link is unchanged because a first link has no .ilk to reuse
    # either way. The binary gets smaller for it -- 14.9 MB instead of 18.1 MB,
    # because incremental linking pads sections and carries an incremental link
    # table -- and /Zi is used rather than /ZI, so no edit-and-continue capability
    # depends on incremental linking here. Release and MinSizeRel already pass
    # /INCREMENTAL:NO, so this only changes the two debug configurations.
    target_link_options(songbird PRIVATE
        LINKER:/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/SongBird.exe.manifest
        LINKER:/MANIFEST:EMBED
        LINKER:/INCREMENTAL:NO)
endif()

# QtNetwork's TLS backend on Windows loads OpenSSL DLLs from beside the
# executable. Without them HTTPS downloads (subscription updates, core/geo
# updates, app updates) fail with "TLS initialization failed". The Qt installer
# ships the matching OpenSSL 1.1.1 DLLs under Tools/QtCreator/bin, so deploy
# them next to each executable when they can be located. Override
# SONGBIRD_OPENSSL_DLL_DIR to point at a different OpenSSL bin directory.
if(WIN32)
    set(SONGBIRD_OPENSSL_DLL_DIR "" CACHE PATH
        "Directory containing OpenSSL DLLs (libssl/libcrypto) for QtNetwork; empty for auto-detection.")
    if(NOT SONGBIRD_OPENSSL_DLL_DIR)
        get_filename_component(SONGBIRD_QT_PREFIX "${Qt${QT_VERSION_MAJOR}_DIR}/../../.." ABSOLUTE)
        foreach(SONGBIRD_OPENSSL_CANDIDATE IN ITEMS
                "${SONGBIRD_QT_PREFIX}/../Tools/QtCreator/bin"
                "${SONGBIRD_QT_PREFIX}/../../Tools/QtCreator/bin"
                "${SONGBIRD_QT_PREFIX}")
            if(EXISTS "${SONGBIRD_OPENSSL_CANDIDATE}/libssl-1_1-x64.dll"
               AND EXISTS "${SONGBIRD_OPENSSL_CANDIDATE}/libcrypto-1_1-x64.dll")
                set(SONGBIRD_OPENSSL_DLL_DIR "${SONGBIRD_OPENSSL_CANDIDATE}")
                break()
            endif()
        endforeach()
    endif()
    if(SONGBIRD_OPENSSL_DLL_DIR)
        set(SONGBIRD_OPENSSL_DLLS
            "${SONGBIRD_OPENSSL_DLL_DIR}/libssl-1_1-x64.dll"
            "${SONGBIRD_OPENSSL_DLL_DIR}/libcrypto-1_1-x64.dll")
        add_custom_command(TARGET songbird POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SONGBIRD_OPENSSL_DLLS}
                "$<TARGET_FILE_DIR:songbird>"
            COMMENT "Deploying OpenSSL DLLs for songbird"
            VERBATIM)
    else()
        message(WARNING "OpenSSL DLLs not found next to SongBird executables. HTTPS downloads will fail with 'TLS initialization failed' until SONGBIRD_OPENSSL_DLL_DIR is set.")
    endif()
endif()

install(TARGETS songbird
    RUNTIME DESTINATION .
    BUNDLE DESTINATION .
)

if(SONGBIRD_TRANSLATION_QM_FILES)
    install(FILES ${SONGBIRD_TRANSLATION_QM_FILES}
        DESTINATION translations
    )
endif()

install(FILES ${SONGBIRD_TRANSLATION_TS_FILES}
    DESTINATION translations
)

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/../README.md
    ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE
    DESTINATION .
)
