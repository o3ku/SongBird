#pragma once

#include <functional>

#include <QObject>
#include <QString>

// The one place a failed proxy session gets its answer. ProxySession::failed carries the
// failure's kind (spentGroupTargetId), and exactly one of three answers follows for that failure:
//
//   1. a switch the user queued while the failed activation was in flight is replayed -- their
//      choice supersedes the failure, so nothing automatic is added for it, whatever the replay
//      does next (it starts, or fails synchronously and comes back here with its own failure);
//   2. otherwise a spent group target (it cannot run at all) gets the leave-group offer, queued
//      so the dialog never opens inside the failing start's call stack;
//   3. otherwise the ordinary failure gets the in-group auto-switch.
//
// The decision reads the event and the replay's return value only -- no flag that a nested
// failure (a replay failing synchronously inside this very handler) could set or clear in
// between. Before this, the spent-target cue was a separate signal setting a host flag, and the
// failure that a replay superseded still ran the auto-switch after the replay's own failure had
// already been answered, so a queued switch that failed synchronously got both fallbacks.
class SessionFailureFallbackCoordinator final : public QObject {
public:
    enum class Fallback {
        QueuedSwitchReplayed,
        LeaveGroupOffer,
        AutoSwitchInGroup,
    };

    struct Callbacks {
        // DefaultServerSwitchCoordinator::resumePendingActivationSwitch: true when a queued
        // switch was replayed.
        std::function<bool()> replayQueuedSwitch;
        // Clears the persisted group target when it still is the spent one (a group the user
        // picked since stays). Runs before the replay, so a replay re-picking the same group sets
        // it again and fails on its own.
        std::function<void(const QString& spentGroupTargetId)> spendGroupTarget;
        // The leave-group question itself. Called queued, and skipped when an activation runs or
        // is under way by then (the user started something in between; their choice wins).
        std::function<void(const QString& spentGroupTargetId, const QString& reason)> offerLeaveGroupMode;
        std::function<bool()> proxyOccupied;
        std::function<bool()> isShuttingDown;
        // AutoSwitchCoordinator::handleSessionFailure (it keeps its own guards).
        std::function<void()> autoSwitchWithinGroup;
    };

    explicit SessionFailureFallbackCoordinator(Callbacks callbacks, QObject* parent = nullptr);

    // Connect to ProxySession::failed. Returns the answer chosen for this failure.
    Fallback handleSessionFailure(const QString& reason, const QString& spentGroupTargetId);

private:
    void offerLeaveGroupModeQueued(const QString& spentGroupTargetId, const QString& reason);

    Callbacks callbacks_;
};
