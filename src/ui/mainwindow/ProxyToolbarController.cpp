#include "ui/mainwindow/ProxyToolbarController.h"

#include <QAction>

#include "ui/models/ServerTableModel.h"

ProxyToolbarController::ProxyToolbarController(
    QAction* proxyToggleAction,
    QAction* tunToggleAction)
    : proxyToggleAction_(proxyToggleAction)
    , tunToggleAction_(tunToggleAction)
{
}

// Names the unmet condition for an Inconsistent snapshot, in the order a user
// can act on: a running core with the system proxy off is the external change
// this state exists to surface; a ready core with no reachable outbound is a
// server/network problem; anything else is a core that never got up, or a
// combination the snapshot cannot separate, and keeps the generic line.
static QString inconsistentToolTip(const ProxyToolbarController::Snapshot& snapshot)
{
    if (snapshot.coreRunning && !snapshot.systemProxyApplied) {
        return QObject::tr("System proxy is off while the core is running. Stop the session, then start it again to restore the proxy.");
    }
    if (snapshot.coreReady && snapshot.systemProxyApplied && !snapshot.outboundReachable) {
        return QObject::tr("Outbound is unreachable. Check the server and network, then stop and restart the session.");
    }
    if (!snapshot.coreRunning) {
        return QObject::tr("Core is not running. Stop the session, then start it again.");
    }
    if (!snapshot.coreReady) {
        return QObject::tr("Core is running but not ready yet. If it stays like this, stop the session and check the logs.");
    }
    return QObject::tr("Proxy state is inconsistent. Check logs.");
}

void ProxyToolbarController::sync(
    const Snapshot& snapshot,
    const ServerTableRow* activeServer)
{
    if (proxyToggleAction_ != nullptr) {
        const bool isActive = snapshot.uiState == ProxyUiState::Active;
        // In Inconsistent the toggle acts as Stop (see decideProxyToggle and
        // the tray item), so it reads STOP there too -- a RETRY label would
        // promise a restart the click does not perform. RETRY is reserved
        // for a failed startup checklist back in Idle, where the window does
        // route the click to the startup retry; the log is one click away
        // on the status-bar notice segment.
        const bool actsAsStop = isActive || snapshot.uiState == ProxyUiState::Inconsistent;
        proxyToggleAction_->setText(
            actsAsStop ? QObject::tr("STOP")
                       : snapshot.startupFailed ? QObject::tr("RETRY")
                                                : QObject::tr("START"));
        proxyToggleAction_->setCheckable(true);
        proxyToggleAction_->setChecked(isActive);

        QString toolTip;
        switch (snapshot.uiState) {
        case ProxyUiState::Transitioning:
            toolTip = QObject::tr("Proxy state transition is in progress.");
            break;
        case ProxyUiState::Inconsistent:
            toolTip = inconsistentToolTip(snapshot);
            break;
        case ProxyUiState::Active:
            toolTip = QObject::tr("Stop the running core and clear system proxy.");
            break;
        case ProxyUiState::Idle:
            toolTip = snapshot.startupFailed
                ? QObject::tr(
                      "Proxy startup failed. Click to retry startup, or use the status bar notice to view the log.")
                : activeServer == nullptr
                    ? QObject::tr("Select a server, then start proxy.")
                    : QObject::tr("Start the core with the active server and enable system proxy.");
            break;
        }

        proxyToggleAction_->setToolTip(toolTip);
        // Inconsistent stays enabled so the user can stop the session back to
        // Idle instead of being stuck with a disabled toggle; the TUN toggle
        // below stays disabled there.
        proxyToggleAction_->setEnabled(
            snapshot.uiState == ProxyUiState::Idle
            || snapshot.uiState == ProxyUiState::Active
            || snapshot.uiState == ProxyUiState::Inconsistent);
    }

    if (tunToggleAction_ != nullptr) {
        tunToggleAction_->setText(QObject::tr("TUN"));
        tunToggleAction_->setCheckable(true);
        tunToggleAction_->setChecked(snapshot.tunEnabled);
        const bool canToggleTun = snapshot.uiState != ProxyUiState::Transitioning
            && snapshot.uiState != ProxyUiState::Inconsistent;
        QString toolTip = QObject::tr("Enable or disable TUN mode.");
        if (snapshot.uiState == ProxyUiState::Transitioning) {
            toolTip = QObject::tr("Proxy state transition is in progress.");
        } else if (snapshot.uiState == ProxyUiState::Inconsistent) {
            toolTip = QObject::tr("Proxy state is inconsistent. Check logs.");
        }

        tunToggleAction_->setToolTip(toolTip);
        tunToggleAction_->setEnabled(canToggleTun);
    }
}
