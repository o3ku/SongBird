#include "app/SubscriptionWorkflowCoordinator.h"

#include "services/SubscriptionUpdateFailureSummary.h"

#include <utility>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QIODevice>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>

#include "app/SubscriptionImportFailure.h"
#include "common/BackgroundThreadLaunch.h"
#include "persistence/JsonConfigRepository.h"
#include "services/ConfigBackupService.h"
#include "services/ServerService.h"
#include "services/SubscriptionService.h"
#include "services/SubscriptionUpdateService.h"
#include "subscription/CustomConfigTextParser.h"
#include "subscription/SubscriptionImportTextParser.h"
#include "subscription/SubscriptionUrlImportService.h"

namespace {

OperationResult importCustomConfigTextWithService(
    const QString& text,
    Config& config,
    ServerService& serverService)
{
    QString extension;
    bool ok = false;
    VmessItem item = CustomConfigTextParser::parse(text, &extension, &ok);
    if (!ok) {
        return OperationResult::fail(QString());
    }

    QString tempDirectory = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (tempDirectory.trimmed().isEmpty()) {
        tempDirectory = QDir::tempPath();
    }
    if (!QDir().mkpath(tempDirectory)) {
        return OperationResult::fail(QCoreApplication::translate("AppBootstrap", "Failed to create temporary directory for custom config import."));
    }

    const QString fileName = extension.trimmed().isEmpty()
        ? QUuid::createUuid().toString(QUuid::WithoutBraces)
        : QStringLiteral("%1.%2").arg(QUuid::createUuid().toString(QUuid::WithoutBraces), extension.trimmed());
    const QString tempFilePath = QDir(tempDirectory).filePath(fileName);

    QFile file(tempFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return OperationResult::fail(QCoreApplication::translate("AppBootstrap", "Failed to create temporary custom config file."));
    }
    if (file.write(text.toUtf8()) < 0) {
        file.close();
        QFile::remove(tempFilePath);
        return OperationResult::fail(QCoreApplication::translate("AppBootstrap", "Failed to write temporary custom config file."));
    }
    file.close();

    // Same commit-point rule as the other import paths: a cancel that landed
    // while the temp file was being written must not add the server anyway.
    if (QThread::currentThread()->isInterruptionRequested()) {
        QFile::remove(tempFilePath);
        return OperationResult::cancel(QCoreApplication::translate(
            "AppBootstrap", "Subscription import cancelled."));
    }

    item.address = tempFilePath;
    const OperationResult result = serverService.addServer(config, item);
    QFile::remove(tempFilePath);
    return result;
}

SubscriptionUpdateService::CancellationReasonProvider cancellationReasonProvider(
    const std::shared_ptr<std::atomic<int>>& reasonState)
{
    return [reasonState]() {
        return reasonState == nullptr
            ? SubscriptionUpdateService::CancellationReason::None
            : static_cast<SubscriptionUpdateService::CancellationReason>(reasonState->load());
    };
}

// The same reason state, mapped onto the URL import service's own enum (it
// sits below services/ and cannot include SubscriptionUpdateService.h). The
// enumerators are declared in the same order in both.
SubscriptionUrlImportService::CancellationReasonProvider urlImportCancellationReasonProvider(
    const std::shared_ptr<std::atomic<int>>& reasonState)
{
    return [reasonState]() {
        return reasonState == nullptr
            ? SubscriptionUrlImportService::CancellationReason::None
            : static_cast<SubscriptionUrlImportService::CancellationReason>(reasonState->load());
    };
}

} // namespace

SubscriptionWorkflowCoordinator::SubscriptionWorkflowCoordinator(
    Dependencies dependencies,
    QObject* parent)
    : QObject(parent)
    , backgroundTasks_(dependencies.backgroundTasks)
    , configCallbacks_(std::move(dependencies.callbacks.config))
    , uiCallbacks_(std::move(dependencies.callbacks.ui))
    , threadCallbacks_(std::move(dependencies.callbacks.thread))
    , workflowCallbacks_(std::move(dependencies.callbacks.workflow))
{
}

