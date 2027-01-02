#include "app/AppBootstrap.h"
#include "app/AppBootstrapObjects.h"
#include "app/UiThreadInvocation.h"
#include "appcore/FunctionRuntimeAdapters.h"
#include "app/AutoSwitchCoordinator.h"
#include "app/AppUpdateInstallOutcome.h"
#include "app/AppUpdateInstallService.h"
#include "app/AppUpdateCheckCoordinator.h"
#include "app/ApplicationRestartCoordinator.h"
#include "appcore/AppRuntimeResolver.h"
#include "appcore/LocationGroupLaunch.h"
#include "app/RuntimeStateSnapshotBuilder.h"
#include "app/StartupBanner.h"
#include "app/StartupCorePromptPolicy.h"
#include "app/StartupWindowPolicy.h"
#include "appcore/BackgroundTaskCoordinator.h"
#include "appcore/BackgroundThreadTracker.h"
#include "appcore/LocationGroupScan.h"
#include "app/ConfigBackupCoordinator.h"
#include "app/ConfigPathResolver.h"
#include "appcore/CoreProcessCleanupService.h"
#include "appcore/CoreDiscoveryService.h"
#include "app/CoreUpdateCoordinator.h"
#include "app/DefaultServerSwitchCoordinator.h"
#include "app/SessionFailureFallbackCoordinator.h"
#include "app/GeoResourceUpdateCoordinator.h"
#include "appcore/IUserFeedback.h"
#include "appcore/OutboundLivenessProbeService.h"
#include "appcore/OutboundLocationProbeService.h"
#include "appcore/ProxyRuntimeInterfaces.h"
#include "appcore/ProxySession.h"
#include "appcore/TunSettingsApplyDecision.h"
#include "app/TunAdminMessages.h"
#include "common/AppPaths.h"
#include "domain/models/RuntimeState.h"
#include "app/ServerCollectionCoordinator.h"
#include "app/ServerEditorCoordinator.h"
#include "app/SubscriptionWorkflowCoordinator.h"
#include "common/AppPlatform.h"
#include "common/DialogUtils.h"
#include "common/GitHubUrls.h"
#include "common/LogFileWriter.h"
#include "common/StartupSequencer.h"
#include "common/ThreadShutdown.h"

#include <algorithm>

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>

#include "appcore/LocationCatalog.h"
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QGuiApplication>
#include <QMetaObject>
#include <QMessageBox>
#include <QPointer>
#include <QSessionManager>
#include <QSysInfo>
#include <QThread>
#include <QDateTime>
#include <QTimer>
#include <QUrl>

#include <utility>

#include <functional>
#include <memory>
#include <optional>

#include "appcore/StartupAdminElevation.h"
#include "app/SettingsApplyCoordinator.h"
#include "app/SettingsDialogRunner.h"
#include "app/SettingsWorkflowCoordinator.h"
#include "app/SpeedTestCoordinator.h"
#include "app/SubscriptionAutoUpdateLogic.h"
#include "app/SystemProxyCoordinator.h"
#include "app/TunModeCoordinator.h"
#include "app/NetworkCheckCoordinator.h"
#include "app/ProcessMemoryTrimCoordinator.h"
#include "app/UdpRelayDiagnosisCoordinator.h"
#include "appcore/TunRuntimeState.h"
#include "appcore/TunRuntimeService.h"
#include "common/ServerDisplayName.h"
#include "common/SystemProxyMode.h"
#include "domain/models/Config.h"
#include "domain/models/RoutingProfiles.h"
#include "platform/IAutoRunService.h"
#include "common/DataSizeFormatter.h"
#include "common/GeneratedRuntimeConfigCleanup.h"
#include "common/LocalInboundPorts.h"
#include "common/LoopbackControlEndpoint.h"
#include "runtime/GroupPlan.h"
#include "services/CoreControlApiClient.h"
#include "platform/ISystemProxyService.h"
#include "platform/ITerminalProxyService.h"
#include "platform/TerminalProxyPolicy.h"
#include "platform/IThemePreferenceService.h"
#if defined(Q_OS_WIN)
#include "platform/windows/WindowsSystemProxyChangeWatcher.h"
#include "platform/windows/WindowsThemePreferenceService.h"
#include "platform/windows/WindowsUwpLoopbackService.h"
#endif
#include "persistence/JsonConfigRepository.h"
#include "runtime/ClientConfigWriter.h"
#include "runtime/QtCoreProcessHost.h"
#include "runtime/TunCompatCoreRequirement.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/CoreCatalog.h"
#include "runtime/core/ICoreBackend.h"
#include "services/ConfigBackupService.h"
#include "services/AppUpdateService.h"
#include "services/CoreUpdateService.h"
#include "services/GeoResourceUpdateService.h"
#include "services/RoutingService.h"
#include "services/ServerService.h"
#include "services/SpeedTestController.h"
#include "services/SubscriptionService.h"
#include "subscription/ShareUrlBuilder.h"
#include "ui/dialogs/AboutDialog.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/dialogs/ShortcutsCheatSheetDialog.h"
#include "ui/dialogs/UwpLoopbackDialog.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/theme/AppTheme.h"
#include "ui/tray/TrayController.h"

namespace {

constexpr auto AppReleaseDate = __DATE__;
constexpr int AppUpdateCheckIntervalMs = 24 * 60 * 60 * 1000;

// Severity of a message this process generates, taken from the result that
// carries it. Nothing is inferred from the wording: OperationResult already
// knows whether the operation succeeded or was cancelled, and that was being
// thrown away one call before the line reached the panel.
LogSeverity severityFor(const OperationResult& result)
{
    if (result.success) {
        return LogSeverity::Info;
    }
    return result.cancelled ? LogSeverity::Warning : LogSeverity::Error;
}

// Operating system and architecture as the running process sees them. The OS
// build is part of the answer to a whole class of reports (TUN adapter
// behaviour, system-proxy semantics) and it is the one thing a user cannot be
// relied upon to state correctly.
QString platformSummary()
{
    const QString architecture = QSysInfo::currentCpuArchitecture();
    const QString product = QSysInfo::prettyProductName();
    return product.isEmpty() ? architecture : QStringLiteral("%1 %2").arg(product, architecture);
}

QString proxySessionPhaseName(ProxySession::Phase phase)
{
    switch (phase) {
    case ProxySession::Phase::Stopped:
        return QStringLiteral("Stopped");
    case ProxySession::Phase::EnvironmentCleanup:
        return QStringLiteral("EnvironmentCleanup");
    case ProxySession::Phase::ValidateCoreApplication:
        return QStringLiteral("ValidateCoreApplication");
    case ProxySession::Phase::ValidateRuntimeResources:
        return QStringLiteral("ValidateRuntimeResources");
    case ProxySession::Phase::ValidateCoreConfig:
        return QStringLiteral("ValidateCoreConfig");
    case ProxySession::Phase::StartTunRuntime:
        return QStringLiteral("StartTunRuntime");
    case ProxySession::Phase::StartCoreProcess:
        return QStringLiteral("StartCoreProcess");
    case ProxySession::Phase::CheckOutboundConnection:
        return QStringLiteral("CheckOutboundConnection");
    case ProxySession::Phase::ApplySystemProxy:
        return QStringLiteral("ApplySystemProxy");
    case ProxySession::Phase::Proxying:
        return QStringLiteral("Proxying");
    case ProxySession::Phase::Stopping:
        return QStringLiteral("Stopping");
    }
    return QStringLiteral("Unknown");
}

bool interactivePromptsEnabled()
{
    return !qEnvironmentVariableIsSet("SONGBIRD_NONINTERACTIVE");
}

ProxySession::StartRequest makeProxySessionStartRequest(
    const Config& config,
    const QList<CoreType>& existingCoreTypes,
    bool skipTunCleanup,
    bool showOverlay,
    bool warnOnFailure,
    const std::optional<GroupPlan>& groupPlan = std::nullopt,
    const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint = std::nullopt)
{
    ProxySession::StartRequest request;
    request.config = config;
    request.existingCoreTypes = existingCoreTypes;
    request.skipTunCleanup = skipTunCleanup;
    request.showOverlay = showOverlay;
    request.warnOnFailure = warnOnFailure;
    request.groupPlan = groupPlan;
    request.controlEndpoint = controlEndpoint;
    return request;
}

} // namespace

AppBootstrap::AppBootstrap(
    QString configPath,
    bool startHidden,
    bool skipCoreChecks)
    : configPath_(std::move(configPath))
    , startHidden_(startHidden)
    , skipCoreChecks_(skipCoreChecks)
    , objects_(std::make_unique<AppBootstrapObjects>())
{
}

AppBootstrap::~AppBootstrap()
{
    shuttingDown_.store(true);
    if (objects_->subscriptionWorkflowCoordinator != nullptr) {
        objects_->subscriptionWorkflowCoordinator->cancelActiveUpdate(
            SubscriptionUpdateService::CancellationReason::Shutdown);
    }
    lifetimeGuard_.reset();
    if (objects_->backgroundThreadTracker != nullptr
        && !objects_->backgroundThreadTracker->waitForAll()) {
        // The worker ignored every interruption request for the whole budget. It can still reach
        // the object graph below, so nothing here may be destroyed: unwinding would free exactly
        // what it is about to touch. The tracker has already written the record, which is the only
        // clue that outlives the process.
        abandonProcessAfterStuckThread(
            QStringLiteral("AppBootstrap was destroyed with a background thread still running"));
    }

    if (objects_->proxySession != nullptr && (objects_->proxySession->isCoreRunning() || objects_->proxySession->isTransitioning())) {
        objects_->proxySession->stop(true);
    }
    flushCoreLogSummaries();
}

