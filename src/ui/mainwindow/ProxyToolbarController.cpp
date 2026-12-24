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

void ProxyToolbarController::sync(
    const Snapshot& snapshot,
    const ServerTableRow* activeServer)
{
    if (proxyToggleAction_ != nullptr) {
        const bool isActive = snapshot.uiState == ProxyUiState::Active;
        // An abnormal state must not leave a greyed-out START as the only
        // affordance: the button says RETRY and stays clickable, and the
        // window routes the click to the startup retry. The log is one
        // click away on the status-bar notice segment.
        const bool abnormal = snapshot.uiState == ProxyUiState::Inconsistent
            || snapshot.startupFailed;
        proxyToggleAction_->setText(
            isActive ? QObject::tr("STOP")
                     : abnormal ? QObject::tr("RETRY") : QObject::tr("START"));
        proxyToggleAction_->setCheckable(true);
        proxyToggleAction_->setChecked(isActive);

        QString toolTip;
        switch (snapshot.uiState) {
        case ProxyUiState::Transitioning:
            toolTip = QObject::tr("Proxy state transition is in progress.");
            break;
        case ProxyUiState::Inconsistent:
            toolTip = QObject::tr(
                "Proxy state is inconsistent. Click to retry startup, or use the status bar notice to view the log.");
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