void SubscriptionWorkflowCoordinator::importClipboard(const QString& text)
{
    for (const QString& line : SubscriptionImportTextParser::nonEmptyLines(text)) {
        if (SubscriptionImportTextParser::isSubscriptionUrl(line)) {
            importSubscriptionUrls(text);
            return;
        }
    }

    const BackgroundTaskCoordinator::Token token = beginSubscriptionTask(false);
    if (!token.isValid()) {
        return;
    }

    emitStartupMessage(QCoreApplication::translate(
        "AppBootstrap",
        "Importing clipboard content in the background..."));
    if (uiCallbacks_.setSubscriptionUpdateRunning) {
        uiCallbacks_.setSubscriptionUpdateRunning(true);
    }

    const QString configPath = configCallbacks_.configPath ? configCallbacks_.configPath() : QString();
    const QString customConfigDirectory = configCallbacks_.customConfigDirectory
        ? configCallbacks_.customConfigDirectory()
        : QString();
    QObject* uiContext = resolvedUiContext();
    const std::weak_ptr<char> lifetimeGuard = resolvedLifetimeGuard();
    QPointer<SubscriptionWorkflowCoordinator> self(this);
    const CancellationReasonState cancellationReason = makeCancellationReasonState();
    QThread* thread = launchBackgroundThread([self, text, configPath, customConfigDirectory, uiContext, token, lifetimeGuard, cancellationReason]() {
        JsonConfigRepository repository(configPath);
        SubscriptionService subscriptionService(repository);
        ServerService serverService(repository, customConfigDirectory);
        QNetworkAccessManager networkAccessManager;
        SubscriptionUpdateService subscriptionUpdateService(repository, subscriptionService, networkAccessManager);
        subscriptionUpdateService.setRawBackupDirectory(ConfigBackupService::backupDirectoryPathFor(configPath));
        subscriptionUpdateService.setCancellationReasonProvider(cancellationReasonProvider(cancellationReason));
        Config workerConfig = repository.load();
        // A corrupt config parses to an empty Config; persisting that would
        // wipe the user's data, so abort the import instead.
        if (!repository.lastLoadError().trimmed().isEmpty()) {
            Completion completion;
            completion.result = OperationResult::fail(repository.lastLoadError());
            QMetaObject::invokeMethod(uiContext, [self, token, lifetimeGuard, completion]() {
                if (self) {
                    self->finishOnUiThread(token, lifetimeGuard, completion);
                }
            }, Qt::QueuedConnection);
            return;
        }

        // importFromText checks cancellation itself -- at entry and again
        // before its save -- and words the result by reason, so there is no
        // separate pre-check here to drift from it.
        OperationResult result = subscriptionUpdateService.importFromText(workerConfig, text);
        if (!result.success && !result.cancelled
            && !QThread::currentThread()->isInterruptionRequested()) {
            const OperationResult customImportResult =
                importCustomConfigTextWithService(text, workerConfig, serverService);
            if (customImportResult.success) {
                result = customImportResult;
            }
        }

        Completion completion;
        completion.result = result;
        completion.reloadConfig = result.success;
        completion.syncWindow = result.success;

        QMetaObject::invokeMethod(uiContext, [self, token, lifetimeGuard, completion]() {
            if (self) {
                self->finishOnUiThread(token, lifetimeGuard, completion);
            }
        }, Qt::QueuedConnection);
    }, threadCallbacks_.trackBackgroundThread);
    registerActiveWorker(thread, token, cancellationReason);
    thread->start();
}