bool AppBootstrap::run()
{
    wireCoreServices();
    wireProxyStack();
    wireUiObjects();

    const auto trackBackgroundThread = [this](QThread* thread) {
        if (objects_->backgroundThreadTracker != nullptr) {
            objects_->backgroundThreadTracker->track(thread);
        }
    };

    wireUpdateCoordinators(trackBackgroundThread);
    wireWorkflowCoordinators(trackBackgroundThread);
    wireServerCoordinators();
    wireShutdownHooks();

    // The startup tail is declared as data instead of being inlined here: each
    // entry only calls a named method, and the single gate aborts the sequence
    // when the config cannot be reloaded, which is exactly what run() reports
    // as a startup failure.
    StartupSequencer sequencer;
    sequencer.addStep(QStringLiteral("cleanup-orphan-core-processes"), [this]() { cleanupOrphanCoreProcesses(); });
    sequencer.addStep(QStringLiteral("wire-main-window"), [this]() { wireMainWindow(); });
    sequencer.addStep(QStringLiteral("initialize-tray"), [this]() { initializeTray(); });
    sequencer.addStep(QStringLiteral("refresh-existing-core-types"), [this]() { refreshExistingCoreTypes(); });
    sequencer.addStep(QStringLiteral("watch-system-theme"), [this]() { setupSystemThemeWatcher(); });
    sequencer.addStep(QStringLiteral("watch-system-proxy-changes"), [this]() { setupSystemProxyChangeWatcher(); });
    sequencer.addGate(QStringLiteral("reload-config"), [this]() { return reloadConfig(); });
    // After the reload gate, not before: the banner names the log file, and
    // whether there is one depends on the loaded logToFileEnabled
    // preference. Reload warnings therefore precede the banner in the
    // panel; a load failure aborts startup with its dialog either way.
    sequencer.addStep(QStringLiteral("log-startup-banner"), [this]() { logStartupBanner(); });
    sequencer.addStep(QStringLiteral("backup-config"), [this]() { autoBackupCurrentConfig(); });
    sequencer.addStep(QStringLiteral("adopt-managed-system-proxy"), [this]() { adoptManagedSystemProxyOnStartup(); });
    sequencer.addStep(QStringLiteral("present-main-window"), [this]() { presentMainWindowOnStartup(); });
    sequencer.addStep(QStringLiteral("report-pending-app-update"), [this]() { reportPendingAppUpdateOutcome(); });
    sequencer.addStep(QStringLiteral("offer-core-download-on-startup"), [this]() { offerCoreDownloadOnStartup(); });
    sequencer.addStep(QStringLiteral("schedule-app-update-checks"), [this]() { scheduleAppUpdateChecks(); });
    sequencer.addStep(QStringLiteral("schedule-subscription-auto-update"), [this]() { scheduleSubscriptionAutoUpdate(); });

    return sequencer.runAll();
}

void AppBootstrap::initializeTray()
{
    objects_->mainWindow->setHideToTrayEnabled(objects_->trayController->initialize());
}

// First lines in the panel, before anything can fail.
//
// The text itself lives in StartupBanner.h so its content is a value a test can
// assert; this method only supplies what only the running process knows.
void AppBootstrap::logStartupBanner()
{
    const QString logFilePath = !config_.ui().logToFileEnabled || objects_->logFileWriter == nullptr
        ? QString()
        : objects_->logFileWriter->currentFilePath();
    const QStringList lines = startupBannerLines(
        QCoreApplication::applicationVersion(),
        QString::fromLatin1(qVersion()),
        platformSummary(),
        configPath_,
        logFilePath);
    for (const QString& line : lines) {
        appendResult(OperationResult::ok(line));
    }

    // A configuration file outside the executable directory (working
    // directory songbird.json or --config) is legitimate, but it is also
    // how "my settings disappeared" happens when a shortcut's start-in
    // directory changes. Say so where the path is already printed.
    if (QFileInfo(configPath_).dir().absolutePath().compare(
            AppPaths::applicationDirectory(), Qt::CaseInsensitive) != 0) {
        appendResult(
            OperationResult::ok(QCoreApplication::translate(
                "AppBootstrap",
                "Using a configuration file outside the application directory: %1")
                .arg(QDir::toNativeSeparators(configPath_))),
            LogSeverity::Warning);
    }

    // Said out loud rather than left silent. From inside the panel a log file that
    // is not being written looks exactly like one that is, and the user who is
    // about to be asked for it has no other way to find out -- which is the whole
    // failure this feature exists to prevent.
    if (config_.ui().logToFileEnabled
        && (objects_->logFileWriter == nullptr || !objects_->logFileWriter->isEnabled())) {
        appendResult(
            OperationResult::fail(QCoreApplication::translate(
                "AppBootstrap",
                "Could not write the log file; the lines below exist only in this panel.")),
            LogSeverity::Warning);
    }
}

void AppBootstrap::adoptManagedSystemProxyOnStartup()
{
    if (objects_->systemProxyService == nullptr || objects_->proxySession == nullptr) {
        return;
    }

    const bool managedSystemProxyActive = shouldAdoptManagedSystemProxyOnStartup(
        normalizeSystemProxyMode(config_.sysProxyType),
        config_.ui().mainProxyEnabled,
        objects_->systemProxyService->isEnabled());
    objects_->proxySession->adoptManagedSystemProxy(managedSystemProxyActive);
}

void AppBootstrap::presentMainWindowOnStartup()
{
    objects_->mainWindow->show();

    const bool hideRequested = startHidden_ || !config_.ui().showMainOnStartup;
    const bool trayAvailable =
        objects_->trayController != nullptr && objects_->trayController->isAvailable();

    switch (decideStartupWindowAction(hideRequested, trayAvailable)) {
    case StartupWindowAction::ShowNormally:
        break;
    case StartupWindowAction::HideToTray:
        objects_->mainWindow->hide();
        break;
    case StartupWindowAction::ShowMinimizedWithoutTray:
        objects_->mainWindow->showMinimized();
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap", "Start hidden requested, but the system tray is unavailable. The window was minimized instead.")));
        break;
    }

    uiReady_ = true;
}

void AppBootstrap::reportPendingAppUpdateOutcome()
{
    const QString pendingVersion = config_.ui().pendingAppUpdateVersion;
    if (pendingVersion.trimmed().isEmpty() || shuttingDown_.load()) {
        return;
    }

    const QString logPath = QDir(AppPaths::applicationDirectory())
                                .filePath(QStringLiteral("updates/update-songbird.log"));
    QString installLogText;
    QFile logFile(logPath);
    if (logFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // The log is append-only across updates and nothing rotates it, so read
        // only the tail: the verdict line for the pending attempt is at the end
        // by construction. A first line cut in half simply fails to parse as a
        // timestamped verdict in evaluate() and is skipped.
        constexpr qint64 kInstallLogTailBytes = 64 * 1024;
        if (logFile.size() > kInstallLogTailBytes) {
            logFile.seek(logFile.size() - kInstallLogTailBytes);
        }
        installLogText = QString::fromUtf8(logFile.readAll());
    }

    const AppUpdateInstallOutcome::Result outcome = AppUpdateInstallOutcome::evaluate(
        QCoreApplication::applicationVersion(),
        pendingVersion,
        config_.ui().pendingAppUpdateStartedAtMs,
        installLogText,
        QDateTime::currentMSecsSinceEpoch());

    switch (outcome.status) {
    case AppUpdateInstallOutcome::Status::None:
        return;
    case AppUpdateInstallOutcome::Status::Pending:
        // The install script may still be working (it waits for the old process, and
        // this start may be the user relaunching the old executable by hand). Ask again
        // shortly instead of announcing a failure that may not have happened.
        QTimer::singleShot(30000, objects_->mainWindow.get(), [this]() {
            reportPendingAppUpdateOutcome();
        });
        return;
    case AppUpdateInstallOutcome::Status::Applied:
    case AppUpdateInstallOutcome::Status::Failed:
        break;
    }

    // Clear and persist before reporting: the report is once-only even if the tray is
    // unavailable, and a crash after this point must not re-report on the next start.
    // State-file-only, so a primary config that cannot be saved (read-only folder, a
    // newer build's schema) does not resurrect the marker -- and the report -- on
    // every start. If even the state write fails, writePendingAppUpdateMarker has
    // already logged it; reporting now is still better than staying silent.
    writePendingAppUpdateMarker(QString(), 0);

    if (outcome.status != AppUpdateInstallOutcome::Status::Failed) {
        return;
    }

    const QString message = outcome.failureDetail.isEmpty()
        ? QCoreApplication::translate(
              "AppBootstrap",
              "The update to SongBird %1 did not complete. See updates/update-songbird.log for details.")
              .arg(pendingVersion)
        : QCoreApplication::translate("AppBootstrap", "The update to SongBird %1 failed: %2")
              .arg(pendingVersion, outcome.failureDetail);
    appendResult(OperationResult::fail(message));
    if (objects_->userFeedback != nullptr) {
        objects_->userFeedback->showTrayMessage(
            QCoreApplication::translate("AppBootstrap", "Update Failed"), message, true, 15000);
    }
}

void AppBootstrap::scheduleAppUpdateChecks()
{
    QTimer::singleShot(0, objects_->mainWindow.get(), [this]() {
        applyStartupSystemProxyPreference();
    });
    QTimer::singleShot(3000, objects_->mainWindow.get(), [this]() {
        checkAppUpdates(false);
    });
    auto* appUpdateTimer = new QTimer(objects_->mainWindow.get());
    appUpdateTimer->setInterval(AppUpdateCheckIntervalMs);
    QObject::connect(appUpdateTimer, &QTimer::timeout, objects_->mainWindow.get(), [this]() {
        // A 24 h timer can fire in the shutdown window; do not pull a worker into a process
        // that is already tearing its background tasks down.
        if (shuttingDown_.load()) {
            return;
        }
        checkAppUpdates(false);
    });
    appUpdateTimer->start();
}

void AppBootstrap::scheduleSubscriptionAutoUpdate()
{
    // The tick reads the config and the clock every time, so an interval changed in settings
    // takes effect on the next tick without re-arming anything. The due computation applies an
    // exponential failStreak back-off so a dead URL is not retried every tick; the refresh
    // itself rides the manual update path (updateByIds): serial batches, conditional requests --
    // and its token gate already makes a busy tick a silent no-op.
    const auto runDueCheck = [this]() {
        if (objects_->subscriptionWorkflowCoordinator == nullptr
            || objects_->proxySession == nullptr
            || objects_->proxySession->isActivationInProgress()) {
            return;
        }
        const QStringList due = SubscriptionAutoUpdateLogic::dueSubscriptionIds(
            config_, QDateTime::currentMSecsSinceEpoch());
        if (due.isEmpty()) {
            return;
        }
        objects_->subscriptionWorkflowCoordinator->updateByIds(
            due,
            false,
            QCoreApplication::translate(
                "AppBootstrap", "Auto-updating stale subscriptions in the background..."));
    };
    QTimer::singleShot(SubscriptionAutoUpdateLogic::kFirstCheckDelayMs, objects_->mainWindow.get(), runDueCheck);
    auto* autoUpdateTimer = new QTimer(objects_->mainWindow.get());
    autoUpdateTimer->setInterval(SubscriptionAutoUpdateLogic::kCheckIntervalMs);
    QObject::connect(autoUpdateTimer, &QTimer::timeout, objects_->mainWindow.get(), runDueCheck);
    autoUpdateTimer->start();
}

