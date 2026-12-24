#include "domain/models/RuntimeState.h"

RuntimeState::RuntimeState(QObject* parent)
    : QObject(parent)
{
}

RuntimeStateSnapshot RuntimeState::snapshot() const
{
    return snapshot_;
}

void RuntimeState::applySnapshot(const RuntimeStateSnapshot& snapshot)
{
    // The undo warning is part of this segment's content now (PR #19): without the term a
    // snapshot whose only semantic change is the warning would keep the segment signal
    // silent. The status-bar label itself repaints through the unconditional snapshotApplied;
    // this predicate only decides the segment-scoped signal.
    const bool currentServerSegmentChanged = snapshot_.currentServerName != snapshot.currentServerName
        || snapshot_.currentServerLocation != snapshot.currentServerLocation
        || snapshot_.currentServerWarning != snapshot.currentServerWarning
        || snapshot_.systemProxyUndoWarning != snapshot.systemProxyUndoWarning;
    const bool proxyUiStateChanged = snapshot_.proxyUiState != snapshot.proxyUiState;
    const bool exitUnverifiedChanged = snapshot_.exitUnverified != snapshot.exitUnverified;
    const bool systemProxyStateChanged = snapshot_.systemProxyMode != snapshot.systemProxyMode
        || snapshot_.systemProxyApplied != snapshot.systemProxyApplied;
    const bool autoRunChanged = snapshot_.autoRunEnabled != snapshot.autoRunEnabled;
    const bool routingStatusChanged = snapshot_.routingSummary != snapshot.routingSummary
        || snapshot_.listenSummary != snapshot.listenSummary;

    snapshot_ = snapshot;

    emit this->snapshotApplied(snapshot_);

    if (currentServerSegmentChanged) {
        emit this->currentServerSegmentChanged(
            snapshot_.currentServerName,
            snapshot_.currentServerLocation,
            snapshot_.currentServerWarning);
    }
    if (proxyUiStateChanged) {
        emit this->proxyUiStateChanged(snapshot_.proxyUiState);
    }
    if (exitUnverifiedChanged) {
        emit this->exitUnverifiedChanged(snapshot_.exitUnverified);
    }
    if (systemProxyStateChanged) {
        emit this->systemProxyStateChanged(
            toLegacySystemProxyModeValue(snapshot_.systemProxyMode),
            snapshot_.systemProxyApplied);
    }
    if (autoRunChanged) {
        emit this->autoRunChanged(snapshot_.autoRunEnabled);
    }
    if (routingStatusChanged) {
        emit this->routingStatusChanged(
            snapshot_.routingSummary,
            snapshot_.listenSummary);
    }
}