void SubscriptionWorkflowCoordinator::importSubscriptionUrls(const QString& text)
{
    const BackgroundTaskCoordinator::Token token = beginSubscriptionTask(false);
    if (!token.isValid()) {
        return;
    }

    const QString activeSubscriptionId = configCallbacks_.activeSubscriptionId
        ? configCallbacks_.activeSubscriptionId().trimmed()
        : QString();

    emitStartupMessage(QCoreApplication::translate(
        "AppBootstrap",
        "Importing subscription URLs from the clipboard in the background..."));

    if (uiCallbacks_.clearServerTestResultsAndSync) {
        uiCallbacks_.clearServerTestResultsAndSync();
    }
    if (uiCallbacks_.setSubscriptionUpdateRunning) {
        uiCallbacks_.setSubscriptionUpdateRunning(true);
    }

    const QString configPath = configCallbacks_.configPath ? configCallbacks_.configPath() : QString();
    QObject* uiContext = resolvedUiContext();
    const std::weak_ptr<char> lifetimeGuard = resolvedLifetimeGuard();
    QPointer<SubscriptionWorkflowCoordinator> self(this);
    const CancellationReasonState cancellationReason = makeCancellationReasonState();
    QThread* thread = launchBackgroundThread([self, text, configPath, activeSubscriptionId, uiContext, token, lifetimeGuard, cancellationReason]() {
        JsonConfigRepository repository(configPath);
        SubscriptionService subscriptionService(repository);
        QNetworkAccessManager networkAccessManager;
        SubscriptionUpdateService subscriptionUpdateService(repository, subscriptionService, networkAccessManager);
        subscriptionUpdateService.setRawBackupDirectory(ConfigBackupService::backupDirectoryPathFor(configPath));
        subscriptionUpdateService.setCancellationReasonProvider(cancellationReasonProvider(cancellationReason));
        SubscriptionUrlImportService importService(
            repository,
            subscriptionService,
            [&subscriptionUpdateService](Config& config, const QStringList& subscriptionIds) {
                return subscriptionUpdateService.updateByIds(config, subscriptionIds);
            });
        importService.setCancellationReasonProvider(
            urlImportCancellationReasonProvider(cancellationReason));
        Config workerConfig = repository.load();
        // A corrupt config parses to an empty Config; persisting that would
        // wipe the user's data, so abort the import instead.
        if (!repository.lastLoadError().trimmed().isEmpty()) {
            Completion completion;
            completion.result = OperationResult::fail(repository.lastLoadError());
            QMetaObject::invokeMethod(uiContext, [self, token, lifetimeGuard, completion]() {
                if (self) {
                    self->finishOnUiThread(token, lifetimeGuard, completion);
                }
            }, Qt::QueuedConnection);
            return;
        }

        SubscriptionUrlImportService::ImportPlan plan;
        const OperationResult result = importService.importAndUpdate(workerConfig, text, &plan);

        Completion completion;
        completion.result = result;
        completion.subscriptionIds = plan.subscriptionIds;
        completion.activeSubscriptionId = activeSubscriptionId;
        completion.lastSubscriptionId = plan.lastSubscriptionId;
        completion.reloadConfig = true;
        completion.syncWindow = true;
        completion.selectLastSubscription = !plan.lastSubscriptionId.trimmed().isEmpty();
        completion.restartActiveSubscription = result.success
            && !activeSubscriptionId.isEmpty()
            && plan.subscriptionIds.contains(activeSubscriptionId);

        QMetaObject::invokeMethod(uiContext, [self, token, lifetimeGuard, completion]() {
            if (self) {
                self->finishOnUiThread(token, lifetimeGuard, completion);
            }
        }, Qt::QueuedConnection);
    }, threadCallbacks_.trackBackgroundThread);
    registerActiveWorker(thread, token, cancellationReason);
    thread->start();
}

void SubscriptionWorkflowCoordinator::updateAll()
{
    if (backgroundTasks_.isKindActive(BackgroundTaskCoordinator::Kind::SubscriptionUpdate)) {
        if (uiCallbacks_.appendResult) {
            uiCallbacks_.appendResult(OperationResult::fail(
                QCoreApplication::translate("AppBootstrap", "A subscription update is already running in the background.")));
        }
        return;
    }

    updateByIds(
        QStringList(),
        false,
        QCoreApplication::translate("AppBootstrap", "Updating subscriptions in the background..."));
}

void SubscriptionWorkflowCoordinator::updateSelected(const QStringList& selectedSubscriptionIds)
{
    QStringList subscriptionIds;
    for (const QString& id : selectedSubscriptionIds) {
        const QString subscriptionId = id.trimmed();
        if (!subscriptionId.isEmpty() && !subscriptionIds.contains(subscriptionId)) {
            subscriptionIds.append(subscriptionId);
        }
    }

    updateByIds(
        subscriptionIds,
        false,
        QCoreApplication::translate("AppBootstrap", "Updating selected subscriptions in the background..."));
}