void AppBootstrap::offerCoreDownloadOnStartup()
{
    if (objects_->coreUpdateCoordinator == nullptr || objects_->mainWindow == nullptr) {
        return;
    }

    // A user who installed the portable exe and cannot reach GitHub (directly or
    // through one of the mirrors) has no way to get a core: the log only lists the
    // file names it expected. Offer the install once, and remember that the offer
    // was spent so a declined prompt does not come back on every launch.
    //
    // The prompt is a modal one, and both automation flags exist precisely so nobody
    // has to answer one: --non-interactive says "disable blocking prompts", and
    // --skip-core says "skip startup core detection", which is what this step's
    // decision is made of. The macOS smoke run passes both plus --quit-after-ms, so
    // offering here would park the app on the dialog and it would never quit.
    const int existingCoreCount = static_cast<int>(detectExistingCoreTypes().size());
    if (decideStartupCorePrompt(existingCoreCount,
                                config_.ui().coreSetupPromptShown,
                                skipCoreChecks_,
                                interactivePromptsEnabled())
        != StartupCorePromptDecision::OfferCoreDownload) {
        return;
    }

    config_.ui().coreSetupPromptShown = true;
    persistUiState();

    const QList<CoreType> preferredCoreTypes = sortedCatalogCoreTypes();
    if (preferredCoreTypes.isEmpty()) {
        return;
    }

    // sing-box is the lowest protocolPriority in the catalog, and it is the only
    // core that runs TUIC, AnyTLS and Naive, so it is the right one to offer.
    const CoreType coreType = preferredCoreTypes.first();
    const QString title = QCoreApplication::translate("AppBootstrap", "No proxy core found");
    // Deliberately one line: an embedded "\n" would make the source string an
    // escape sequence the hand-maintained .ts has to reproduce verbatim, and
    // QMessageBox already wraps long prompts on its own.
    const QString prompt = QCoreApplication::translate(
        "AppBootstrap",
        "SongBird needs the %1 core binary to run a server, but none was found next to the "
        "application, the working directory or the configuration file. Download and install it now?")
        .arg(coreTypeDisplayName(coreType));
    if (DialogUtils::askYesNoQuestion(objects_->mainWindow.get(), title, prompt, QMessageBox::Yes)
        != QMessageBox::Yes) {
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap",
            "No core executable was installed. Use Settings > Core to download one later.")));
        return;
    }

    CoreUpdateCoordinator::Request request;
    request.coreTypeValue = static_cast<int>(coreType);
    request.startAfterSuccess = false;
    request.progressContext = objects_->mainWindow.get();
    request.dialogParent = objects_->mainWindow.get();
    // The dialog above already asked, so the coordinator's own confirm step is skipped.
    request.skipConfirmation = true;
    objects_->coreUpdateCoordinator->updateCore(request);
}

// wireMainWindow() and the signal-wiring methods it drives now live in
// AppBootstrapMainWindowWiring.cpp so this file stays a pure composition root.

void AppBootstrap::applyConfiguredTheme()
{
    if (qApp == nullptr) {
        return;
    }

    // Only a "System" preference needs the platform read; for Light/Dark the
    // resolved name is the stored name and the registry is never touched.
    QString systemPreferred;
    if (AppTheme::isSystemThemeName(config_.ui().themeName)
        && objects_->themePreferenceService != nullptr) {
        systemPreferred = objects_->themePreferenceService->preferredThemeName();
    }

    const QString resolved = AppTheme::resolveThemeName(
        config_.ui().themeName,
        systemPreferred,
        AppTheme::lightThemeName());
    if (resolved == appliedThemeName_) {
        return;
    }
    AppTheme::applyApplicationTheme(*qApp, resolved);
    appliedThemeName_ = resolved;
}

void AppBootstrap::setupSystemThemeWatcher()
{
#if !defined(Q_OS_WIN)
    // Only Windows has a broadcast to watch; the other platforms report a
    // preference (or nothing) once at startup and never change it at runtime.
    return;
#else
    if (objects_->themePreferenceService == nullptr || qApp == nullptr) {
        return;
    }

    auto* windowsThemeService = dynamic_cast<WindowsThemePreferenceService*>(
        objects_->themePreferenceService.get());
    if (windowsThemeService == nullptr || !windowsThemeService->startWatching()) {
        return;
    }

    // The OS broadcast is only interesting while the stored preference asks for
    // it; re-applying for Light/Dark would just repaint the same palette.
    QObject::connect(
        windowsThemeService,
        &WindowsThemePreferenceService::preferredThemeChanged,
        qApp,
        [this]() {
            if (!AppTheme::isSystemThemeName(config_.ui().themeName)) {
                return;
            }
            applyConfiguredTheme();
        });
#endif
}

void AppBootstrap::setupSystemProxyChangeWatcher()
{
#if !defined(Q_OS_WIN)
    // Only Windows broadcasts Internet Settings changes; the other platforms
    // keep the existing event-driven sync.
    return;
#else
    if (qApp == nullptr) {
        return;
    }

    // Parented to qApp so it lives as long as the app and needs no member in
    // AppBootstrapObjects: it only emits, and the connect below is its only
    // consumer. The startup sequencer runs this step once.
    auto* watcher = new WindowsSystemProxyChangeWatcher(qApp);
    if (!watcher->startWatching()) {
        watcher->deleteLater();
        return;
    }

    // A re-read only: syncStatusIndicators() sees the live ProxyEnable value
    // and the snapshot turns Inconsistent with the warning below. The proxy is
    // never re-applied here -- a deliberate manual change is not fought.
    QObject::connect(
        watcher,
        &WindowsSystemProxyChangeWatcher::systemProxyChanged,
        qApp,
        [this]() {
            syncStatusIndicators();
        });
#endif
}

void AppBootstrap::syncWindow()
{
    applyConfiguredTheme();

    if (objects_->mainWindow) {
        MainWindowInit init;
        init.config = config_;
        init.existingCoreTypes = existingCoreTypes_;
        objects_->mainWindow->initialize(init);
    }

    if (objects_->trayController != nullptr) {
        objects_->trayController->setServers(
            config_.collection().servers,
            config_.collection().subscriptions,
            config_.currentIndexId);
        objects_->trayController->setRoutings(
            RoutingProfiles::routingItems(config_.collection()),
            config_.collection().routingModeId);
        objects_->trayController->setTunEnabled(config_.tun().tunModeItem.enableTun);
    }

    syncStatusIndicators();
}

bool AppBootstrap::isProxyActivationInProgress() const
{
    return objects_->proxySession != nullptr && objects_->proxySession->isActivationInProgress();
}

void AppBootstrap::syncExternalSystemProxyOffWarning(bool systemProxyEnabled)
{
    if (objects_->proxySession == nullptr) {
        return;
    }

    // A transition is still applying the proxy, so an off value there is the
    // app's own not-yet state, not an external change. Once the core runs
    // outside a transition, the proxy should be on; off then means somebody
    // turned it off outside the app.
    const bool externallyOff = objects_->proxySession->isCoreRunning()
        && !objects_->proxySession->isTransitioning()
        && !systemProxyEnabled;
    const QString warning = QCoreApplication::translate(
        "AppBootstrap",
        "System proxy was turned off outside the app while the session is running. "
        "Traffic is no longer going through the proxy. "
        "Stop the session, then start it again to restore the proxy.");
    const QString currentWarning = objects_->proxySession->serverWarning();
    if (externallyOff) {
        // setServerWarning() deduplicates and emits statusSyncRequested, which
        // re-enters syncStatusIndicators() once; the re-entry sees the warning
        // already set and does not emit again, so the recursion is bounded.
        if (currentWarning != warning) {
            objects_->proxySession->setServerWarning(warning);
        }
    } else if (currentWarning == warning) {
        // Clear only this warning: a health-watch warning set in the meantime
        // is not ours to remove.
        objects_->proxySession->setServerWarning(QString());
    }
}

