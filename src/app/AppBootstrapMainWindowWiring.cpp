#include "app/AppBootstrap.h"
#include "app/AppBootstrapObjects.h"

#include <utility>

#include <QCoreApplication>
#include <QMessageBox>
#include <QPixmapCache>
#include <QStringList>

#include "app/AutoSwitchCoordinator.h"
#include "app/AppUpdateCheckCoordinator.h"
#include "appcore/BackgroundTaskCoordinator.h"
#include "app/CoreUpdateCoordinator.h"
#include "app/DefaultServerSwitchCoordinator.h"
#include "app/SessionFailureFallbackCoordinator.h"
#include "app/NetworkCheckCoordinator.h"
#include "app/ProcessMemoryTrimCoordinator.h"
#include "app/GeoResourceUpdateCoordinator.h"
#include "appcore/ProxySession.h"
#include "app/ServerCollectionCoordinator.h"
#include "app/ServerEditorCoordinator.h"
#include "app/SpeedTestCoordinator.h"
#include "app/SubscriptionWorkflowCoordinator.h"
#include "app/UdpRelayDiagnosisCoordinator.h"
#include "common/DialogUtils.h"
#include "common/LogSeverity.h"
#include "common/OperationResult.h"
#include "common/ServerDisplayName.h"
#include "common/SubscriptionOrder.h"
#include "domain/models/Config.h"
#include "domain/models/CoreTypeItem.h"
#include "domain/models/RuntimeState.h"
#include "platform/ISystemProxyService.h"
#include "platform/ProcessMemory.h"
#include "runtime/CoreLaunchCompatDecision.h"
#include "common/DataSizeFormatter.h"
#include "services/CoreControlApiClient.h"
#include "services/ProxyGroupStatusPoller.h"
#include "ui/dialogs/NetworkCheckDialog.h"
#include "services/RoutingService.h"
#include "services/ServerService.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/tray/TrayController.h"

// Signal wiring for the main window, the tray, the proxy session and the runtime
// state. These were the last wiring methods still living in AppBootstrap.cpp; they
// are moved here so that file stays a pure composition root (see AGENTS.md).
void AppBootstrap::wireMainWindow()
{
    if (objects_->appUpdateCheckCoordinator != nullptr) {
        QObject::connect(
            objects_->appUpdateCheckCoordinator.get(),
            &AppUpdateCheckCoordinator::updateAvailable,
            objects_->mainWindow.get(),
            [this](const AppUpdateCheckResult& result, const QString&) {
                if (objects_->mainWindow != nullptr) {
                    objects_->mainWindow->setAvailableAppUpdateVersion(result.latestVersion);
                }
            });
        QObject::connect(
            objects_->appUpdateCheckCoordinator.get(),
            &AppUpdateCheckCoordinator::updateUnavailable,
            objects_->mainWindow.get(),
            [this]() {
                if (objects_->mainWindow != nullptr) {
                    objects_->mainWindow->clearAvailableAppUpdateVersion();
                }
            });
    }
    wireProxySessionSignals();
    wireRuntimeStateSignals();
    wireBackgroundTaskSignals();
    wireMainWindowCommands();
    wireTraySignals();
}

void AppBootstrap::appendCoreOutput(const QString& sourceTag, const QString& line, LogSeverity severity)
{
    // Repeated core lines are aggregated (see CoreLogAggregator): the first of
    // a fingerprint in ten minutes passes verbatim, the rest are counted into one
    // summary. Without this a single misrouted traffic class can print tens of
    // thousands of identical ERRORs a day and evict every useful line from both
    // the panel and the log file's retention window.
    const QList<CoreLogAggregator::Emission> emissions =
        coreLogAggregator_.offer(sourceTag, line, severity);
    for (const CoreLogAggregator::Emission& emission : emissions) {
        if (emission.suppressedCount > 0) {
            appendResult(
                OperationResult::ok(
                    QCoreApplication::translate(
                        "AppBootstrap", "%1 | repeated %2 more times in the last 10 minutes: %3")
                        .arg(emission.sourceTag)
                        .arg(emission.suppressedCount)
                        .arg(emission.line)),
                emission.severity);
        } else {
            appendResult(
                OperationResult::ok(
                    QStringLiteral("%1 | %2").arg(emission.sourceTag, emission.line)),
                emission.severity);
        }
    }
}

void AppBootstrap::flushCoreLogSummaries()
{
    for (const CoreLogAggregator::Emission& emission : coreLogAggregator_.flushAll()) {
        appendResult(
            OperationResult::ok(
                QCoreApplication::translate(
                    "AppBootstrap", "%1 | repeated %2 more times in the last 10 minutes: %3")
                    .arg(emission.sourceTag)
                    .arg(emission.suppressedCount)
                    .arg(emission.line)),
            emission.severity);
    }
}