void SubscriptionWorkflowCoordinator::updateByIds(
    const QStringList& subscriptionIds,
    bool useProxy,
    const QString& startupMessage)
{
    const BackgroundTaskCoordinator::Token token = beginSubscriptionTask(false);
    if (!token.isValid()) {
        return;
    }

    const QString activeSubscriptionId = configCallbacks_.activeSubscriptionId
        ? configCallbacks_.activeSubscriptionId().trimmed()
        : QString();

    emitStartupMessage(startupMessage);

    if (uiCallbacks_.clearServerTestResultsAndSync) {
        uiCallbacks_.clearServerTestResultsAndSync();
    }
    if (uiCallbacks_.setSubscriptionUpdateRunning) {
        uiCallbacks_.setSubscriptionUpdateRunning(true);
    }

    const QString configPath = configCallbacks_.configPath ? configCallbacks_.configPath() : QString();
    QObject* uiContext = resolvedUiContext();
    const std::weak_ptr<char> lifetimeGuard = resolvedLifetimeGuard();
    QPointer<SubscriptionWorkflowCoordinator> self(this);
    const CancellationReasonState cancellationReason = makeCancellationReasonState();
    QThread* thread = launchBackgroundThread([self, configPath, subscriptionIds, activeSubscriptionId, uiContext, useProxy, token, lifetimeGuard, cancellationReason]() {
        JsonConfigRepository repository(configPath);
        SubscriptionService subscriptionService(repository);
        QNetworkAccessManager networkAccessManager;
        SubscriptionUpdateService subscriptionUpdateService(repository, subscriptionService, networkAccessManager);
        subscriptionUpdateService.setRawBackupDirectory(ConfigBackupService::backupDirectoryPathFor(configPath));
        subscriptionUpdateService.setCancellationReasonProvider(cancellationReasonProvider(cancellationReason));
        Config workerConfig = repository.load();
        // A corrupt config parses to an empty Config; persisting that would
        // wipe the user's data, so abort the update instead.
        if (!repository.lastLoadError().trimmed().isEmpty()) {
            Completion completion;
            completion.result = OperationResult::fail(repository.lastLoadError());
            QMetaObject::invokeMethod(uiContext, [self, token, lifetimeGuard, completion]() {
                if (self) {
                    self->finishOnUiThread(token, lifetimeGuard, completion);
                }
            }, Qt::QueuedConnection);
            return;
        }
        const OperationResult result = subscriptionIds.isEmpty()
            ? subscriptionUpdateService.updateAll(workerConfig, useProxy)
            : subscriptionUpdateService.updateByIds(workerConfig, subscriptionIds, useProxy);

        Completion completion;
        completion.result = result;
        completion.subscriptionIds = subscriptionIds;
        completion.activeSubscriptionId = activeSubscriptionId;
        // The attribution the service built while it walked the batch, not a re-parse of the
        // message: the message is prose for the log panel, and two subscriptions can share the
        // display name its lines lead with. A subscription that succeeded has no entry, which is
        // what clears the previous reason.
        completion.subscriptionFailures = SubscriptionUpdateFailureSummary::perSubscriptionFromMessage(
            workerConfig,
            subscriptionIds,
            result);
        completion.reloadConfig = true;
        completion.syncWindow = true;
        completion.restartActiveSubscription = result.success
            && !activeSubscriptionId.isEmpty()
            && (subscriptionIds.isEmpty() || subscriptionIds.contains(activeSubscriptionId));

        QMetaObject::invokeMethod(uiContext, [self, token, lifetimeGuard, completion]() {
            if (self) {
                self->finishOnUiThread(token, lifetimeGuard, completion);
            }
        }, Qt::QueuedConnection);
    }, threadCallbacks_.trackBackgroundThread);
    registerActiveWorker(thread, token, cancellationReason);
    thread->start();
}

void SubscriptionWorkflowCoordinator::cancelActiveUpdate(
    SubscriptionUpdateService::CancellationReason reason)
{
    if (!backgroundTasks_.isKindActive(BackgroundTaskCoordinator::Kind::SubscriptionUpdate)
        || activeWorkerThread_.isNull()) {
        return;
    }
    if (activeCancellationReason_ != nullptr) {
        int expected = static_cast<int>(SubscriptionUpdateService::CancellationReason::None);
        // The first reason is the cause the user sees; a later startup or
        // shutdown interrupting an already-cancelling update does not rewrite it.
        activeCancellationReason_->compare_exchange_strong(expected, static_cast<int>(reason));
    }
    activeWorkerThread_->requestInterruption();
}

SubscriptionWorkflowCoordinator::CancellationReasonState
SubscriptionWorkflowCoordinator::makeCancellationReasonState()
{
    return std::make_shared<std::atomic<int>>(
        static_cast<int>(SubscriptionUpdateService::CancellationReason::None));
}

void SubscriptionWorkflowCoordinator::registerActiveWorker(
    QThread* thread,
    const BackgroundTaskCoordinator::Token& token,
    const CancellationReasonState& reasonState)
{
    activeWorkerThread_ = thread;
    activeToken_ = token;
    activeCancellationReason_ = reasonState;
}

void SubscriptionWorkflowCoordinator::clearActiveWorker(
    const BackgroundTaskCoordinator::Token& token)
{
    if (activeToken_.kind == token.kind && activeToken_.generation == token.generation) {
        activeWorkerThread_.clear();
        activeToken_ = {};
        activeCancellationReason_.reset();
    }
}