void AppBootstrap::syncStatusIndicators()
{
    systemProxyMode_ = normalizeSystemProxyMode(config_.sysProxyType);
    const bool systemProxyEnabled = objects_->systemProxyService != nullptr && objects_->systemProxyService->isEnabled();
    syncExternalSystemProxyOffWarning(systemProxyEnabled);
    const bool autoRunEnabled = objects_->autoRunService != nullptr && objects_->autoRunService->isEnabled();
    const VmessItem* currentServer = findServerById(config_.currentIndexId);
    const QString currentServerName = currentServer == nullptr ? QString() : serverDisplayName(*currentServer);
    const QString currentServerLocation = objects_->proxySession != nullptr ? objects_->proxySession->serverLocation() : QString();
    const QString currentServerWarning = objects_->proxySession != nullptr ? objects_->proxySession->serverWarning() : QString();

    // Group activation: while a group session lives, the poller tracks which member the core's
    // auto-select group is on. Started and retargeted here because syncStatusIndicators() is
    // the one place every session transition already funnels through.
    const QList<VmessItem> groupMembers = objects_->proxySession != nullptr
        ? objects_->proxySession->currentGroupMembers()
        : QList<VmessItem>{};
    const int clashApiPort = objects_->proxySession != nullptr ? objects_->proxySession->clashApiPort() : 0;
    const bool groupSessionLive = !groupMembers.isEmpty() && clashApiPort > 0;
    if (objects_->proxyGroupStatusPoller != nullptr) {
        if (groupSessionLive) {
            QStringList memberIds;
            memberIds.reserve(groupMembers.size());
            for (const VmessItem& member : groupMembers) {
                memberIds.append(member.indexId);
            }
            objects_->proxyGroupStatusPoller->start(clashApiPort, objects_->proxySession->clashApiSecret(), memberIds);
        } else {
            objects_->proxyGroupStatusPoller->stop();
            currentInCoreServerId_.clear();
            currentInCoreServerName_.clear();
        }
    }

    if (objects_->mainWindow != nullptr) {
        objects_->mainWindow->setExistingCoreTypes(existingCoreTypes_);
    }
    if (objects_->trayController != nullptr) {
        objects_->trayController->setAutoRunEnabled(autoRunEnabled);
        objects_->trayController->setTunEnabled(config_.tun().tunModeItem.enableTun);
    }

    if (objects_->runtimeState != nullptr && objects_->runtimeStateSnapshotBuilder != nullptr) {
        RuntimeStateSnapshotBuilder::Inputs inputs;
        inputs.config = &config_;
        inputs.currentServerName = currentServerName;
        inputs.currentServerLocation = currentServerLocation;
        inputs.currentServerWarning = currentServerWarning;
        inputs.activeLocationGroupId = groupSessionLive
            ? objects_->proxySession->currentGroupLocationId()
            : QString();
        inputs.activeLocationGroupMemberCount = groupMembers.size();
        inputs.currentInCoreServerId = currentInCoreServerId_;
        inputs.currentInCoreServerName = currentInCoreServerName_;
        inputs.systemProxyUndoWarning = systemProxyUndoWarning_;
        inputs.proxyPhaseName = objects_->proxySession != nullptr ? proxySessionPhaseName(objects_->proxySession->phase()) : QStringLiteral("Stopped");
        inputs.systemProxyMode = systemProxyMode_;
        inputs.systemProxyApplied = systemProxyEnabled;
        inputs.autoRunEnabled = autoRunEnabled;
        inputs.proxyTransitioning = objects_->proxySession != nullptr && objects_->proxySession->isTransitioning();
        inputs.coreRunning = isCoreRunning();
        inputs.coreReady = isCoreReady();
        inputs.outboundReachable = objects_->proxySession != nullptr && objects_->proxySession->outboundReachable();
        inputs.exitUnverified = objects_->proxySession != nullptr && objects_->proxySession->exitUnverified();
        const RuntimeStateSnapshot snapshot = objects_->runtimeStateSnapshotBuilder->buildSnapshot(inputs);
        objects_->runtimeState->applySnapshot(snapshot);
    }

    if (objects_->backgroundTasks != nullptr) {
        objects_->backgroundTasks->syncState();
    }
}

bool AppBootstrap::reloadConfig()
{
    refreshExistingCoreTypes();
    const Config loadedConfig = objects_->repository->load();
    const QString loadError = objects_->repository->lastLoadError().trimmed();
    if (!loadError.isEmpty()) {
        appendResult(OperationResult::fail(loadError));
        DialogUtils::showCritical(
            objects_->mainWindow.get(),
            QCoreApplication::translate("AppBootstrap", "Failed to Load Configuration"),
            loadError);
        return false;
    }

    config_ = loadedConfig;
    applyLogToFilePreference();
    // Same channel for a load that succeeded with a caveat: the primary file was corrupt
    // and a backup was restored, or the file came from a newer build and will not be
    // overwritten. Either way the user should see it in the log, not only in a flag.
    const QString loadWarning = objects_->repository->lastLoadWarning().trimmed();
    if (!loadWarning.isEmpty()) {
        appendResult(OperationResult::ok(loadWarning), LogSeverity::Warning);
    }
    syncWindow();
    if (!uiStateRestored_ && objects_->mainWindow != nullptr) {
        objects_->mainWindow->restoreUiState(config_);
        uiStateRestored_ = true;
        syncStatusIndicators();
    }
    appendResult(OperationResult::ok(
        QCoreApplication::translate("AppBootstrap", "Configuration reloaded from disk.")));
    appendStartupResourceCheckResults();
    // A subscription update can take the last member out of the running location group (the
    // provider dropped every node of that region). Restarting into such a target would only
    // fail the startup checklist with "no server this core can embed", so the target is spent
    // and the reload falls back to the single active server -- the same recovery the delete
    // paths apply (ServerCollectionCoordinator::clearRunningGroupIfEmptied).
    const QString reloadedGroupTarget = config_.ui().activeLocationGroupId.trimmed();
    if (!reloadedGroupTarget.isEmpty()
        && LocationGroupScan::embeddableMembers(config_.collection().servers, reloadedGroupTarget).isEmpty()) {
        config_.ui().activeLocationGroupId.clear();
        if (objects_->serverService != nullptr) {
            appendResult(objects_->serverService->save(config_));
        }
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap", "The active location group no longer has any server; the single active server will be used.")));
        syncStatusIndicators();
    }
    cleanupTerminalProxyLeftover();
    applyTerminalProxyPreference();
    if (uiReady_ && isCoreRunning()) {
        restartCoreIfRunning(
            QCoreApplication::translate("AppBootstrap", "Reloading core after reloading configuration."),
            true);
    }
    return true;
}

void AppBootstrap::applyStartupSystemProxyPreference()
{
    if (config_.ui().mainProxyEnabled) {
        if (skipCoreChecks_) {
            appendResult(OperationResult::ok(QCoreApplication::translate(
                "AppBootstrap", "Startup core checks skipped by command line.")));
        }
        // Startup restore activates the same RuntimePhase machine as a manual connect, and
        // while it runs the background task coordinator holds subscriptions, speed tests and
        // imports. Show the startup overlay so the gate is visible, and a failed restore
        // surfaces as the overlay's failed checklist (retry/close) instead of a silent stop.
        enableSystemProxy(true);
        return;
    }

    // Proxy off for this session. Never force-clear the registry: a user's own enterprise proxy,
    // PAC script or debugging proxy is not ours to delete just because we started with our proxy
    // off (SystemProxyOwnershipPolicy -- ownership, never registry state). Only a captured
    // snapshot proves we touched it; restoring that heals a crash-left proxy and puts the user's
    // settings back. With no snapshot there is nothing of ours to undo, so we leave it alone.
    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->recoverOwnedSystemProxyOnStartup();
    }
}

void AppBootstrap::persistUiState()
{
    if (objects_->mainWindow == nullptr || objects_->serverService == nullptr) {
        return;
    }

    objects_->mainWindow->captureUiState(config_);
    const OperationResult saveResult = objects_->serverService->save(config_);
    if (!saveResult.success) {
        appendResult(OperationResult::fail(QStringLiteral("%1 %2").arg(
            QCoreApplication::translate("AppBootstrap", "Failed to save settings."),
            saveResult.message)));
    }
}

bool AppBootstrap::writePendingAppUpdateMarker(const QString& version, qint64 startedAtMs)
{
    config_.ui().pendingAppUpdateVersion = version;
    config_.ui().pendingAppUpdateStartedAtMs = startedAtMs;
    if (objects_->serverService == nullptr) {
        return false;
    }
    // No captureUiState() first: the window-owned fields in config_ may lag
    // the window, but writing them back unchanged cannot regress what is on
    // disk, and the next full persist captures them fresh. What matters here
    // is that the marker lands even when the primary config cannot be saved.
    const OperationResult saveResult = objects_->serverService->saveState(config_);
    if (!saveResult.success) {
        appendResult(OperationResult::fail(QStringLiteral("%1 %2").arg(
            QCoreApplication::translate("AppBootstrap", "Failed to save settings."),
            saveResult.message)));
        return false;
    }
    return true;
}

void AppBootstrap::appendStartupResourceCheckResults()
{
    QStringList lines;

    if (!config_.currentIndexId.trimmed().isEmpty()
        && findServerById(config_.currentIndexId) == nullptr
        && !config_.collection().servers.isEmpty()) {
        lines.append(QCoreApplication::translate("AppBootstrap",
            "Startup check: The configured default server does not exist. The first available server will be used."));
    }

    int missingCustomConfigCount = 0;
    for (const VmessItem& item : config_.collection().servers) {
        if (item.configType != ConfigType::Custom) {
            continue;
        }

        const QString customConfigPath = resolveCustomConfigPath(item.address);
        if (customConfigPath.trimmed().isEmpty() || !QFileInfo::exists(customConfigPath)) {
            ++missingCustomConfigCount;
        }
    }

    const std::optional<VmessItem> activeServer = resolveActiveServerSnapshot();
    if (activeServer.has_value()) {
        if (activeServer->configType == ConfigType::Custom) {
            const QString customConfigPath = resolveCustomConfigPath(activeServer->address);
            if (customConfigPath.trimmed().isEmpty() || !QFileInfo::exists(customConfigPath)) {
                lines.append(QCoreApplication::translate("AppBootstrap",
                                 "Startup check: Custom config file is missing for default server: %1")
                                 .arg(QDir::toNativeSeparators(customConfigPath)));
            }
        }

        if (!skipCoreChecks_) {
            const CoreInfo coreInfo = resolveCoreInfo(*activeServer);
            if (coreInfo.program.trimmed().isEmpty()) {
                const CoreType runtimeCore = resolveLaunchCoreType(*activeServer);
                const QStringList candidates = resolveCoreCandidates(runtimeCore);
                lines.append(QCoreApplication::translate("AppBootstrap",
                                 "Startup check: No compatible core executable was found for default server \"%1\". Expected one of: %2.")
                                 .arg(elidedServerDisplayName(*activeServer, 64))
                                 .arg(objects_->coreDiscoveryService->expectedCoreFilesText(candidates)));
            }

            for (const CoreType auxiliaryCoreType : resolveAuxiliaryTunCompatCoreTypes(config_, *activeServer, existingCoreTypes_)) {
                const QStringList candidates = resolveCoreCandidates(auxiliaryCoreType);
                if (locateFirstExistingFile(candidates).isEmpty()) {
                    lines.append(QCoreApplication::translate("AppBootstrap",
                                     "Startup check: Default server \"%1\" also needs the %2 core for TUN compatibility. Expected one of: %3.")
                                     .arg(elidedServerDisplayName(*activeServer, 64))
                                     .arg(coreTypeDisplayName(auxiliaryCoreType))
                                     .arg(objects_->coreDiscoveryService->expectedCoreFilesText(candidates)));
                }
            }
        }
    }

    if (missingCustomConfigCount > 0) {
        lines.append(QCoreApplication::translate("AppBootstrap",
            "Startup check: %1 custom server config file(s) are missing.").arg(missingCustomConfigCount));
    }

    for (const QString& line : lines) {
        appendResult(OperationResult::ok(line));
    }

    warnIfLanWithoutPassword();

    // Probe writability once: config/state/backups follow the config
    // directory, core downloads/geo data/updates follow the executable
    // directory. Generated configs and runtime state live under
    // AppData Local, so an unwritable executable directory no longer
    // blocks proxying itself. In a read-only install (e.g. Program
    // Files) every save fails later with errors that never name the
    // cause, so say it up front. No automatic migration: where data
    // lives is the user's choice.
    if (!directoryWritableChecked_) {
        directoryWritableChecked_ = true;
        const auto directoryWritable = [](const QString& directory) {
            if (directory.trimmed().isEmpty()) {
                return true;
            }
            const QString probePath = QDir(directory).filePath(
                QStringLiteral(".songbird-write-probe"));
            QFile probe(probePath);
            if (!probe.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                return false;
            }
            probe.close();
            QFile::remove(probePath);
            return true;
        };
        const QString configDirectory = QFileInfo(configPath_).dir().absolutePath();
        if (!directoryWritable(configDirectory)) {
            appendResult(OperationResult::ok(QCoreApplication::translate(
                "AppBootstrap",
                "The configuration directory is not writable: %1. Settings, subscription updates and backups cannot be saved. Move SongBird to a writable folder or run it with sufficient permissions.").arg(QDir::toNativeSeparators(configDirectory))),
                LogSeverity::Warning);
        }
        const QString applicationDirectory = AppPaths::applicationDirectory();
        if (applicationDirectory.compare(configDirectory, Qt::CaseInsensitive) != 0
            && !directoryWritable(applicationDirectory)) {
            appendResult(OperationResult::ok(QCoreApplication::translate(
                "AppBootstrap",
                "The application directory is not writable: %1. Core downloads, geo data and updates cannot be written there.").arg(QDir::toNativeSeparators(applicationDirectory))),
                LogSeverity::Warning);
        }
    }
}

