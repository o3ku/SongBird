#include "app/AppBootstrap.h"
#include "app/AppBootstrapObjects.h"

#include <memory>
#include <utility>

#include <QCoreApplication>
#include <QWidget>

#include "app/DefaultServerSwitchCoordinator.h"
#include "appcore/LocationCatalog.h"
#include "appcore/LocationGroupScan.h"
#include "appcore/ProxySession.h"
#include "app/ServerCollectionCoordinator.h"
#include "app/ServerEditorCoordinator.h"
#include "domain/models/Config.h"
#include "services/ServerService.h"
#include "services/SubscriptionService.h"
#include "ui/mainwindow/MainWindow.h"

void AppBootstrap::wireServerCoordinators()
{
    DefaultServerSwitchCoordinator::Callbacks defaultServerCallbacks;
    defaultServerCallbacks.currentIndexId = [this]() { return config_.currentIndexId; };
    defaultServerCallbacks.isCoreRunning = [this]() { return isCoreRunning(); };
    defaultServerCallbacks.isActivationInProgress = [this]() {
        return objects_->proxySession != nullptr && objects_->proxySession->isActivationInProgress();
    };
    defaultServerCallbacks.isTunEnabled = [this]() { return config_.tun().tunModeItem.enableTun; };
    defaultServerCallbacks.isShuttingDown = [this]() { return shuttingDown_.load(); };
    defaultServerCallbacks.uiContext = [this]() -> QObject* { return objects_->mainWindow.get(); };
    defaultServerCallbacks.lifetimeGuard = [this]() { return std::weak_ptr<char>(lifetimeGuard_); };
    defaultServerCallbacks.setDefaultServer = [this](const QString& indexId) {
        if (objects_->serverService == nullptr) {
            return OperationResult::fail(QCoreApplication::translate("AppBootstrap", "Server service is unavailable."));
        }
        // Activating a single node always exits group mode: the save below persists the whole
        // config, so the cleared target travels with it and a restart restores the node session.
        config_.ui().activeLocationGroupId.clear();
        return objects_->serverService->setDefaultServer(config_, indexId);
    };
    defaultServerCallbacks.activeLocationGroupId = [this]() { return config_.ui().activeLocationGroupId; };
    defaultServerCallbacks.setActiveLocationGroup = [this](const QString& locationId) {
        // Same gate as the coordinator and the session: OTHER never becomes a stored target.
        config_.ui().activeLocationGroupId = LocationCatalog::groupTargetId(locationId);
        if (objects_->serverService == nullptr) {
            return OperationResult::fail(QCoreApplication::translate("AppBootstrap", "Server service is unavailable."));
        }
        const OperationResult saveResult = objects_->serverService->save(config_);
        return saveResult.success
            ? OperationResult::ok(QCoreApplication::translate(
                "AppBootstrap", "Location group '%1' set as the activation target.").arg(locationId))
            : saveResult;
    };
    defaultServerCallbacks.appendResult = [this](const OperationResult& result) { appendResult(result); };
    defaultServerCallbacks.syncWindow = [this]() { syncWindow(); };
    defaultServerCallbacks.clearServerWarning = [this]() {
        if (objects_->proxySession != nullptr) {
            objects_->proxySession->setServerWarning({});
        }
    };
    defaultServerCallbacks.setCurrentActivationPending = [this](bool pending) {
        setCurrentActivationPending_ = pending;
    };
    defaultServerCallbacks.switchRunningCoreToServer = [this](const QString& indexId, bool enableTun) {
        if (objects_->proxySession != nullptr) {
            objects_->proxySession->switchServer(indexId, enableTun, true);
        }
    };
    defaultServerCallbacks.restartCoreIfRunning = [this](const QString& reason, bool showOverlay) {
        restartCoreIfRunning(reason, showOverlay);
    };
    defaultServerCallbacks.enableSystemProxy = [this](bool showOverlay) { enableSystemProxy(showOverlay); };
    defaultServerCallbacks.setTunEnabled = [this](bool enabled) { setTunEnabled(enabled); };
    defaultServerCallbacks.startProxyAfterSwitch = [this](bool showOverlay) {
        startManagedProxyCoreInternal(false, showOverlay);
    };
    objects_->defaultServerSwitchCoordinator = std::make_unique<DefaultServerSwitchCoordinator>(
        std::move(defaultServerCallbacks),
        objects_->mainWindow.get());

    ServerCollectionCoordinator::Callbacks serverCollectionCallbacks;
    serverCollectionCallbacks.resolveActiveServer = [this]() { return resolveActiveServerSnapshot(); };
    serverCollectionCallbacks.isCoreRunning = [this]() { return isCoreRunning(); };
    serverCollectionCallbacks.appendResult = [this](const OperationResult& result) { appendResult(result); };
    serverCollectionCallbacks.syncWindow = [this]() { syncWindow(); };
    serverCollectionCallbacks.stopCore = [this](bool immediate) { stopCore(immediate); };
    serverCollectionCallbacks.restartCoreIfRunning = [this](const QString& reason, bool showOverlay) {
        restartCoreIfRunning(reason, showOverlay);
    };
    objects_->serverCollectionCoordinator = std::make_unique<ServerCollectionCoordinator>(
        ServerCollectionCoordinator::Dependencies{
            config_,
            *objects_->serverService,
            *objects_->subscriptionService},
        std::move(serverCollectionCallbacks));

    ServerEditorCoordinator::Callbacks serverEditorCallbacks;
    serverEditorCallbacks.dialogParent = [this]() -> QWidget* { return objects_->mainWindow.get(); };
    serverEditorCallbacks.findServer = [this](const QString& indexId) {
        return findServerSnapshotById(indexId);
    };
    serverEditorCallbacks.resolveActiveServer = [this]() { return resolveActiveServerSnapshot(); };
    // Group activation: the core embeds one outbound per member of the running location group,
    // so an edit to any member -- not only the anchor -- has to reach the running core. The
    // predicate is isGroupMember (the group's own membership rule), favorite-inclusive and
    // Custom-exclusive, exactly like the member list the config was generated from.
    serverEditorCallbacks.isRunningGroupMember = [this](const QString& indexId) {
        const QString groupTarget = config_.ui().activeLocationGroupId.trimmed();
        if (groupTarget.isEmpty()) {
            return false;
        }
        const VmessItem* server = findServerById(indexId);
        return server != nullptr && LocationGroupScan::isGroupMember(*server, groupTarget);
    };
    serverEditorCallbacks.isCoreRunning = [this]() { return isCoreRunning(); };
    serverEditorCallbacks.appendLog = [this](const QString& message) {
        if (objects_->mainWindow != nullptr) {
            objects_->mainWindow->appendLog(message);
        }
    };
    serverEditorCallbacks.appendResult = [this](const OperationResult& result) { appendResult(result); };
    serverEditorCallbacks.syncWindow = [this]() { syncWindow(); };
    serverEditorCallbacks.restartCoreIfRunning = [this](const QString& reason, bool showOverlay) {
        restartCoreIfRunning(reason, showOverlay);
    };
    objects_->serverEditorCoordinator = std::make_unique<ServerEditorCoordinator>(
        ServerEditorCoordinator::Dependencies{
            config_,
            *objects_->serverService},
        std::move(serverEditorCallbacks));
}