BackgroundTaskCoordinator::Token SubscriptionWorkflowCoordinator::beginSubscriptionTask(bool reportAlreadyRunning)
{
    if (reportAlreadyRunning
        && backgroundTasks_.isKindActive(BackgroundTaskCoordinator::Kind::SubscriptionUpdate)
        && uiCallbacks_.appendResult) {
        uiCallbacks_.appendResult(OperationResult::fail(
            QCoreApplication::translate("AppBootstrap", "A subscription update is already running in the background.")));
        return {};
    }

    const BackgroundTaskCoordinator::Token token =
        backgroundTasks_.tryBeginUserTask(BackgroundTaskCoordinator::Kind::SubscriptionUpdate);
    return token;
}

void SubscriptionWorkflowCoordinator::finishOnUiThread(
    const BackgroundTaskCoordinator::Token& token,
    const std::weak_ptr<char>& lifetimeGuard,
    Completion completion)
{
    if (lifetimeGuard.expired()) {
        return;
    }
    clearActiveWorker(token);
    if (!backgroundTasks_.isCurrent(token)) {
        // Superseded or cancelled elsewhere: the result is dropped, but if
        // no newer subscription task took over, the update overlay this
        // task raised has no other owner left to hide it.
        if (!backgroundTasks_.isKindActive(BackgroundTaskCoordinator::Kind::SubscriptionUpdate)
            && uiCallbacks_.setSubscriptionUpdateRunning) {
            uiCallbacks_.setSubscriptionUpdateRunning(false);
        }
        return;
    }

    backgroundTasks_.finish(token);
    if (uiCallbacks_.setSubscriptionUpdateRunning) {
        uiCallbacks_.setSubscriptionUpdateRunning(false);
    }
    if (completion.reloadConfig && configCallbacks_.reloadConfig) {
        configCallbacks_.reloadConfig();
    }
    if (uiCallbacks_.setSubscriptionUpdateFailures) {
        // After reloadConfig(), so the tooltip that names the reason is written onto tabs the
        // refreshed config just rebuilt.
        uiCallbacks_.setSubscriptionUpdateFailures(completion.subscriptionFailures);
    }
    if (uiCallbacks_.appendResult) {
        uiCallbacks_.appendResult(completion.result);
    }
    if (completion.syncWindow && uiCallbacks_.syncWindow) {
        uiCallbacks_.syncWindow();
    }
    if (uiCallbacks_.reportImportFailure) {
        // After syncWindow, so the panel already knows whether the list is empty.
        //
        // The reason is kept rather than recomputed: every import and update the
        // user starts lands here, and clearing it on each one would wipe the
        // explanation while the user is still reading it. Only a run that put
        // servers back on the table means the panel no longer has to explain
        // anything.
        if (completion.result.success) {
            uiCallbacks_.reportImportFailure(QString());
        } else if (SubscriptionImportFailure::shouldExplainInEmptyServerPanel(completion.result)) {
            uiCallbacks_.reportImportFailure(
                SubscriptionImportFailure::reasonForEmptyServerPanel(completion.result.message));
        }
    }
    if (completion.selectLastSubscription && uiCallbacks_.selectSubscriptionTab) {
        uiCallbacks_.selectSubscriptionTab(completion.lastSubscriptionId);
    }
    if (completion.restartActiveSubscription && workflowCallbacks_.restartCoreIfRunning) {
        workflowCallbacks_.restartCoreIfRunning(QCoreApplication::translate(
            "AppBootstrap", "Reloading core after updating subscriptions."), true);
    }
}

void SubscriptionWorkflowCoordinator::emitStartupMessage(const QString& message)
{
    if (uiCallbacks_.showStartupMessage) {
        uiCallbacks_.showStartupMessage(message);
    }
}

QObject* SubscriptionWorkflowCoordinator::resolvedUiContext() const
{
    if (uiCallbacks_.context) {
        QObject* context = uiCallbacks_.context();
        if (context != nullptr) {
            return context;
        }
    }
    return QCoreApplication::instance();
}

std::weak_ptr<char> SubscriptionWorkflowCoordinator::resolvedLifetimeGuard() const
{
    if (uiCallbacks_.lifetimeGuard) {
        return uiCallbacks_.lifetimeGuard();
    }

    static const std::shared_ptr<char> fallbackGuard = std::make_shared<char>();
    return fallbackGuard;
}