void AppBootstrap::warnIfLanWithoutPassword()
{
    // LAN listeners without inbound credentials are an open proxy for the
    // whole local network. Warn once per enablement; never block, the user
    // may be on a trusted network and accept it. The flag resets when the
    // condition clears, so re-enabling LAN (or clearing the credentials
    // again) while running warns again.
    const bool lanWithoutPassword = config_.allowLanConnection
        && (config_.inboundUser.trimmed().isEmpty()
            || config_.inboundPassword.trimmed().isEmpty());
    if (lanWithoutPassword && !lanProxyWarningShown_) {
        lanProxyWarningShown_ = true;
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap",
            "LAN connections are allowed but no inbound user/password is set: anyone on the local network can use this proxy. Set an inbound user and password in settings to require authentication.")),
            LogSeverity::Warning);
    } else if (!lanWithoutPassword) {
        lanProxyWarningShown_ = false;
    }
}

void AppBootstrap::appendResult(const OperationResult& result)
{
    appendResult(result, severityFor(result));
}

void AppBootstrap::appendResult(const OperationResult& result, LogSeverity severity)
{
    if (result.message.trimmed().isEmpty()) {
        return;
    }

    QStringList lines;
    const QStringList rawLines = result.message.split(QChar('\n'));
    for (const QString& rawLine : rawLines) {
        const QString line = rawLine.trimmed();
        if (!line.isEmpty()) {
            lines.append(line);
        }
    }

    if (lines.isEmpty()) {
        return;
    }

    if (objects_->mainWindow != nullptr) {
        for (const QString& line : lines) {
            objects_->mainWindow->appendLog(line, severity);
        }
    }
}

void AppBootstrap::showOperationMessage(
    const QString& title,
    const OperationResult& result,
    QWidget* parent,
    bool showDialog)
{
    appendResult(result);
    if (!showDialog || result.message.trimmed().isEmpty() || objects_->mainWindow == nullptr) {
        return;
    }

    QWidget* messageParent = parent != nullptr ? parent : objects_->mainWindow.get();
    if (result.success) {
        DialogUtils::showInformation(messageParent, title, result.message);
        return;
    }

    DialogUtils::showWarning(messageParent, title, result.message);
}

void AppBootstrap::startManagedProxyCoreInternal(
    bool skipTunCleanup,
    bool showStartupOverlay)
{
    if (objects_->proxySession == nullptr) {
        return;
    }

    // Record the group anchor as the current node first, so the plan
    // prepared below (and the app-level auto-switch fallback) is built
    // around a member of the running group.
    recordLocationGroupAnchorAsCurrentNode();
    const std::optional<GroupPlan> groupPlan = prepareGroupPlan();
    objects_->proxySession->start(makeProxySessionStartRequest(
        config_,
        existingCoreTypes_,
        skipTunCleanup,
        showStartupOverlay,
        setCurrentActivationPending_,
        groupPlan,
        prepareControlEndpoint(groupPlan.has_value())));
}

// A group session leaves config.currentIndexId wherever the user last was: a node of another
// country after a switch between groups, the global first node after the anchor was deleted, a
// subscription's first node after an update. The app-level auto-switch -- the promised fallback
// when the whole group fails -- reads that id as the failed node, and a non-member made it give
// up silently. Recording the anchor the session will plan (same plan, same inputs) keeps the
// fallback, the list highlight and the tray check on a member of the running group.
void AppBootstrap::recordLocationGroupAnchorAsCurrentNode()
{
    const QString groupTarget = config_.ui().activeLocationGroupId.trimmed();
    if (groupTarget.isEmpty() || objects_->appRuntimeResolver == nullptr) {
        return;
    }
    const QString anchor = LocationGroupLaunch::anchorToRecord(
        config_.currentIndexId,
        LocationGroupLaunch::plan(*objects_->appRuntimeResolver, config_, groupTarget, existingCoreTypes_));
    if (anchor.isEmpty()) {
        return;
    }
    config_.currentIndexId = anchor;
    if (objects_->serverService != nullptr) {
        const OperationResult saveResult = objects_->serverService->save(config_);
        if (!saveResult.success) {
            appendResult(saveResult);
        }
    }
    syncWindow();
}

void AppBootstrap::stopCore(bool immediate)
{
    // Stopping the core supersedes a core update that stopped it for its
    // install: the update must not restart it afterwards. The session
    // announces the same supersede when the stop reaches it; this covers
    // the windows where it does not (the core already exited and its TUN
    // cleanup or the install itself is still running).
    if (objects_->coreUpdateCoordinator != nullptr) {
        objects_->coreUpdateCoordinator->supersedePendingCoreUpdate();
    }
    setSystemProxyMode(SystemProxyMode::ForcedClear, false, immediate);
}

OperationResult AppBootstrap::removeStaleTunAdapterIfPresent() const
{
    if (objects_->tunRuntimeService == nullptr) {
        return OperationResult::fail(QCoreApplication::translate(
            "AppBootstrap", "TUN runtime service is unavailable."));
    }
    return objects_->tunRuntimeService->removeStaleAdapterIfPresent();
}

void AppBootstrap::cleanupOrphanCoreProcesses()
{
    if (objects_->coreProcessCleanupService == nullptr) {
        return;
    }

    const QStringList terminatedProcesses = objects_->coreProcessCleanupService->cleanupOrphanCoreProcesses();
    if (!terminatedProcesses.isEmpty()) {
        appendResult(OperationResult::ok(
            QCoreApplication::translate("AppBootstrap", "Cleaned up orphan core processes: %1").arg(terminatedProcesses.join(QStringLiteral(", ")))));
        appendResult(removeStaleTunAdapterIfPresent());
    }
}

void AppBootstrap::cleanupCoreProcessesUsingConfiguredPorts()
{
    if (objects_->coreProcessCleanupService == nullptr) {
        return;
    }

    const QStringList terminatedProcesses =
        objects_->coreProcessCleanupService->cleanupCoreProcessesUsingConfiguredPorts(config_);
    if (!terminatedProcesses.isEmpty()) {
        appendResult(OperationResult::ok(
            QCoreApplication::translate("AppBootstrap", "Cleaned up core processes using configured ports: %1")
                .arg(terminatedProcesses.join(QStringLiteral(", ")))));
    }
}

void AppBootstrap::cancelActiveBackgroundTask()
{
    if (objects_->backgroundTasks == nullptr) {
        return;
    }
    switch (objects_->backgroundTasks->active()) {
    case BackgroundTaskCoordinator::Kind::SpeedTest:
        if (objects_->speedTestCoordinator != nullptr) {
            objects_->speedTestCoordinator->cancelActiveSpeedTest();
        }
        break;
    case BackgroundTaskCoordinator::Kind::SubscriptionUpdate:
        if (objects_->subscriptionWorkflowCoordinator != nullptr) {
            objects_->subscriptionWorkflowCoordinator->cancelActiveUpdate();
        }
        break;
    case BackgroundTaskCoordinator::Kind::None:
    case BackgroundTaskCoordinator::Kind::AppUpdate:
    case BackgroundTaskCoordinator::Kind::CoreUpdate:
    case BackgroundTaskCoordinator::Kind::GeoUpdate:
        break;
    }
}

void AppBootstrap::cancelBackgroundTasksForProxyStartup()
{
    const BackgroundTaskCoordinator::Kind activeKind = objects_->backgroundTasks == nullptr
        ? BackgroundTaskCoordinator::Kind::None
        : objects_->backgroundTasks->active();

    if (objects_->speedTestCoordinator != nullptr && objects_->backgroundTasks != nullptr
        && activeKind == BackgroundTaskCoordinator::Kind::SpeedTest) {
        objects_->speedTestCoordinator->cancelActiveSpeedTest();
    }

    if (activeKind == BackgroundTaskCoordinator::Kind::SubscriptionUpdate) {
        // Start is the user's explicit intent, so the update yields without a
        // confirmation -- but not silently: this line is the record of why
        // the update stopped, and the worker's own result names the same
        // reason if it is ever surfaced.
        appendResult(OperationResult::cancel(QCoreApplication::translate(
            "AppBootstrap", "Cancelling the subscription update to start the proxy.")));
        if (objects_->subscriptionWorkflowCoordinator != nullptr) {
            objects_->subscriptionWorkflowCoordinator->cancelActiveUpdate(
                SubscriptionUpdateService::CancellationReason::Startup);
        }
        if (objects_->mainWindow != nullptr) {
            objects_->mainWindow->setSubscriptionUpdateRunning(false);
        }
    }

    if (objects_->backgroundThreadTracker != nullptr) {
        objects_->backgroundThreadTracker->requestInterruptionAll();
    }

    if (objects_->backgroundTasks != nullptr) {
        objects_->backgroundTasks->cancelActive();
    }
}