void AppBootstrap::wireProxySessionSignals()
{
    // Group activation: follows which member the core's auto-select group is on.
    // syncStatusIndicators() starts and retargets it against the session's endpoint; this
    // connection only translates the answer into the display name the snapshot carries.
    // Created here, not in wireProxyStack(), because the poller's contract is the main
    // window as parent (AppBootstrapObjects) and the proxy stack is wired before the
    // window exists -- connecting against a null window never delivered the signal.
    objects_->proxyGroupStatusPoller = std::make_unique<ProxyGroupStatusPoller>(objects_->mainWindow.get());
    QObject::connect(
        objects_->proxyGroupStatusPoller.get(),
        &ProxyGroupStatusPoller::currentMemberChanged,
        objects_->mainWindow.get(),
        [this](const QString& indexId) {
            const std::optional<VmessItem> server = indexId.trimmed().isEmpty()
                ? std::nullopt
                : findServerSnapshotById(indexId);
            currentInCoreServerId_ = indexId.trimmed();
            currentInCoreServerName_ = server.has_value() ? serverDisplayName(*server) : QString();
            syncStatusIndicators();
        });
    QObject::connect(objects_->proxySession.get(), &ProxySession::phaseChanged,
                     objects_->mainWindow.get(), [this](ProxySession::Phase phase) {
                         Q_UNUSED(phase);
                         syncStatusIndicators();
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::checklistUpdated,
                     objects_->mainWindow.get(), &MainWindow::setCoreStartupChecklist);
    QObject::connect(objects_->proxySession.get(), &ProxySession::checklistCleared,
                     objects_->mainWindow.get(), &MainWindow::clearCoreStartupChecklist);
    QObject::connect(objects_->proxySession.get(), &ProxySession::statusSyncRequested,
                     objects_->mainWindow.get(), [this]() {
                         syncStatusIndicators();
                     });
    // A core writes into a pipe this process reads, so without a tag its lines
    // are indistinguishable from ours once they are in the panel -- the panel is
    // where the two meet. Core lines are tagged "core | " and the level is read
    // from the line itself rather than assigned, because the core is the one
    // that judged it. Lines pass verbatim (appendCoreOutput aggregates only
    // repeats), so a line copied out of the panel still matches the same line
    // in the core's own log file.
    QObject::connect(objects_->proxySession.get(), &ProxySession::coreOutput,
                     objects_->mainWindow.get(), [this](const QString& line) {
                         // The core belongs to whichever activation started it, and a report
                         // usually interleaves two attempts. Carrying the activation id makes a
                         // core resolver error attributable to the attempt it belongs to instead of
                         // leaving the reader to line it up by timestamp.
                         const QString activationId = objects_->proxySession->activationId();
                         const QString tagged = activationId.isEmpty()
                             ? line
                             : QStringList{activationId, line}.join(QStringLiteral(" | "));
                         appendCoreOutput(
                             QStringLiteral("core"), tagged, logSeverityFromCoreOutput(line));
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::auxiliaryCoreOutput,
                     objects_->mainWindow.get(), [this](const QString& line) {
                         const QString activationId = objects_->proxySession->activationId();
                         const QString tagged = activationId.isEmpty()
                             ? line
                             : QStringList{activationId, line}.join(QStringLiteral(" | "));
                         appendCoreOutput(
                             QStringLiteral("tun-compat"), tagged, logSeverityFromCoreOutput(line));
                     });
    // One failure, one answer, decided in one place (SessionFailureFallbackCoordinator): the
    // user's queued switch, else the leave-group offer for a spent target, else the in-group
    // auto-switch. The failure's kind travels in failed() itself.
    SessionFailureFallbackCoordinator::Callbacks fallbackCallbacks;
    fallbackCallbacks.replayQueuedSwitch = [this]() {
        return objects_->defaultServerSwitchCoordinator != nullptr
            && objects_->defaultServerSwitchCoordinator->resumePendingActivationSwitch();
    };
    fallbackCallbacks.spendGroupTarget = [this](const QString& spentGroupTargetId) {
        spendFailedGroupTarget(spentGroupTargetId);
    };
    fallbackCallbacks.offerLeaveGroupMode = [this](const QString& spentGroupTargetId, const QString& reason) {
        offerSubscriptionModeAfterGroupTargetFailure(spentGroupTargetId, reason);
    };
    fallbackCallbacks.proxyOccupied = [this]() {
        return objects_->proxySession != nullptr
            && (objects_->proxySession->isActive() || objects_->proxySession->isActivationInProgress());
    };
    fallbackCallbacks.isShuttingDown = [this]() { return shuttingDown_.load(); };
    fallbackCallbacks.autoSwitchWithinGroup = [this]() { autoSwitchWithinGroupOnFailure(); };
    objects_->sessionFailureFallbackCoordinator =
        std::make_unique<SessionFailureFallbackCoordinator>(std::move(fallbackCallbacks));
    QObject::connect(objects_->proxySession.get(), &ProxySession::failed,
                     objects_->mainWindow.get(), [this](const QString& reason, const QString& spentGroupTargetId) {
                         appendResult(OperationResult::fail(reason));
                         saveSystemProxyMode(SystemProxyMode::ForcedClear);
                         if (setCurrentActivationPending_) {
                             // A failure by outcome, a warning by reading: the node
                             // was written and may well work, so this is not the
                             // same class of event as the reason printed above it.
                             appendResult(OperationResult::fail(
                                              QCoreApplication::translate(
                                                  "AppBootstrap",
                                                  "Node set successfully. It may be inaccessible. Please verify manually.")),
                                          LogSeverity::Warning);
                             setCurrentActivationPending_ = false;
                         }
                         // The session is over: generated configs (credentials)
                         // do not outlive it, and terminal variables go back
                         // to the user's values. Both are idempotent when the
                         // stopped handler already ran them, and a following
                         // auto-switch start regenerates/re-applies.
                         restoreTerminalProxy();
                         removeGeneratedRuntimeConfigs();
                         stopControlApiPolling();
                         // Whether the dead session really rendered a group
                         // decides if auto-switch is suppressed; sync from
                         // the rendered outcome, not the prepared plan.
                         pendingGroupNodeCount_ = 0;
                         syncGroupPlanActiveFromSession();
                         syncStatusIndicators();
                         // The fallback runs after the teardown above is done: the session is
                         // stopped by the time failed arrives, so this handler is already the
                         // post-teardown path. A switch the user queued while this activation was
                         // in flight replays first and, replayed, is the whole answer -- even when
                         // it fails synchronously (it then comes back through here with its own
                         // failure and its own kind).
                         objects_->sessionFailureFallbackCoordinator->handleSessionFailure(
                             reason, spentGroupTargetId);
                     });
    // UDP relay diagnosis. TUN mode plus UDP Routing = "rule" is a promise that UDP leaves
    // through the node; this asks that promise once per session and says something exactly once
    // when the node cannot keep it. The prompt is global because the alternative -- a notice per
    // activation, or per node -- is the repetition that made it noise; the log line still records
    // every session, and Help -> Network check is there for a fresh look. It never changes the
    // setting: falling back to "direct" would trade a visible failure for an invisible address
    // leak, which is the exact trade this exists to refuse.
    objects_->udpRelayDiagnosisCoordinator = std::make_unique<UdpRelayDiagnosisCoordinator>(
        UdpRelayDiagnosisCoordinator::Dependencies{
            [this]() { return config_.tun().tunModeItem.enableTun; },
            [this]() { return config_.tun().tunModeItem.udpRouting; },
            [this]() { return config_.ui().udpRelayNoticeShown; },
            [this]() {
                // In-memory only here: the flag is UI state, and persistUiState() is what writes
                // it to the .state.json like every other UI field. What matters is that the next
                // activation reads it back as spent, not when the file is flushed.
                config_.ui().udpRelayNoticeShown = true;
            },
            [this](const QString& title, const QString& message) {
                if (objects_->userFeedback != nullptr) {
                    objects_->userFeedback->showTrayMessage(title, message, false, 15000);
                }
            },
            [this](const QString& message, bool warning) {
                appendResult(
                    OperationResult::ok(message),
                    warning ? LogSeverity::Warning : LogSeverity::Info);
            }},
        objects_->mainWindow.get());
    QObject::connect(objects_->proxySession.get(), &ProxySession::activated,
                     objects_->udpRelayDiagnosisCoordinator.get(), [this]() {
                         if (objects_->udpRelayDiagnosisCoordinator != nullptr) {
                             objects_->udpRelayDiagnosisCoordinator->noteSessionActivated();
                         }
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::auxiliaryRecoveryFailed,
                     objects_->mainWindow.get(), [this](const QString& warning) {
                         // Automatic recovery gave up while the session stayed up:
                         // a status-bar warning alone is too easy to miss when
                         // TUN traffic is down, so the tray says it too. The log
                         // line is already written by the session.
                         if (objects_->trayController != nullptr
                             && objects_->trayController->isAvailable()) {
                             objects_->trayController->showMessage(
                                 QCoreApplication::translate("AppBootstrap", "TUN traffic is down"),
                                 warning, true, 10000);
                         }
                         syncStatusIndicators();
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::stopped,
                     objects_->udpRelayDiagnosisCoordinator.get(), [this]() {
                         if (objects_->udpRelayDiagnosisCoordinator != nullptr) {
                             objects_->udpRelayDiagnosisCoordinator->noteSessionStopped();
                         }
                     });

    // Network check. A manual, on-demand report: it reads the config, measures four things and
    // says what they imply. It never feeds computeProxyUiState() (the location probe owns that)
    // and never changes a setting -- see NetworkCheckCoordinator's header for why.
    objects_->networkCheckCoordinator = std::make_unique<NetworkCheckCoordinator>(
        NetworkCheckCoordinator::Dependencies{
            [this]() { return config_; },
            [this]() {
                return objects_->systemProxyService != nullptr
                    && objects_->systemProxyService->isEnabled();
            }},
        objects_->mainWindow.get());
    auto* networkCheckDialog = new NetworkCheckDialog(objects_->mainWindow.get());
    QObject::connect(
        objects_->mainWindow.get(),
        &MainWindow::networkCheckRequested,
        networkCheckDialog,
        [this, networkCheckDialog]() {
            if (objects_->networkCheckCoordinator == nullptr) {
                return;
            }
            networkCheckDialog->show();
            networkCheckDialog->raise();
            networkCheckDialog->activateWindow();
            networkCheckDialog->setRunning(
                QCoreApplication::translate("AppBootstrap", "Starting the check..."));
            objects_->networkCheckCoordinator->start();
        });
    QObject::connect(
        networkCheckDialog,
        &NetworkCheckDialog::runAgainRequested,
        networkCheckDialog,
        [this, networkCheckDialog]() {
            if (objects_->networkCheckCoordinator == nullptr) {
                return;
            }
            networkCheckDialog->setRunning(
                QCoreApplication::translate("AppBootstrap", "Starting the check..."));
            objects_->networkCheckCoordinator->start();
        });
    QObject::connect(
        objects_->networkCheckCoordinator.get(),
        &NetworkCheckCoordinator::progress,
        networkCheckDialog,
        &NetworkCheckDialog::setRunning);
    QObject::connect(
        objects_->networkCheckCoordinator.get(),
        &NetworkCheckCoordinator::finished,
        networkCheckDialog,
        &NetworkCheckDialog::setReport);

    QObject::connect(objects_->proxySession.get(), &ProxySession::activated,
                     objects_->mainWindow.get(), [this]() {
                         setCurrentActivationPending_ = false;
                         // A working session is the one state in which the undo warning is
                         // definitely stale.
                         if (!systemProxyUndoWarning_.isEmpty()) {
                             systemProxyUndoWarning_.clear();
                             syncStatusIndicators();
                         }
                         // Activation confirms what the backend rendered:
                         // groupPlanActive_ (and the group-mode log line)
                         // follow that outcome, so a fallback to the fixed
                         // node neither suppresses failover nor claims
                         // group mode.
                         syncGroupPlanActiveFromSession();
                         // Any successful activation ends an auto-switch failure streak and
                         // kicks the warm round, so the group's data is fresh while this
                         // session lives.
                         if (objects_->autoSwitchCoordinator != nullptr) {
                             objects_->autoSwitchCoordinator->noteSessionActivated();
                         }
                         applyTerminalProxyPreference();
                         startControlApiPolling();
                         if (objects_->mainWindow != nullptr) {
                             objects_->mainWindow->setCoreSelectedNodeText(groupModeStatusText());
                         }
                         // A switch queued while this activation was in flight replays now, as a
                         // fresh click against the settled session (stop-and-switch when a core
                         // runs, plain enable otherwise). Last, because the replay may stop this
                         // session again; the next activation re-applies terminal proxy/polling.
                         if (objects_->defaultServerSwitchCoordinator != nullptr) {
                             objects_->defaultServerSwitchCoordinator->resumePendingActivationSwitch();
                         }
                     });
    if (objects_->coreControlApiClient != nullptr) {
        QObject::connect(objects_->coreControlApiClient.get(),
                         &CoreControlApiClient::currentSelectionChanged,
                         objects_->mainWindow.get(),
                         [this](const QString&, const QString& now) {
                             // An empty `now` is the client clearing a
                             // selection it can no longer confirm; a
                             // non-empty one only counts while the group
                             // really rendered.
                             coreSelectedNodeId_ = groupPlanActuallyActive() ? now : QString();
                             if (objects_->mainWindow != nullptr) {
                                 objects_->mainWindow->setCoreSelectedNodeText(groupModeStatusText());
                             }
                         });
        QObject::connect(objects_->coreControlApiClient.get(),
                         &CoreControlApiClient::trafficUpdated,
                         objects_->mainWindow.get(),
                         [this](qint64 upBps, qint64 downBps, int connectionCount) {
                             if (objects_->mainWindow == nullptr || !config_.ui().showRealtimeTraffic) {
                                 return;
                             }
                             objects_->mainWindow->setRealtimeTrafficText(
                                 QStringLiteral("\u2191 %1/s \u2193 %2/s \u00b7 %3")
                                     .arg(formatByteCount(static_cast<quint64>(qMax<qint64>(0, upBps))),
                                          formatByteCount(static_cast<quint64>(qMax<qint64>(0, downBps))))
                                     .arg(connectionCount));
                         });
        QObject::connect(objects_->coreControlApiClient.get(),
                         &CoreControlApiClient::connectionsUpdated,
                         objects_->mainWindow.get(),
                         [this](const QVector<CoreControlApiParsing::ConnectionInfo>& connections) {
                             if (objects_->mainWindow != nullptr) {
                                 objects_->mainWindow->setConnections(connections);
                             }
                         });
        QObject::connect(objects_->mainWindow.get(),
                         &MainWindow::closeConnectionRequested,
                         objects_->coreControlApiClient.get(),
                         &CoreControlApiClient::closeConnection);
        // Detail rows only while the table is on screen. The totals poll
        // keeps running either way -- the status-bar rate and count come
        // from it -- but building and emitting the per-connection rows
        // every second for a hidden panel (the default) was waste that
        // grew with the connection count.
        objects_->coreControlApiClient->setConnectionDetailsWanted([this]() {
            return objects_->mainWindow != nullptr
                && objects_->mainWindow->isConnectionsPanelVisible();
        });
        QObject::connect(objects_->mainWindow.get(),
                         &MainWindow::connectionsPanelShown,
                         objects_->coreControlApiClient.get(),
                         &CoreControlApiClient::pollNow);
        QObject::connect(objects_->coreControlApiClient.get(),
                         &CoreControlApiClient::availabilityChanged,
                         objects_->mainWindow.get(),
                         [this](bool available) {
                             if (!available) {
                                 // No stale group node beside cleared
                                 // traffic: fall back to the bare group
                                 // label (or nothing in fixed mode) until
                                 // polling confirms a selection again.
                                 coreSelectedNodeId_.clear();
                                 if (objects_->mainWindow != nullptr) {
                                     objects_->mainWindow->setRealtimeTrafficText(QString());
                                     objects_->mainWindow->setCoreSelectedNodeText(
                                         groupModeStatusText());
                                 }
                             }
                         });
    }
    QObject::connect(objects_->proxySession.get(), &ProxySession::systemProxyUndoFailed,
                     objects_->mainWindow.get(), [this](const QString& warning) {
                         // Display only, like the exit-location warning: a log line and a
                         // status-bar segment, never a second registry write.
                         appendResult(OperationResult::fail(warning), LogSeverity::Warning);
                         systemProxyUndoWarning_ = warning;
                         syncStatusIndicators();
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::stopped,
                     objects_->mainWindow.get(), [this]() {
                         // The user's own stop outranks any switch queued while an activation
                         // was in flight: replaying it would start the proxy they just asked
                         // to have off. (A failed startup does not land here; it resumes.)
                         if (objects_->defaultServerSwitchCoordinator != nullptr) {
                             objects_->defaultServerSwitchCoordinator->discardPendingActivationSwitch();
                         }
                         if (!objects_->proxySession->isTransitioning()) {
                             restoreTerminalProxy();
                             // Generated configs carry credentials and are
                             // regenerated on the next start; a plain stop
                             // removes them too, not only exit. Transitioning
                             // (restart/switch) keeps them for the core that
                             // is about to read them.
                             removeGeneratedRuntimeConfigs();
                             stopControlApiPolling();
                             // The rendered outcome stays until the next
                             // start, so a failure handler can still tell
                             // whether the dead session really was group
                             // mode or had fallen back to the fixed node.
                         }
                         syncStatusIndicators();
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::logMessage,
                     objects_->mainWindow.get(), [this](const QString& msg) { appendResult(OperationResult::ok(msg)); });
    QObject::connect(objects_->proxySession.get(), &ProxySession::coreUpdateResumeRequested,
                     objects_->mainWindow.get(), [this]() {
                         if (objects_->coreUpdateCoordinator != nullptr) {
                             objects_->coreUpdateCoordinator->continuePendingCoreUpdate();
                         }
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::coreUpdateStopSuperseded,
                     objects_->mainWindow.get(), [this]() {
                         // The user stopped/switched/restarted the core while
                         // an update was waiting for it to stop: invalidate
                         // the update's gate so it neither installs over nor
                         // restarts after the user's action.
                         if (objects_->coreUpdateCoordinator != nullptr) {
                             objects_->coreUpdateCoordinator->supersedePendingCoreUpdate();
                         }
                     });
    QObject::connect(objects_->proxySession.get(), &ProxySession::serverSwitchResumeRequested,
                     objects_->mainWindow.get(), [this](const QString& indexId, bool enableTun, bool showOverlay) {
                         if (objects_->defaultServerSwitchCoordinator != nullptr) {
                             objects_->defaultServerSwitchCoordinator->scheduleSwitchAfterCoreStopped(
                                 indexId,
                                 enableTun,
                                 showOverlay);
                         }
                     });
    objects_->proxySession->setCoreSwitchConfirmation([this](const CoreLaunchCompatDecision& decision) {
        if (DialogUtils::askYesNoQuestion(
                objects_->mainWindow.get(),
                QCoreApplication::translate("AppBootstrap", "Core Compatibility"),
                coreLaunchCompatSwitchPrompt(decision),
                QMessageBox::Yes)
            != QMessageBox::Yes) {
            return false;
        }

        // Persist the switch so the prompt does not reappear on every start.
        for (CoreTypeItem& item : config_.policy().coreTypeItems) {
            if (item.configType == static_cast<int>(decision.configType)) {
                item.coreType = static_cast<int>(decision.resolvedCore);
            }
        }
        if (objects_->serverService != nullptr) {
            const OperationResult saveResult = objects_->serverService->save(config_);
            if (!saveResult.success) {
                appendResult(OperationResult::fail(QStringLiteral("%1 %2").arg(
                    QCoreApplication::translate("AppBootstrap", "Failed to save settings."),
                    saveResult.message)));
            }
        }
        return true;
    });
}

// A start failed because its group target cannot run at all (no embeddable member, or a
// launch core that cannot build an auto-select group): a START would only fail on it again, so
// the target is spent right away, before any queued switch replays. Only the target that failed
// is cleared -- a group the user picked since stays.
void AppBootstrap::spendFailedGroupTarget(const QString& locationId)
{
    const QString failedTarget = config_.ui().activeLocationGroupId.trimmed();
    if (failedTarget.isEmpty() || failedTarget.compare(locationId.trimmed(), Qt::CaseInsensitive) != 0) {
        return;
    }
    config_.ui().activeLocationGroupId.clear();
    if (objects_->serverService != nullptr) {
        appendResult(objects_->serverService->save(config_));
        appendResult(OperationResult::ok(QCoreApplication::translate(
            "AppBootstrap", "The active location group target was cleared because it cannot run.")));
    }
    syncStatusIndicators();
}

// The leave-group-mode offer after a spent group target (SessionFailureFallbackCoordinator,
// queued, only when no queued switch replayed and nothing is activating by now). The target is
// already spent. "Yes" returns the server list to subscription grouping and starts the current
// single node, the pre-group shape whose core resolution is the single-node path's own.
void AppBootstrap::offerSubscriptionModeAfterGroupTargetFailure(const QString& locationId, const QString& reason)
{
    if (shuttingDown_.load() || objects_->mainWindow == nullptr) {
        return;
    }

    const QMessageBox::StandardButton choice = DialogUtils::askYesNoQuestion(
        objects_->mainWindow.get(),
        QCoreApplication::translate("AppBootstrap", "Location Group Unavailable"),
        QCoreApplication::translate(
            "AppBootstrap",
            "The location group '%1' cannot run as an auto-select group:\n%2\n\nSwitch to subscription grouping and connect the current server as a single node?")
            .arg(locationId, reason));
    if (choice != QMessageBox::Yes) {
        return;
    }

    config_.ui().mainGroupByLocation = false;
    if (objects_->serverService != nullptr) {
        appendResult(objects_->serverService->save(config_));
    }
    syncWindow();
    if (resolveActiveServerSnapshot().has_value()) {
        enableSystemProxy(true);
    } else {
        appendResult(OperationResult::fail(QCoreApplication::translate(
            "AppBootstrap", "No server is selected; pick a single server to connect.")));
    }
}

void AppBootstrap::wireRuntimeStateSignals()
{
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::snapshotApplied,
                     objects_->mainWindow.get(), &MainWindow::applyRuntimeState);
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::currentServerSegmentChanged,
                     objects_->trayController.get(), [this](const QString& name, const QString&, const QString&) {
                         if (objects_->trayController != nullptr) {
                             objects_->trayController->setCurrentServerName(name);
                         }
                     });
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::proxyUiStateChanged,
                     objects_->trayController.get(), [this](ProxyUiState state) {
                         if (objects_->trayController == nullptr) {
                             return;
                         }
                         objects_->trayController->setProxyUiState(state);
                     });
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::exitUnverifiedChanged,
                     objects_->trayController.get(), [this](bool exitUnverified) {
                         if (objects_->trayController != nullptr) {
                             objects_->trayController->setExitUnverified(exitUnverified);
                         }
                     });
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::systemProxyStateChanged,
                     objects_->trayController.get(), [this](int mode, bool enabled) {
                         if (objects_->trayController != nullptr) {
                             objects_->trayController->setSystemProxyState(mode, enabled);
                         }
                     });
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::autoRunChanged,
                     objects_->trayController.get(), [this](bool enabled) {
                         if (objects_->trayController != nullptr) {
                             objects_->trayController->setAutoRunEnabled(enabled);
                         }
                     });
    QObject::connect(objects_->runtimeState.get(), &RuntimeState::routingStatusChanged,
                     objects_->trayController.get(), [this](const QString& routingText, const QString&) {
                         if (objects_->trayController != nullptr) {
                             objects_->trayController->setRoutingSummary(routingText);
                         }
                     });
}

void AppBootstrap::wireBackgroundTaskSignals()
{
    QObject::connect(objects_->backgroundTasks.get(), &BackgroundTaskCoordinator::activeKindChanged,
                     objects_->mainWindow.get(), [this](BackgroundTaskCoordinator::Kind kind) {
                         if (objects_->mainWindow != nullptr) {
                             objects_->mainWindow->setBackgroundTaskCancellable(
                                 kind == BackgroundTaskCoordinator::Kind::SpeedTest
                                 || kind == BackgroundTaskCoordinator::Kind::SubscriptionUpdate);
                         }
                     });
    QObject::connect(objects_->backgroundTasks.get(), &BackgroundTaskCoordinator::runningChanged,
                     objects_->mainWindow.get(), &MainWindow::setBackgroundTaskRunning);
    QObject::connect(objects_->mainWindow.get(), &MainWindow::cancelBackgroundTaskRequested,
                     objects_->mainWindow.get(), [this]() { cancelActiveBackgroundTask(); });
    QObject::connect(objects_->backgroundTasks.get(), &BackgroundTaskCoordinator::descriptionChanged,
                     objects_->mainWindow.get(), &MainWindow::setBackgroundTaskDescription);
    QObject::connect(objects_->backgroundTasks.get(), &BackgroundTaskCoordinator::runningChanged,
                     objects_->trayController.get(), &TrayController::setBackgroundTaskRunning);
    QObject::connect(objects_->backgroundTasks.get(), &BackgroundTaskCoordinator::descriptionChanged,
                     objects_->trayController.get(), &TrayController::setBackgroundTaskDescription);

    // Memory hand-back. Every subscription update and import, speed test (including the
    // auto-switch warm rounds) and core/geo/app download holds the single background task
    // slot, so its running -> idle edge is the "a big job just finished" moment; the window's
    // own hide is the "gone to the tray" moment. The coordinator debounces both.
    objects_->processMemoryTrimCoordinator = std::make_unique<ProcessMemoryTrimCoordinator>(
        ProcessMemoryTrimCoordinator::Operations{
            []() { ProcessMemory::releaseFreeHeapMemory(); },
            []() { ProcessMemory::trimWorkingSet(); },
            []() { QPixmapCache::clear(); }});
    objects_->processMemoryTrimCoordinator->watchWindow(objects_->mainWindow.get());
    QObject::connect(objects_->backgroundTasks.get(), &BackgroundTaskCoordinator::runningChanged,
                     objects_->processMemoryTrimCoordinator.get(),
                     &ProcessMemoryTrimCoordinator::noteBackgroundTaskRunning);
}

void AppBootstrap::wireMainWindowCommands()
{
    QObject::connect(objects_->mainWindow.get(), &MainWindow::addServerRequested, objects_->mainWindow.get(), [this]() {
        if (objects_->serverEditorCoordinator != nullptr) {
            objects_->serverEditorCoordinator->addServer();
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::editServerRequested, objects_->mainWindow.get(), [this](const QString& indexId) {
        if (objects_->serverEditorCoordinator != nullptr) {
            objects_->serverEditorCoordinator->editServer(indexId);
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::importFromClipboardRequested, objects_->mainWindow.get(), [this]() {
        importFromClipboard();
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::updateSubscriptionsRequested, objects_->mainWindow.get(), [this]() {
        if (objects_->subscriptionWorkflowCoordinator != nullptr) {
            objects_->subscriptionWorkflowCoordinator->updateAll();
        }
    });
    QObject::connect(
        objects_->mainWindow.get(),
        &MainWindow::updateCurrentSubscriptionRequested,
        objects_->mainWindow.get(),
        [this](const QString& subscriptionId) {
            updateCurrentSubscription(subscriptionId);
        });
    QObject::connect(
        objects_->mainWindow.get(),
        &MainWindow::updateCurrentSubscriptionViaProxyRequested,
        objects_->mainWindow.get(),
        [this](const QString& subscriptionId) {
            updateCurrentSubscriptionViaProxy(subscriptionId);
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::hideSubscriptionRequested, objects_->mainWindow.get(), [this](const QString& subscriptionId) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->hideSubscription(subscriptionId);
        }
    });
    // The deferred half of the hide: the window says "the gesture ended", and whatever is in memory
    // becomes the file. Nothing here decides what to save -- the coordinator writes the config it
    // already holds, so a hide followed by a move followed by an un-hide is one write of the final
    // list rather than three writes of intermediate ones.
    QObject::connect(
        objects_->mainWindow.get(),
        &MainWindow::pendingEditsCheckpointReached,
        objects_->mainWindow.get(),
        [this]() {
            if (objects_->serverCollectionCoordinator != nullptr) {
                objects_->serverCollectionCoordinator->persistPendingSubscriptionEdits();
            }
        });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::deleteSubscriptionRequested, objects_->mainWindow.get(), [this](const QString& subscriptionId) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->deleteSubscription(subscriptionId);
        }
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::updateCoreRequested, objects_->mainWindow.get(), [this](int coreTypeValue) {
        if (objects_->coreUpdateCoordinator == nullptr) {
            return;
        }

        CoreUpdateCoordinator::Request request;
        request.coreTypeValue = coreTypeValue;
        request.startAfterSuccess = false;
        request.progressContext = objects_->mainWindow.get();
        request.dialogParent = objects_->mainWindow.get();
        objects_->coreUpdateCoordinator->updateCore(request);
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::updateGeoResourcesRequested, objects_->mainWindow.get(), [this]() {
        if (objects_->geoResourceUpdateCoordinator != nullptr) {
            objects_->geoResourceUpdateCoordinator->updateGeoResources();
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::enableSystemProxyRequested, objects_->mainWindow.get(), [this]() {
        enableSystemProxy(true);
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::retryCoreStartupRequested, objects_->mainWindow.get(), [this]() {
        retryCoreStartup(true);
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::disableSystemProxyRequested, objects_->mainWindow.get(), [this]() {
        disableSystemProxy();
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::tunEnabledChanged, objects_->mainWindow.get(), [this](bool enabled) {
        setTunEnabled(enabled);
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::routingModeSelected, objects_->mainWindow.get(), [this](const QString& routingModeId) {
        const QString previousRoutingModeId = config_.collection().routingModeId;
        const OperationResult result = objects_->routingService->setRoutingMode(config_, routingModeId);
        handleRoutingSelectionResult(result, previousRoutingModeId);
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::settingsRequested, objects_->mainWindow.get(), [this]() {
        openSettingsDialog();
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::openSettingsAtSubscriptionsTabRequested, objects_->mainWindow.get(), [this]() {
        openSettingsDialog(1);
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::openSettingsAtRoutingTabRequested, objects_->mainWindow.get(), [this]() {
        openSettingsDialog(2);
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::aboutRequested, objects_->mainWindow.get(), [this]() {
        openAboutDialog();
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::shortcutsRequested, objects_->mainWindow.get(), [this]() {
        openShortcutsCheatSheet();
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::checkAppUpdateRequested, objects_->mainWindow.get(), [this]() {
        checkAppUpdates(true);
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::downloadAppUpdateRequested, objects_->mainWindow.get(), [this]() {
        if (objects_->appUpdateCheckCoordinator != nullptr) {
            objects_->appUpdateCheckCoordinator->downloadLatestAvailableUpdate(objects_->mainWindow.get());
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::autoSwitchInGroupChanged,
                     objects_->mainWindow.get(), [this](bool enabled) {
                         config_.ui().autoSwitchInGroup = enabled;
                         if (objects_->serverService != nullptr) {
                             appendResult(objects_->serverService->save(config_));
                         }
                     });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::uwpLoopbackRequested, objects_->mainWindow.get(), [this]() {
        openUwpLoopbackDialog();
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::removeServersRequested, objects_->mainWindow.get(), [this](const QStringList& indexIds) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->removeServers(indexIds);
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::moveServersRequested, objects_->mainWindow.get(), [this](const QStringList& indexIds, int operation) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->moveServers(indexIds, static_cast<ServerMoveOperation>(operation));
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::reorderServersRequested, objects_->mainWindow.get(), [this](const QStringList& orderedIndexIds) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->reorderServers(orderedIndexIds);
        }
    });

    // Location-grouping state: straight through to the coordinator, which writes the per-server
    // state fields and syncs. None of the three may touch the core -- grouping is a view over the
    // same nodes, not a different runtime configuration.
    QObject::connect(objects_->mainWindow.get(), &MainWindow::setServersLocationRequested, objects_->mainWindow.get(), [this](const QStringList& indexIds, const QString& locationId) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->setServersLocation(indexIds, locationId);
        }
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::toggleServerFavoriteRequested, objects_->mainWindow.get(), [this](const QStringList& indexIds, bool favorite) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->setServersFavorite(indexIds, favorite);
        }
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::applyExitLocationToActiveServerRequested, objects_->mainWindow.get(), [this]() {
        // The display probe already answered where the active node exits; the fix applies that
        // answer as a manual assignment. No probe is re-run from the menu path.
        const QString countryCode = objects_->proxySession != nullptr
            ? objects_->proxySession->serverCountryCode()
            : QString();
        if (countryCode.isEmpty() || objects_->serverCollectionCoordinator == nullptr) {
            return;
        }
        objects_->serverCollectionCoordinator->applyExitLocationToActiveServer(countryCode);
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::moveSubscriptionsRequested, objects_->mainWindow.get(), [this](const QStringList& subscriptionIds, int operation) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->moveSubscriptions(
                subscriptionIds,
                static_cast<SubscriptionOrder::MoveOperation>(operation));
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::reorderSubscriptionsRequested, objects_->mainWindow.get(), [this](const QStringList& orderedSubscriptionIds) {
        if (objects_->serverCollectionCoordinator != nullptr) {
            objects_->serverCollectionCoordinator->reorderSubscriptions(orderedSubscriptionIds);
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::setDefaultServerRequested, objects_->mainWindow.get(), [this](const QString& indexId) {
        // The tab the click came from decides which group a node in two groups means.
        routeServerActivationGesture(indexId, objects_->mainWindow->viewedLocationId());
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::connectLocationGroupRequested, objects_->mainWindow.get(), [this](const QString& locationId) {
        if (objects_->defaultServerSwitchCoordinator != nullptr) {
            objects_->defaultServerSwitchCoordinator->activateLocationGroup(locationId);
        }
    });
    // The group-session escape hatch: during a location-group session every ordinary click is
    // gesture-routed (same group no-op / other group switch), so leaving the auto-select group
    // for a plain single-node session needs this explicit entry. It goes straight to the
    // coordinator -- the same deliberate gesture bypass "Set Current with TUN On" and the
    // auto-switch failure fallback use (the bypass also clears the group target).
    QObject::connect(objects_->mainWindow.get(), &MainWindow::connectSoloServerRequested, objects_->mainWindow.get(), [this](const QString& indexId) {
        if (objects_->defaultServerSwitchCoordinator != nullptr) {
            objects_->defaultServerSwitchCoordinator->setDefaultServer(indexId);
        }
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::setDefaultServerWithTunRequested, objects_->mainWindow.get(), [this](const QString& indexId) {
        if (objects_->defaultServerSwitchCoordinator != nullptr) {
            objects_->defaultServerSwitchCoordinator->setDefaultServerWithTun(indexId);
        }
    });
    QObject::connect(objects_->mainWindow.get(), &MainWindow::testServersRequested, objects_->mainWindow.get(), [this](const QStringList& indexIds) {
        if (objects_->speedTestCoordinator != nullptr) {
            objects_->speedTestCoordinator->startSpeedTest(indexIds);
        }
    });

    QObject::connect(objects_->mainWindow.get(), &MainWindow::hiddenToTray, objects_->mainWindow.get(), [this]() {
        objects_->mainWindow->appendLog(QStringLiteral("Main window hidden to tray."));
    });
}

void AppBootstrap::wireTraySignals()
{
    QObject::connect(objects_->trayController.get(), &TrayController::proxyToggleRequested,
                     objects_->mainWindow.get(), [this]() {
                         objects_->mainWindow->triggerProxyToggle();
                     });

    QObject::connect(objects_->trayController.get(), &TrayController::defaultServerRequested, objects_->mainWindow.get(), [this](const QString& indexId) {
        routeServerActivationGesture(indexId);
    });

    QObject::connect(objects_->trayController.get(), &TrayController::routingRequested, objects_->mainWindow.get(), [this](const QString& routingModeId) {
        const QString previousRoutingModeId = config_.collection().routingModeId;
        const OperationResult result = objects_->routingService->selectRouting(config_, routingModeId);
        handleRoutingSelectionResult(result, previousRoutingModeId);
    });

    QObject::connect(objects_->trayController.get(), &TrayController::autoRunToggled, objects_->mainWindow.get(), [this](bool enabled) {
        setAutoRunEnabled(enabled);
    });

    QObject::connect(objects_->trayController.get(), &TrayController::quitRequested, objects_->mainWindow.get(), [this]() {
        objects_->mainWindow->requestExit();
    });
}
