#pragma once

#include <functional>
#include <memory>

#include <QCloseEvent>
#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QStringList>

#include "common/LogSeverity.h"
#include "domain/models/Config.h"
#include "domain/models/RuntimeState.h"
#include "services/CoreControlApiParsing.h"
#include "ui/mainwindow/MainWindowConfigState.h"
class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPoint;
class QPushButton;
class QResizeEvent;
class QToolBar;
class QToolButton;
class QVBoxLayout;
class QEvent;
class QShowEvent;
class QSplitter;
class QTabBar;
class LogFileWriter;
class LogPanelWidget;
class BackgroundTaskActionsController;
class ProxyToolbarController;
class RoutingModeCapsule;
class RoutingModeController;
class SharePanelWidget;
class StartupOverlayWidget;
class SubscriptionViewController;
class ServerListController;
class ServerWorkspaceWidget;
class MainWindowShortcutController;
class WindowLayoutStateController;
class ServerActionsController;
class ServerSelectionController;
class StatusBarController;
class ServerFilterProxyModel;
class ServerTableModel;
class ServerTableView;
class QWidget;
struct ServerTableRow;
struct SubItem;

// Everything the window needs to render one configuration. Passing the config
// and the installed core set together removes the implicit
// "setConfig() must run before setExistingCoreTypes()" ordering the separate
// setters used to require: a caller that got the order wrong rendered the
// toolbar against a stale core list without any visible error.
struct MainWindowInit {
    Config config;
    QList<CoreType> existingCoreTypes;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Single entry point for applying a configuration together with the
    // installed core set; action state is updated once, against both values.
    void initialize(const MainWindowInit& init);
    // Config-only update that reuses the previously applied core set.
    void setConfig(const Config& config);
    void setShareUrlResolver(std::function<QString(const QString&)> resolver);
    // Batch export formatters, injected by the composition root so this window never includes
    // services/ExportService. Each takes the selected indexIds and returns the text to write; an
    // empty result means there was nothing exportable, which the window reports rather than
    // writing an empty file.
    void setShareLinksExportProvider(std::function<QString(const QStringList&)> provider);
    void setClashYamlExportProvider(std::function<QString(const QStringList&)> provider);
    void setLocationGroupActivatableProvider(std::function<bool(const QString&)> provider);
    // The location tab the server list is showing ("JP", "FAVORITE"); empty outside location
    // mode. A server click is read against it: the same favorited node means its country group
    // in the country tab and the Favorite group in the Favorite tab.
    QString viewedLocationId() const;
    void setExistingCoreTypes(const QList<CoreType>& coreTypes);
    // Borrowed, never owned, and outlives this window: the composition root
    // declares it first so it is destroyed last. Leaving it unset is supported and
    // is what the tests rely on -- the panel is then the only sink, and nothing
    // touches the filesystem.
    void setLogFileWriter(LogFileWriter* writer);
    void appendLog(const QString& message, LogSeverity severity = LogSeverity::Info);
    // Why the last import produced nothing, or an empty string to clear it. The
    // server table's empty panel is what the user is looking at when an import
    // fails, so the reason has to be reachable from the window and not only from
    // the log stream.
    void setImportFailure(const QString& reason);
    QString importFailure() const;
    void setHideToTrayEnabled(bool enabled);
    void setAllowClose(bool allowClose);
    bool requestExit();
    void setSubscriptionUpdateRunning(bool running);
    void setCoreStartupChecklist(const QStringList& items);
    void clearCoreStartupChecklist();
    void setBackgroundTaskRunning(bool running);
    void setBackgroundTaskCancellable(bool cancellable);
    void setBackgroundTaskDescription(const QString& description);
    void setAvailableAppUpdateVersion(const QString& version);
    void clearAvailableAppUpdateVersion();
    // Caller-formatted status-bar text beside the routing status; an empty
    // string hides the label. Formatting stays with the caller.
    void setRealtimeTrafficText(const QString& text);
    void setCoreSelectedNodeText(const QString& text);
    // Connections tab data/availability, fed by the control-API polls.
    // Xray sessions report unavailable: the diagnostics panel drops its
    // tab bar and shows the log alone.
    void setConnections(const QVector<CoreControlApiParsing::ConnectionInfo>& connections);
    void setConnectionsTabAvailable(bool available);
    // Whether the connections table is actually on screen (diagnostics
    // panel open, Connections tab current, window shown). The control-API
    // client asks this before building/emitting detail rows.
    bool isConnectionsPanelVisible() const;
    // Short result line in the status bar's notice segment (success green,
    // warning/error clickable through to the log). Internal callers use it
    // for export/copy/selection outcomes; appendLog() feeds it for
    // warning/error lines so a failure is visible without opening the log.
    void showStatusMessage(const QString& text, LogSeverity severity = LogSeverity::Info);
    void applyRuntimeState(const RuntimeStateSnapshot& snapshot);
    // Runs the toolbar proxy toggle exactly as a click would (same decision logic);
    // the tray start/stop item routes here so the two never drift apart.
    void triggerProxyToggle();
    void restoreUiState(const Config& config);
    void captureUiState(Config& config) const;
    bool selectSubscriptionTab(const QString& selectionId);
    void updateServerTestResult(const QString& indexId, const QString& result);
    void updateServerTestResults(const QStringList& indexIds, const QString& result);

signals:
    void openSettingsAtSubscriptionsTabRequested();
    void openSettingsAtRoutingTabRequested();
    void addServerRequested();
    void editServerRequested(const QString& indexId);
    void importFromClipboardRequested();
    void updateSubscriptionsRequested();
    void cancelBackgroundTaskRequested();
    void closeConnectionRequested(const QString& id);
    // The connections panel just became visible; the composition root
    // answers with an immediate control-API poll.
    void connectionsPanelShown();
    void updateCurrentSubscriptionRequested(const QString& subscriptionId);
    void updateCurrentSubscriptionViaProxyRequested(const QString& subscriptionId);
    void hideSubscriptionRequested(const QString& subscriptionId);
    void deleteSubscriptionRequested(const QString& subscriptionId);
    void updateCoreRequested(int coreType);
    void updateGeoResourcesRequested();
    void removeServersRequested(const QStringList& indexIds);
    void moveServersRequested(const QStringList& indexIds, int operation);
    void reorderServersRequested(const QStringList& orderedIndexIds);
    // The subscription list order is the tab order, so moving a tab is a config write: the window
    // reports the ids and the operation, and the composition root owns the service call.
    void moveSubscriptionsRequested(const QStringList& subscriptionIds, int operation);
    void reorderSubscriptionsRequested(const QStringList& orderedSubscriptionIds);
    void setDefaultServerRequested(const QString& indexId);
    void connectLocationGroupRequested(const QString& locationId);
    void setDefaultServerWithTunRequested(const QString& indexId);
    void connectSoloServerRequested(const QString& indexId);
    void testServersRequested(const QStringList& indexIds);
    // Batch export. The window owns the selection and the file dialog; the composition root owns
    // the formatter, so the UI layer never depends on services/ExportService.
    void exportServersAsShareLinksRequested(const QStringList& indexIds);
    void exportServersAsClashYamlRequested(const QStringList& indexIds);
    // The auto-switch preference from a location item's context menu: the window updates its
    // member and reports the new state; the composition root persists it and implements the
    // behaviour on the session's failed signal.
    void autoSwitchInGroupChanged(bool enabled);
    // Location-grouping state, same shape as the other server mutations: the window reports the
    // selection, the composition root owns the config write. Empty locationId clears the manual
    // assignment (back to name inference); "FAVORITE" is not a locationId here (favoriting is its
    // own toggleServerFavoriteRequested).
    void setServersLocationRequested(const QStringList& indexIds, const QString& locationId);
    void toggleServerFavoriteRequested(const QStringList& indexIds, bool favorite);
    // The active node's exit location is applied as a manual assignment (overrides inference).
    void applyExitLocationToActiveServerRequested();
    void routingModeSelected(const QString& routingModeId);
    void enableSystemProxyRequested();
    void disableSystemProxyRequested();
    void tunEnabledChanged(bool enabled);
    void settingsRequested();
    void aboutRequested();
    void shortcutsRequested();
    void checkAppUpdateRequested();
    // The Help menu's network check. The window only asks; AppBootstrap owns the probes and the
    // report, so `ui/` never includes a service.
    void networkCheckRequested();
    void downloadAppUpdateRequested();
    void uwpLoopbackRequested();
    void retryCoreStartupRequested();
    void hiddenToTray();
    // Emitted when the window regains the user's attention (it is raised, or a child modal such as
    // the settings dialog closes). A subscription hide is deferred, so this is the window telling
    // the composition root "the gesture ended, the list in memory is what I want on disk".
    void pendingEditsCheckpointReached();

private slots:
    void updateActionState();
    void showServerContextMenu(const QPoint& position);
    void refreshThemeAssets();

private:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    void setupUi();
    void applyConfig(const Config& config);
    void setupToolbar();
    void createToolbarActions();
    void createToolbarMenus(QToolBar* toolBar, QMenu*& helpMenu);
    void populateToolbarWidgets(QToolBar* toolBar, QMenu* helpMenu);
    void initializeToolbarControllers();
    void setupServerView();
    void setupServerWorkspace();
    void setupSubscriptionViewController();
    void setupServerListController();
    void setupDiagnosticsPanel();
    void setupStatusBarController();
    void setupServerSelectionController();
    void setupServerActionsController();
    void setupConnections();
    void setupGeneralActionConnections();
    void setupImportActionConnections();
    void setupUpdateActionConnections();
    void setupSettingsActionConnections();
    void setupHelpActionConnections();
    void setupToggleConnections();
    void setupViewConnections();
    void setupSubscriptionViewConnections();
    void setupSplitterViewConnections();
    void setupShortcutController();
    void scheduleInitialCurrentServerReveal();
    void updateQrPreview();
    void updateQrPanelActionText();
    void updateSelectionForVisibleRows();
    void showCurrentServerInTable();
    void applyBackgroundTaskRunningState(bool running);
    bool canStartBackgroundTask() const;
    bool ensureCanStartBackgroundTask();
    bool isUngroupedSubscriptionTabSelected() const;
    void testSubscriptionServers(const QString& subscriptionId);
    void triggerCurrentSubscriptionUpdate();
    void copyCurrentSubscriptionUrlToClipboard();
    void updateWindowTitle();
    void setServerTableDynamicSortEnabled(bool enabled, bool invalidateModel);
    void preserveServerSelectionPreference();
    void syncConfigControllers(const Config& config);
    // Re-describes the empty-state panel from the tab that is on screen. Called after
    // anything that can change either half of that description -- the subscription list,
    // the tab, or the row set the filter produced.
    void pushEmptyStateContext();
    void pushEmptyStateContext(const QList<SubItem>& subscriptions);

public:
    // Re-derives the subscription tabs' hover text. Called by the config sync and by whoever
    // learns that a subscription's last attempt failed, because the failure is not part of the
    // config: it would have to be persisted to survive a restart, and it describes one attempt
    // rather than the user's setup.
    void refreshSubscriptionTabToolTips();
    // The in-progress failure for one subscription, or an empty string. Replaced wholesale on
    // every subscription update, so a stale reason cannot outlive the attempt that produced it.
    void setSubscriptionUpdateFailures(const QHash<QString, QString>& failures);

private:
    QString subscriptionNetworkError(const QString& subscriptionId) const;
    void updateRuntimeUiState();
    void updateStatusPresentation(bool includeWindowTitle = false);
    bool confirmExit();
    const ServerTableRow* activeServer() const;
    void showSelectServerHint();
    void refreshToolbarIcons();
    void refreshServerSelectionUi();
    QStringList selectedShareLinks() const;
    // Shared implementation of the two export actions: ask the injected provider for the text, ask
    // for a destination, then write. Kept as one method because the two differ only in the provider,
    // the suggested filename and the filter.
    void exportServersToFile(
        const QStringList& indexIds,
        const std::function<QString(const QStringList&)>& provider,
        const QString& title,
        const QString& suggestedFileName,
        const QString& filter,
        const QString& defaultSuffix);
    void syncStatusBarController();
    void syncProxyToolbarController();
    // Tab-bar elide mode and keyboard focus policy, installed once the
    // workspace exists.
    void setupTabBarRowControls();
    void setAutoSwitchInGroup(bool enabled);
    void showLogPanel();
    void setLogPanelVisible(bool visible);
    QString currentGroupLabel() const;
    void applyCompactMode(bool compact);
    void applyToolbarCompactMode(bool compact);
    void applyServerTableCompactMode(bool compact);