void AppBootstrap::restartCoreIfRunning(const QString& reason, bool showStartupOverlay)
{
    if (objects_->proxySession == nullptr || !isCoreRunning()) {
        setCurrentActivationPending_ = false;
        return;
    }

    if (!reason.isEmpty()) {
        appendResult(OperationResult::ok(reason));
    }
    // Record the group anchor as the current node first, so the plan
    // prepared below (and the app-level auto-switch fallback) is built
    // around a member of the running group.
    recordLocationGroupAnchorAsCurrentNode();
    const std::optional<GroupPlan> groupPlan = prepareGroupPlan();
    objects_->proxySession->restartIfRunning(
        makeProxySessionStartRequest(
            config_,
            existingCoreTypes_,
            false,
            showStartupOverlay,
            setCurrentActivationPending_,
            groupPlan,
            prepareControlEndpoint(groupPlan.has_value())));
}

bool AppBootstrap::saveSystemProxyMode(SystemProxyMode mode)
{
    if (objects_->systemProxyCoordinator == nullptr) {
        appendResult(OperationResult::fail(QCoreApplication::translate(
            "AppBootstrap", "System proxy mode cannot be changed before the configuration service is ready.")));
        return false;
    }

    return objects_->systemProxyCoordinator->saveMode(mode);
}

void AppBootstrap::setSystemProxyMode(
    SystemProxyMode mode,
    bool skipTunCleanup,
    bool immediateStop,
    bool showStartupOverlay)
{
    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->setMode(mode, skipTunCleanup, immediateStop, showStartupOverlay);
    }
}

void AppBootstrap::clearProxyStateAfterCoreStopped()
{
    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->clearStateAfterCoreStopped();
    }
}

Config AppBootstrap::currentUiSnapshot() const
{
    Config snapshot = config_;
    // Before the saved UI state has been restored into the window, the
    // widgets still hold their defaults and capturing them would read
    // "subscription view, no location" over the persisted choice (an
    // autostart before restore must follow the saved mode). After
    // restore, the window is the current truth and config_ is the stale
    // checkpoint copy.
    if (objects_->mainWindow != nullptr && uiStateRestored_) {
        objects_->mainWindow->captureUiState(snapshot);
    }
    return snapshot;
}

QString AppBootstrap::currentSelectedLocationId() const
{
    return currentUiSnapshot().ui().mainSelectedLocationId;
}

bool AppBootstrap::groupModeEnabled(const Config& uiSnapshot) const
{
    // mainGroupByLocation and the selected location come from the
    // snapshot of what is on screen; autoSwitchInGroup is persisted the
    // moment its menu item toggles, so the snapshot's copy (taken from
    // config_) is already current.
    return uiSnapshot.ui().mainGroupByLocation && uiSnapshot.ui().autoSwitchInGroup;
}

std::optional<GroupPlan> AppBootstrap::prepareGroupPlan()
{
    groupPlanActive_ = false;
    pendingGroupNodeCount_ = 0;
    controlApiGroupName_.clear();
    const Config uiSnapshot = currentUiSnapshot();
    if (!groupModeEnabled(uiSnapshot)) {
        return std::nullopt;
    }
    const VmessItem* current = findServerById(config_.currentIndexId);
    if (current == nullptr || current->configType == ConfigType::Custom) {
        // No current node to guarantee in the subset, or a Custom config
        // that would ignore the plan entirely: fixed-node mode.
        return std::nullopt;
    }
    const QString selectedLocationId = uiSnapshot.ui().mainSelectedLocationId.trimmed();
    const QString locationId = !selectedLocationId.isEmpty()
        ? selectedLocationId
        : LocationCatalog::resolvedLocationId(*current);
    if (locationId.isEmpty()) {
        return std::nullopt;
    }
    QList<VmessItem> groupNodes;
    bool currentInGroup = false;
    for (const VmessItem& server : config_.collection().servers) {
        if (LocationCatalog::resolvedLocationId(server) == locationId) {
            groupNodes.append(server);
            currentInGroup = currentInGroup
                || server.indexId.trimmed() == current->indexId.trimmed();
        }
    }
    if (!currentInGroup) {
        // Browsing another location's tab: the subset still has to
        // contain the current node (buildGroupPlan guarantees it a slot),
        // so it joins the candidate list explicitly.
        groupNodes.append(*current);
    }
    GroupPlan plan = buildGroupPlan(
        groupNodes, config_.defaults().speedPingTestUrl, {}, current->indexId);
    if (!plan.isValid()) {
        return std::nullopt;
    }
    // Prepared, not active: groupPlanActive_ is set from the rendered
    // outcome once the session writes the config, and the log line waits
    // for activation to confirm the group really rendered.
    controlApiGroupName_ = plan.resolvedGroupName();
    pendingGroupNodeCount_ = plan.nodes.size();
    return plan;
}

void AppBootstrap::syncGroupPlanActiveFromSession()
{
    groupPlanActive_ = groupPlanActuallyActive();
    if (groupPlanActive_ && pendingGroupNodeCount_ > 0) {
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap", "Location group mode: core selects among %1 nodes.")
            .arg(pendingGroupNodeCount_)));
        pendingGroupNodeCount_ = 0;
    }
}

bool AppBootstrap::groupPlanActuallyActive() const
{
    return objects_->proxySession != nullptr
        && objects_->proxySession->groupPlanRendered();
}

std::optional<LoopbackControlEndpoint::Endpoint> AppBootstrap::prepareControlEndpoint(bool groupPrepared)
{
    Q_UNUSED(groupPrepared)
    // The endpoint is prepared for every sing-box/mihomo session: the
    // connections table reads it whether or not the status-bar traffic
    // readout is on. It stays loopback-only with a random secret.
    // Xray has no Clash-compatible control API and a Custom config is
    // copied verbatim: neither can embed an endpoint, so none is
    // generated for them. (The writer strips it again as a second line
    // of defence, and polling keys off the rendered outcome.)
    const std::optional<VmessItem> activeServer = resolveActiveServerSnapshot();
    if (activeServer.has_value()
        && (activeServer->configType == ConfigType::Custom
            || resolveLaunchCoreType(*activeServer) == CoreType::Xray)) {
        return std::nullopt;
    }
    LoopbackControlEndpoint::Endpoint endpoint = LoopbackControlEndpoint::generate(
        {LocalInboundPorts::httpPort(config_), effectiveLocalPort(config_.localPort),
         LocalInboundPorts::locationProbePort(config_)});
    if (!endpoint.isValid()) {
        return std::nullopt;
    }
    return endpoint;
}

QString AppBootstrap::groupModeStatusText() const
{
    // The session's rendered outcome, not the prepared plan: a fallback
    // to the fixed node shows no group status at all.
    if (!groupPlanActuallyActive()) {
        return {};
    }
    if (coreSelectedNodeId_.isEmpty()) {
        return QCoreApplication::translate("AppBootstrap", "Group: %1").arg(controlApiGroupName_);
    }
    const VmessItem* node = findServerById(coreSelectedNodeId_);
    const QString name = node != nullptr && !node->remarks.trimmed().isEmpty()
        ? node->remarks.trimmed() : coreSelectedNodeId_;
    return QCoreApplication::translate("AppBootstrap", "Group node: %1").arg(name);
}

void AppBootstrap::startControlApiPolling()
{
    syncGroupPlanActiveFromSession();
    if (objects_->coreControlApiClient == nullptr
        || objects_->proxySession == nullptr) {
        return;
    }
    // Only poll an endpoint the written config actually embedded, at the
    // address the session currently holds (a crash restart regenerates
    // it). A group that fell back to the fixed node is not polled: the
    // group name goes in only when the group really rendered, so fixed
    // mode with realtime traffic polls traffic alone.
    const std::optional<LoopbackControlEndpoint::Endpoint> rendered =
        objects_->proxySession->renderedControlEndpoint();
    if (!rendered.has_value()) {
        // Xray / Custom: no per-connection API, the diagnostics panel
        // drops its tab bar and shows the log alone.
        stopControlApiPolling();
        return;
    }
    if (objects_->mainWindow != nullptr) {
        objects_->mainWindow->setConnectionsTabAvailable(true);
    }
    CoreControlApiClient::Endpoint endpoint;
    endpoint.baseUrl = rendered->baseUrl();
    endpoint.secret = rendered->secret;
    endpoint.proxyGroup = groupPlanActive_ ? controlApiGroupName_ : QString();
    endpoint.pollIntervalMs = 1000;
    objects_->coreControlApiClient->start(endpoint);
}

void AppBootstrap::stopControlApiPolling()
{
    if (objects_->coreControlApiClient != nullptr) {
        objects_->coreControlApiClient->stop();
    }
    coreSelectedNodeId_.clear();
    if (objects_->mainWindow != nullptr) {
        objects_->mainWindow->setRealtimeTrafficText(QString());
        objects_->mainWindow->setCoreSelectedNodeText(QString());
        objects_->mainWindow->setConnectionsTabAvailable(false);
    }
}

void AppBootstrap::cleanupRuntimeForExit(bool windowsShutdown)
{
    stopControlApiPolling();
    restoreTerminalProxy();
    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->cleanupRuntimeForExit(windowsShutdown);
    }
    // Generated configs carry node credentials (a whole group in group
    // mode); they are regenerated on every start, so remove them on exit
    // (and on stop, via the stopped/failed handlers).
    removeGeneratedRuntimeConfigs();
}

void AppBootstrap::removeGeneratedRuntimeConfigs()
{
    // A custom server's source file is user data even when it sits at a
    // generated-looking path; preserve every custom source so cleanup
    // only removes scratch this app generated.
    QStringList preservedPaths;
    for (const VmessItem& item : config_.collection().servers) {
        if (item.configType == ConfigType::Custom) {
            preservedPaths.append(resolveCustomConfigPath(item.address));
        }
    }
    GeneratedRuntimeConfigCleanup::removeGeneratedConfigs(preservedPaths);
}

