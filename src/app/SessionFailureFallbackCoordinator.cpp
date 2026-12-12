#include "app/SessionFailureFallbackCoordinator.h"

#include <utility>

#include <QTimer>

SessionFailureFallbackCoordinator::SessionFailureFallbackCoordinator(Callbacks callbacks, QObject* parent)
    : QObject(parent)
    , callbacks_(std::move(callbacks))
{
}

SessionFailureFallbackCoordinator::Fallback SessionFailureFallbackCoordinator::handleSessionFailure(
    const QString& reason,
    const QString& spentGroupTargetId)
{
    // Captured from the event before anything below can start another activation: a replay that
    // fails synchronously re-enters this function with its own failure and its own kind.
    const QString spentTarget = spentGroupTargetId.trimmed();
    if (!spentTarget.isEmpty() && callbacks_.spendGroupTarget) {
        callbacks_.spendGroupTarget(spentTarget);
    }
    if (callbacks_.replayQueuedSwitch && callbacks_.replayQueuedSwitch()) {
        return Fallback::QueuedSwitchReplayed;
    }
    if (!spentTarget.isEmpty()) {
        offerLeaveGroupModeQueued(spentTarget, reason);
        return Fallback::LeaveGroupOffer;
    }
    if (callbacks_.autoSwitchWithinGroup) {
        callbacks_.autoSwitchWithinGroup();
    }
    return Fallback::AutoSwitchInGroup;
}

void SessionFailureFallbackCoordinator::offerLeaveGroupModeQueued(
    const QString& spentGroupTargetId,
    const QString& reason)
{
    // Context `this`: a coordinator destroyed before the event loop gets here never asks.
    QTimer::singleShot(0, this, [this, spentGroupTargetId, reason]() {
        if (callbacks_.isShuttingDown && callbacks_.isShuttingDown()) {
            return;
        }
        if (callbacks_.proxyOccupied && callbacks_.proxyOccupied()) {
            return;
        }
        if (callbacks_.offerLeaveGroupMode) {
            callbacks_.offerLeaveGroupMode(spentGroupTargetId, reason);
        }
    });
}
