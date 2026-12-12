#pragma once

#include <functional>
#include <optional>

#include <QString>

#include "domain/models/RuntimeState.h"
#include "common/SystemProxyMode.h"
#include "domain/models/Config.h"

class RuntimeStateSnapshotBuilder final {
public:
    struct Inputs {
        const Config* config = nullptr;
        QString currentServerName;
        QString currentServerLocation;
        QString currentServerWarning;
        // Group activation state; an empty group id means a single-node session and the trio
        // is ignored.
        QString activeLocationGroupId;
        int activeLocationGroupMemberCount = 0;
        QString currentInCoreServerId;
        QString currentInCoreServerName;
        QString systemProxyUndoWarning;
        QString proxyPhaseName;
        SystemProxyMode systemProxyMode = SystemProxyMode::ForcedClear;
        bool systemProxyApplied = false;
        bool autoRunEnabled = false;
        bool proxyTransitioning = false;
        bool coreRunning = false;
        bool coreReady = false;
        // Whether the outbound was confirmed reachable. This is what decides Active, and it is
        // deliberately *not* "the location string is non-empty" any more: a geo lookup that failed
        // while the tunnel works is a missing flag, not a missing connection. The rule itself
        // lives in appcore/ProxyUiStateDecision.h so it can be tested.
        bool outboundReachable = false;
        // True while the session is up on a waived outbound check: Active, but the exit was
        // never verified. Display only -- it qualifies the tray/title text and decides
        // nothing, the same standing as the warning sentence it accompanies.
        bool exitUnverified = false;
    };

    struct Callbacks {
        std::function<void(const QString&)> appendLog;
    };

    explicit RuntimeStateSnapshotBuilder(Callbacks callbacks = {});

    RuntimeStateSnapshot buildSnapshot(const Inputs& inputs);

private:
    QString displayServerName(const Inputs& inputs) const;
private:
    QString buildRoutingSummaryText(const Config& config) const;
    QString buildListenSummaryText(const Config& config) const;
    ProxyUiState computeProxyUiState(const Inputs& inputs) const;
    void logProxySyncDiagnostic(const Inputs& inputs, const RuntimeStateSnapshot& snapshot);

    Callbacks callbacks_;
    std::optional<ProxyUiState> lastProxyUiStateLogged_;
};