void AppBootstrap::applyLogToFilePreference()
{
    // Detaching the writer stops file writes from the next line on;
    // re-attaching resumes them. Lines logged while detached stay
    // panel-only, which is the point of the opt-out.
    if (objects_->mainWindow != nullptr && objects_->logFileWriter != nullptr) {
        objects_->mainWindow->setLogFileWriter(
            config_.ui().logToFileEnabled ? objects_->logFileWriter.get() : nullptr);
    }
}

void AppBootstrap::applyTerminalProxyPreference()
{
    if (objects_->terminalProxyService == nullptr) {
        return;
    }
    if (!config_.ui().terminalProxyEnabled) {
        restoreTerminalProxy();
        return;
    }
    if (objects_->proxySession == nullptr || !objects_->proxySession->isActive()) {
        return;
    }
    if (!config_.terminalProxySnapshot().valid) {
        config_.terminalProxySnapshot() = objects_->terminalProxyService->capture();
        if (config_.terminalProxySnapshot().valid && objects_->serverService != nullptr) {
            // Persisted immediately: a killed process must still be able to
            // put the user's own variables back on the next launch.
            objects_->serverService->save(config_);
        }
    }
    const int httpPort = LocalInboundPorts::httpPort(config_);
    const QString noProxy = config_.terminalProxySnapshot().noProxy.has_value()
        ? QString() : TerminalProxyPolicy::defaultNoProxy();
    if (objects_->terminalProxyService->enable(
            TerminalProxyPolicy::proxyUrl(httpPort), noProxy)) {
        terminalProxyApplied_ = true;
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap",
            "Terminal proxy environment variables set for newly opened terminals.")));
    } else {
        appendResult(OperationResult::fail(QCoreApplication::translate(
            "AppBootstrap", "Failed to set terminal proxy environment variables.")),
            LogSeverity::Warning);
    }
}

bool AppBootstrap::restoreTerminalProxy()
{
    if (objects_->terminalProxyService == nullptr || !terminalProxyApplied_) {
        return true;
    }
    bool cleared = false;
    if (TerminalProxyPolicy::shouldRestoreOnShutdown(
            config_.terminalProxySnapshot())) {
        cleared = objects_->terminalProxyService->restore(config_.terminalProxySnapshot());
    } else {
        // No snapshot to put back, or the snapshot itself is our own value:
        // removing our variables is the whole undo.
        cleared = objects_->terminalProxyService->disable();
    }
    if (!cleared) {
        // Keep the snapshot (and the applied flag) so a later stop, exit or
        // next launch can retry putting the user's own variables back.
        // Clearing it here, or falling back to disable() after a failed
        // restore, would delete the user's values with no record left to
        // restore from. Persist as-is: the snapshot may only exist in
        // memory if its capture-time save failed.
        if (objects_->serverService != nullptr) {
            objects_->serverService->save(config_);
        }
        appendResult(OperationResult::fail(QCoreApplication::translate(
            "AppBootstrap",
            "Failed to restore terminal proxy environment variables; will retry on next start.")),
            LogSeverity::Warning);
        return false;
    }
    terminalProxyApplied_ = false;
    config_.terminalProxySnapshot() = TerminalProxySnapshot{};
    if (objects_->serverService != nullptr) {
        objects_->serverService->save(config_);
    }
    return true;
}

void AppBootstrap::cleanupTerminalProxyLeftover()
{
    if (terminalProxyLeftoverChecked_ || objects_->terminalProxyService == nullptr) {
        return;
    }
    terminalProxyLeftoverChecked_ = true;
    // Recognise our value at any port, not just the configured one: the
    // port may have been changed since the session that left it behind.
    const TerminalProxySnapshot current = objects_->terminalProxyService->capture();
    const bool leftover = current.valid
        && ((current.httpProxy.has_value()
                && TerminalProxyPolicy::isOurValue(*current.httpProxy))
            || (current.httpsProxy.has_value()
                && TerminalProxyPolicy::isOurValue(*current.httpsProxy))
            || (current.allProxy.has_value()
                && TerminalProxyPolicy::isOurValue(*current.allProxy)));
    if (!leftover) {
        return;
    }
    // A previous session died while proxying. Restore the persisted
    // snapshot when there is one; otherwise just remove our values so new
    // terminals are not pointed at a dead port. A failed restore keeps
    // the snapshot and reports itself; only claim removal on success.
    terminalProxyApplied_ = true;
    if (restoreTerminalProxy()) {
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap", "Removed terminal proxy variables left by a previous session.")),
            LogSeverity::Warning);
    }
}

void AppBootstrap::enableSystemProxy(bool showStartupOverlay)
{
    // TUN already on in the saved config but this process is not elevated
    // (the usual case: TUN was left on, SongBird relaunched normally).
    // Starting would only fail in the session with "Administrator
    // permission is required for TUN", so offer the same administrator
    // restart the TUN toggle and the settings save already offer, and
    // persist the proxy-on intent so the elevated instance resumes it.
    if (isTunRuntimeBlocked(config_, isWindowsPlatform(), isProcessElevated())) {
        if (askRestartAsAdministratorForTun()) {
            persistUiState();
            config_.ui().mainProxyEnabled = true;
            config_.sysProxyType = toLegacySystemProxyModeValue(SystemProxyMode::ForcedChange);
            if (objects_->serverService != nullptr) {
                const OperationResult saveResult = objects_->serverService->save(config_);
                if (!saveResult.success) {
                    appendResult(saveResult);
                }
            }
            if (!restartApplication(true)) {
                appendResult(OperationResult::fail(tunAdminRestartFailureMessage()));
                syncStatusIndicators();
            }
        } else {
            appendResult(OperationResult::fail(QCoreApplication::translate(
                "AppBootstrap",
                "TUN mode requires administrator privileges on Windows. Run SongBird as administrator before starting the core.")));
            syncStatusIndicators();
        }
        return;
    }

    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->enable(showStartupOverlay);
    }
}

void AppBootstrap::retryCoreStartup(bool showStartupOverlay)
{
    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->retryStartup(showStartupOverlay);
    }
}

void AppBootstrap::autoSwitchWithinGroupOnFailure()
{
    // The whole decision moved to AutoSwitchCoordinator (guards, warm data, probe round,
    // round robin, exhaustion ceiling); this stays as the failed-signal's single named entry.
    if (objects_->autoSwitchCoordinator != nullptr) {
        objects_->autoSwitchCoordinator->handleSessionFailure();
    }
}

void AppBootstrap::disableSystemProxy()
{
    // The user's own stop supersedes a core update that stopped the core
    // for its install (see stopCore): no install over it, no restart after
    // it.
    if (objects_->coreUpdateCoordinator != nullptr) {
        objects_->coreUpdateCoordinator->supersedePendingCoreUpdate();
    }
    if (objects_->systemProxyCoordinator != nullptr) {
        objects_->systemProxyCoordinator->disable();
    }
}

void AppBootstrap::setAutoRunEnabled(bool enabled)
{
    if (config_.ui().autoRunEnabled == enabled) {
        syncStatusIndicators();
        return;
    }

    Config updatedConfig = config_;
    updatedConfig.ui().autoRunEnabled = enabled;
    applySettingsDialogResult(updatedConfig);
}

void AppBootstrap::setTunEnabled(bool enabled)
{
    if (objects_->tunModeCoordinator == nullptr) {
        appendResult(OperationResult::fail(QCoreApplication::translate(
            "AppBootstrap", "TUN mode cannot be changed before the configuration service is ready.")));
        syncStatusIndicators();
        return;
    }

    objects_->tunModeCoordinator->setEnabled(enabled);
}

void AppBootstrap::importFromClipboard()
{
    const QString text = QApplication::clipboard() == nullptr
        ? QString()
        : QApplication::clipboard()->text().trimmed();
    if (text.isEmpty()) {
        appendResult(OperationResult::fail(QCoreApplication::translate("AppBootstrap", "Clipboard text is empty.")));
        return;
    }

    if (objects_->subscriptionWorkflowCoordinator != nullptr) {
        objects_->subscriptionWorkflowCoordinator->importClipboard(text);
    }
}

void AppBootstrap::updateCurrentSubscription(const QString& subscriptionId)
{
    const QString trimmedSubscriptionId = subscriptionId.trimmed();
    if (trimmedSubscriptionId.isEmpty()) {
        appendResult(OperationResult::fail(
            QCoreApplication::translate(
                "AppBootstrap",
                "Select a specific subscription tab before updating the current subscription.")));
        return;
    }

    // The id is the subscription's identity here, not the row it happens to sit in: the coordinator
    // takes ids, and looking the id up only to hand back a position would let a list reordered
    // underneath address a different subscription.
    const bool known = std::any_of(
        config_.collection().subscriptions.cbegin(),
        config_.collection().subscriptions.cend(),
        [&trimmedSubscriptionId](const SubItem& item) { return item.id.trimmed() == trimmedSubscriptionId; });
    if (!known) {
        appendResult(OperationResult::fail(
            QCoreApplication::translate(
                "AppBootstrap",
                "The selected subscription could not be found.")));
        return;
    }

    if (objects_->subscriptionWorkflowCoordinator != nullptr) {
        objects_->subscriptionWorkflowCoordinator->updateSelected(QStringList{trimmedSubscriptionId});
    }
}

void AppBootstrap::updateCurrentSubscriptionViaProxy(const QString& subscriptionId)
{
    const QString trimmedSubscriptionId = subscriptionId.trimmed();
    if (trimmedSubscriptionId.isEmpty()) {
        appendResult(OperationResult::fail(
            QCoreApplication::translate(
                "AppBootstrap",
                "Select a specific subscription tab before updating the current subscription.")));
        return;
    }

    if (objects_->subscriptionWorkflowCoordinator != nullptr) {
        objects_->subscriptionWorkflowCoordinator->updateByIds(
            QStringList{trimmedSubscriptionId},
            true,
            QCoreApplication::translate("AppBootstrap", "Updating the current subscription through the local proxy..."));
    }
}

void AppBootstrap::handleRoutingSelectionResult(
    const OperationResult& result,
    const QString& previousRoutingModeId)
{
    appendResult(result);
    syncWindow();

    if (result.success
        && isCoreRunning()
        && previousRoutingModeId != config_.collection().routingModeId) {
        restartCoreIfRunning(QCoreApplication::translate(
            "AppBootstrap", "Reloading core to apply routing changes."), true);
    }
}

