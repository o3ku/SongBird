#pragma once

#include <QList>
#include <QString>

#include "domain/models/RuntimeState.h"
#include "domain/models/Config.h"

class QAction;
struct ServerTableRow;

class ProxyToolbarController final {
public:
    struct Snapshot {
        ProxyUiState uiState = ProxyUiState::Idle;
        bool tunEnabled = false;
        // The startup checklist ended in failure: START becomes RETRY even
        // though the session state itself is back to Idle.
        bool startupFailed = false;
        // The decision inputs behind uiState, so the Inconsistent tooltip can
        // name the unmet condition instead of a generic "check logs".
        bool coreRunning = false;
        bool coreReady = false;
        bool systemProxyApplied = false;
        bool outboundReachable = false;
        QList<CoreType> existingCoreTypes;
        QList<CoreTypeItem> coreTypeItems;
    };

    ProxyToolbarController(QAction* proxyToggleAction, QAction* tunToggleAction);

    void sync(
        const Snapshot& snapshot,
        const ServerTableRow* activeServer);

private:
    QAction* proxyToggleAction_ = nullptr;
    QAction* tunToggleAction_ = nullptr;
};