    ServerTableModel* serverModel_ = nullptr;
    ServerFilterProxyModel* serverFilterModel_ = nullptr;
    ServerWorkspaceWidget* serverWorkspace_ = nullptr;
    BackgroundTaskActionsController* backgroundTaskActionsController_ = nullptr;
    ProxyToolbarController* proxyToolbarController_ = nullptr;
    RoutingModeController* routingModeController_ = nullptr;
    SubscriptionViewController* subscriptionViewController_ = nullptr;
    ServerListController* serverListController_ = nullptr;
    MainWindowShortcutController* shortcutController_ = nullptr;
    WindowLayoutStateController* windowLayoutStateController_ = nullptr;
    ServerActionsController* serverActionsController_ = nullptr;
    ServerSelectionController* serverSelectionController_ = nullptr;
    StatusBarController* statusBarController_ = nullptr;
    ServerTableView* serverView_ = nullptr;
    QTabBar* subscriptionTabBar_ = nullptr;
    SharePanelWidget* sharePanel_ = nullptr;
    QAction* addServerAction_ = nullptr;
    QAction* editServerAction_ = nullptr;
    QAction* copyUrlAction_ = nullptr;
    QAction* copyShareLinkAction_ = nullptr;
    QAction* exportShareLinksAction_ = nullptr;
    QAction* exportClashYamlAction_ = nullptr;
    QAction* importClipboardAction_ = nullptr;
    QAction* subAction_ = nullptr;
    QAction* routingSettingsAction_ = nullptr;
    QAction* updateSubscriptionsAction_ = nullptr;
    QMap<int, QAction*> updateCoreActions_;
    QAction* updateGeoResourcesAction_ = nullptr;
    QAction* removeServerAction_ = nullptr;
    QAction* moveServerTopAction_ = nullptr;
    QAction* moveServerUpAction_ = nullptr;
    QAction* moveServerDownAction_ = nullptr;
    QAction* moveServerBottomAction_ = nullptr;
    QAction* testAction_ = nullptr;
    QAction* setDefaultServerAction_ = nullptr;
    QAction* setDefaultServerWithTunAction_ = nullptr;
    QAction* connectSoloServerAction_ = nullptr;
    QAction* updateCurrentSubscriptionAction_ = nullptr;
    QAction* moveSubscriptionAction_ = nullptr;
    QAction* updateCurrentSubscriptionShortcutAction_ = nullptr;
    QAction* settingsAction_ = nullptr;
    QAction* aboutAction_ = nullptr;
    QAction* shortcutsAction_ = nullptr;
    QAction* checkAppUpdateAction_ = nullptr;
    QAction* networkCheckAction_ = nullptr;
    QAction* uwpLoopbackAction_ = nullptr;
    QAction* proxyToggleAction_ = nullptr;
    QAction* tunToggleAction_ = nullptr;
    QAction* toggleQrPanelAction_ = nullptr;
    RoutingModeCapsule* routingModeCapsule_ = nullptr;
    QLineEdit* serverFilterEdit_ = nullptr;
    QWidget* mainContentWidget_ = nullptr;
    QVBoxLayout* mainContentLayout_ = nullptr;
    QWidget* toolbarFlexibleSpacer_ = nullptr;
    QAction* toolbarFlexibleSpacerAction_ = nullptr;
    StartupOverlayWidget* startupOverlay_ = nullptr;
    bool hideToTrayEnabled_ = false;
    bool allowClose_ = false;
    ProxyUiState proxyUiState_ = ProxyUiState::Idle;
    bool coreRunning_ = false;
    bool coreReady_ = false;
    bool systemProxyApplied_ = false;
    bool outboundReachable_ = false;
    // From the runtime snapshot: the session is up on a waived outbound check, so the
    // title qualifies "Proxy ON" instead of claiming a verified exit.
    bool exitUnverified_ = false;
    bool qrPreviewVisible_ = false;
    bool logPanelVisible_ = false;
    bool logPanelUnseenError_ = false;
    QString currentServerLocation_;
    QString currentServerWarning_;
    QString systemProxyUndoWarning_;
    bool backgroundTaskRunning_ = false;
    bool backgroundTaskCancellable_ = false;
    bool coreStartupChecklistVisible_ = false;
    bool coreStartupChecklistFailed_ = false;
    // One overlay serves both the startup checklist and subscription
    // updates; the checklist owns it while visible (a failure panel kept
    // for dismissal must not be overwritten or hidden by an update that
    // starts and finishes behind it), and the update state is remembered
    // so its overlay can be restored when the checklist goes away.
    bool subscriptionUpdateRunning_ = false;
    QString backgroundTaskDescription_;
    QString appVersionStatusText_;
    QString appUpdateStatusText_;
    bool appUpdateAvailable_ = false;
    QHash<QAction*, QString> toolbarIconFiles_;
    QHash<QToolButton*, QString> toolbarStandaloneIconFiles_;
    QList<QWidget*> desktopOnlyToolbarWidgets_;
    QList<QAction*> desktopOnlyToolbarWidgetActions_;
    // Compact-only overflow entry carrying the secondary toolbar actions
    // (Subscriptions / Routing / Share / Help) that hide below the compact
    // width, plus the Settings button, which drops to icon-only there so
    // the row still fits the 360px minimum width.
    QToolButton* settingsButton_ = nullptr;
    QToolButton* toolbarOverflowButton_ = nullptr;
    QAction* toolbarOverflowWidgetAction_ = nullptr;
    MainWindowConfigSnapshot configSnapshot_;
    // The auto-switch preference (config.ui().autoSwitchInGroup's mirror): the location context
    // menu reads it to draw its checkmark, toggling it updates the member and emits
    // autoSwitchInGroupChanged, and the composition root persists the value.
    bool autoSwitchInGroup_ = false;
    // Group activation state from the runtime snapshot: the running group target ("" for
    // single-node sessions) and the member the core's auto-select currently uses.
    QString activeLocationGroupId_;
    QString currentInCoreServerId_;
    QHash<QString, QString> subscriptionUpdateFailures_;
    std::function<QString(const QString&)> shareUrlResolver_;
    std::function<QString(const QStringList&)> shareLinksExportProvider_;
    std::function<QString(const QStringList&)> clashYamlExportProvider_;
    std::function<bool(const QString&)> locationGroupActivatableProvider_;
    LogFileWriter* logFileWriter_ = nullptr;
    QList<CoreType> existingCoreTypes_;
    QString currentIndexId_;
    QString currentServerName_;
    QString currentCoreName_;
    QString routingSummary_;
    QString listenSummary_;
    bool tunEnabled_ = false;
    bool systemProxyExpected_ = false;
    bool initialCurrentServerRevealScheduled_ = false;
    bool initialCurrentServerRevealDone_ = false;
    bool compactMode_ = false;
    // When the window last lost activation (epoch ms, 0 while active). A long
    // spell in the background can leave the whole client area blank on return
    // -- title bar painted by the OS, content never repainted -- so a return
    // after a long absence forces one full repaint. Short switches do not.
    qint64 inactiveSinceMs_ = 0;
    // The location item selected in location mode, kept so the toggle remembers it while the
    // other mode is active and the capture can write it to the ui state. Subscription view keeps
    // its selection through the controller's own tab key; locations have no controller-side
    // equivalent because the tab bar only carries the current one.
    QString persistedLocationSelectionId_;
    // The mirror image: the subscription last selected in subscription mode, so a capture taken
    // while location mode is active does not write "no subscription" over the choice the user
    // made before toggling. Without it the toggle would cost the subscription view its selection.
    QString persistedSubscriptionSelectionId_;
};