void AppBootstrap::autoBackupCurrentConfig()
{
    if (objects_->configBackupCoordinator != nullptr) {
        objects_->configBackupCoordinator->autoBackupCurrentConfig();
    }
}

void AppBootstrap::restoreConfigFromBackup()
{
    if (objects_->configBackupCoordinator != nullptr) {
        objects_->configBackupCoordinator->restoreConfigFromBackup();
    }
}

void AppBootstrap::checkAppUpdates(bool manual)
{
    if (objects_->appUpdateCheckCoordinator != nullptr) {
        objects_->appUpdateCheckCoordinator->checkAppUpdates(manual);
    }
}

void AppBootstrap::openSettingsDialog(int initialTab)
{
    if (objects_->settingsWorkflowCoordinator != nullptr) {
        objects_->settingsWorkflowCoordinator->openSettingsDialog(initialTab);
    }
}

void AppBootstrap::applySettingsDialogResult(const Config& updatedConfig)
{
    if (objects_->settingsApplyCoordinator == nullptr) {
        return;
    }
    const bool terminalProxyWasEnabled = config_.ui().terminalProxyEnabled;
    objects_->settingsApplyCoordinator->apply(updatedConfig);
    // A terminal-proxy toggle takes effect now, not at the next
    // activation: enabling while a session is active sets the variables,
    // disabling restores the user's values immediately. Comparing the
    // post-save config also covers a failed save, which reverts config_
    // and so reports no change. A simultaneous core restart re-applies
    // on activation with the new port.
    if (config_.ui().terminalProxyEnabled != terminalProxyWasEnabled) {
        applyTerminalProxyPreference();
    }
    // Same immediate shape for on-disk logging.
    applyLogToFilePreference();
    // Same for the LAN warning: enabling LAN (or clearing the inbound
    // credentials) in settings warns at save time.
    warnIfLanWithoutPassword();
}

void AppBootstrap::openAboutDialog()
{
    if (objects_->mainWindow == nullptr) {
        return;
    }

    AboutDialog dialog(objects_->mainWindow.get());
    dialog.setRepoUrl(songbirdProjectPageUrl());
    dialog.setVersion(QCoreApplication::applicationVersion());
    dialog.setReleaseDate(QString::fromLatin1(AppReleaseDate));
    dialog.setConfigPath(QDir::toNativeSeparators(resolveConfigPath()));
    dialog.setProxyActive(isCoreReady());
    dialog.exec();
}

void AppBootstrap::openShortcutsCheatSheet()
{
    if (objects_->mainWindow == nullptr) {
        return;
    }

    ShortcutsCheatSheetDialog dialog(objects_->mainWindow.get());
    dialog.exec();
}

void AppBootstrap::openUwpLoopbackDialog()
{
#if !defined(Q_OS_WIN)
    // The UWP loopback exemption exists because Windows sandboxes packaged applications
    // away from the loopback interface; no other platform has that rule, so there is no
    // implementation to construct here. MainWindow also hides the menu entry off Windows,
    // which already makes this body unreachable -- it is guarded rather than deleted
    // because WindowsUwpLoopbackService is the only IUwpLoopbackService implementation
    // there is, while UwpLoopbackDialog itself is still compiled on every platform.
    return;
#else
    if (objects_->mainWindow == nullptr) {
        return;
    }

    if (uwpLoopbackDialog_.isNull()) {
        // The composition root picks the concrete platform service, the same way
        // AppBootstrapServiceWiring builds WindowsAutoRunService and WindowsSystemProxyService;
        // the dialog only ever sees IUwpLoopbackService.
        UwpLoopbackDialog::Dependencies dependencies;
        dependencies.loopbackService = std::make_shared<WindowsUwpLoopbackService>();
        dependencies.isProcessElevated = []() { return isProcessElevated(); };
        uwpLoopbackDialog_ = new UwpLoopbackDialog(objects_->mainWindow.get(), std::move(dependencies));
        uwpLoopbackDialog_->setAttribute(Qt::WA_DeleteOnClose, false);
    }

    if (uwpLoopbackDialog_->isVisible()) {
        uwpLoopbackDialog_->raise();
        uwpLoopbackDialog_->activateWindow();
        return;
    }

    uwpLoopbackDialog_->exec();
#endif
}

void AppBootstrap::openExternalUrl(const QString& url)
{
    if (url.trimmed().isEmpty()) {
        return;
    }

    if (!QDesktopServices::openUrl(QUrl(url))) {
        appendResult(OperationResult::fail(
            QCoreApplication::translate("AppBootstrap", "Failed to open the requested link.")));
    }
}

bool AppBootstrap::askRestartAsAdministratorForTun() const
{
    return objects_->applicationRestartCoordinator != nullptr
        && objects_->applicationRestartCoordinator->askRestartAsAdministratorForTun();
}

bool AppBootstrap::promptRestartAsAdministratorForTun()
{
    return objects_->applicationRestartCoordinator != nullptr
        && objects_->applicationRestartCoordinator->promptRestartAsAdministratorForTun();
}

void AppBootstrap::promptRestartForLanguageChange()
{
    if (objects_->applicationRestartCoordinator != nullptr) {
        objects_->applicationRestartCoordinator->promptRestartForLanguageChange();
    }
}

bool AppBootstrap::promptRestartForDownloadedAppUpdate(
    const QString& newExecutablePath, const QString& version, QWidget* parent)
{
    return objects_->applicationRestartCoordinator != nullptr
        && objects_->applicationRestartCoordinator->promptRestartForDownloadedAppUpdate(
               newExecutablePath, version, parent);
}

bool AppBootstrap::promptOpenDownloadedAppUpdatePackage(const QString& packagePath, QWidget* parent)
{
    if (packagePath.trimmed().isEmpty()) {
        return false;
    }

    // A disk image is not an executable the restart-and-apply path can swap in, and there is no
    // macOS installer step behind this prompt: opening the image is the whole install flow.
    // Say so plainly, instead of the old "restart and use the downloaded package" wording whose
    // OK button did nothing (issue #5). The app is deliberately not quit here: the user drags
    // SongBird to Applications and relaunches it by hand.
    const QString message = QCoreApplication::translate(
        "AppBootstrap",
        "Downloaded package: %1\n\nOpen the package now? It will mount in Finder — drag SongBird to Applications to update, then relaunch SongBird.")
            .arg(QDir::toNativeSeparators(packagePath));
    if (DialogUtils::askYesNoQuestion(
            parent,
            QCoreApplication::translate("AppBootstrap", "Update Downloaded"),
            message,
            QMessageBox::Yes)
        != QMessageBox::Yes) {
        return false;
    }

    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(packagePath))) {
        appendResult(OperationResult::fail(
            QCoreApplication::translate("AppBootstrap", "Failed to open the downloaded package.")));
        DialogUtils::showWarning(
            parent,
            QCoreApplication::translate("AppBootstrap", "Update Failed"),
            QCoreApplication::translate("AppBootstrap", "Failed to open the downloaded package."));
        return false;
    }

    return true;
}

bool AppBootstrap::restartApplication(bool requireAdministrator)
{
    return objects_->applicationRestartCoordinator != nullptr
        && objects_->applicationRestartCoordinator->restartApplication(requireAdministrator);
}

bool AppBootstrap::isCoreRunning() const
{
    return objects_->proxySession != nullptr && objects_->proxySession->isCoreRunning();
}

bool AppBootstrap::isCoreReady() const
{
    return objects_->proxySession != nullptr && objects_->proxySession->isActive();
}

QString AppBootstrap::resolveConfigPath() const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveConfigPath()
        : configPath_;
}

const VmessItem* AppBootstrap::resolveActiveServer() const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveActiveServerPointer()
        : nullptr;
}

std::optional<VmessItem> AppBootstrap::resolveActiveServerSnapshot() const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveActiveServerSnapshot()
        : std::nullopt;
}

const VmessItem* AppBootstrap::findServerById(const QString& indexId) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->findServerById(indexId)
        : nullptr;
}

std::optional<VmessItem> AppBootstrap::findServerSnapshotById(const QString& indexId) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->findServerSnapshotById(indexId)
        : std::nullopt;
}

QString AppBootstrap::resolveCustomConfigDirectory() const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveCustomConfigDirectory()
        : QFileInfo(resolveConfigPath()).dir().filePath(QStringLiteral("guiConfigs"));
}

QString AppBootstrap::resolveCustomConfigPath(const QString& address) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveCustomConfigPath(address)
        : QString{};
}

QString AppBootstrap::resolveRuntimeConfigPath(const VmessItem& server) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveRuntimeConfigPath(server)
        : QString{};
}

bool AppBootstrap::updateSystemProxyMode(SystemProxyMode mode) const
{
    return objects_->systemProxyCoordinator == nullptr || objects_->systemProxyCoordinator->updateMode(mode);
}

CoreType AppBootstrap::resolveEffectiveCoreType(const VmessItem& server) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveEffectiveCoreType(server)
        : CoreType::Unknown;
}

CoreType AppBootstrap::resolveLaunchCoreType(const VmessItem& server) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveLaunchCoreType(server)
        : CoreType::Unknown;
}

CoreInfo AppBootstrap::resolveCoreInfo(const VmessItem& server) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveCoreInfo(server)
        : CoreInfo{};
}

QStringList AppBootstrap::resolveCoreCandidates(CoreType coreType) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveCoreCandidates(coreType)
        : QStringList{};
}

QString AppBootstrap::locateFirstExistingFile(const QStringList& candidates) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->locateFirstExistingFile(candidates)
        : QString{};
}

void AppBootstrap::refreshExistingCoreTypes()
{
    existingCoreTypes_ = detectExistingCoreTypes();
}

QList<CoreType> AppBootstrap::detectExistingCoreTypes() const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->detectExistingCoreTypes()
        : QList<CoreType>{};
}

QString AppBootstrap::detectCoreVersion(CoreType coreType) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->detectCoreVersion(coreType)
        : QString{};
}

QString AppBootstrap::resolveCoreInstallDirectory(CoreType coreType) const
{
    return objects_->appRuntimeResolver != nullptr
        ? objects_->appRuntimeResolver->resolveCoreInstallDirectory(coreType)
        : AppPaths::applicationDirectory();
}
