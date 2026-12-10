#include "app/RuntimeStateSnapshotBuilder.h"

#include <utility>

#include <QCoreApplication>

#include "common/LocalInboundPorts.h"
#include "domain/models/RoutingProfiles.h"
#include "appcore/ProxyUiStateDecision.h"

RuntimeStateSnapshotBuilder::RuntimeStateSnapshotBuilder(Callbacks callbacks)
    : callbacks_(std::move(callbacks))
{
}

// In group mode the segment the window, tray and status bar show is the group and the node
// the core currently uses, not the anchor the config records. Until the first Clash-API
// answer arrives the group is still named, so a group session never displays as a bare node.
QString RuntimeStateSnapshotBuilder::displayServerName(const Inputs& inputs) const
{
    if (inputs.activeLocationGroupId.trimmed().isEmpty()) {
        return inputs.currentServerName;
    }

    const QString groupName = inputs.activeLocationGroupId == QLatin1String("FAVORITE")
        ? QCoreApplication::translate("AppBootstrap", "Favorite")
        : inputs.activeLocationGroupId;
    const QString withGroup = QCoreApplication::translate("AppBootstrap", "%1 group, %2 node(s)")
        .arg(groupName)
        .arg(inputs.activeLocationGroupMemberCount);
    return inputs.currentInCoreServerName.trimmed().isEmpty()
        ? withGroup
        : QStringLiteral("%1 | %2").arg(withGroup, inputs.currentInCoreServerName);
}

RuntimeStateSnapshot RuntimeStateSnapshotBuilder::buildSnapshot(const Inputs& inputs)
{
    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = displayServerName(inputs);
    snapshot.currentServerLocation = inputs.currentServerLocation;
    snapshot.currentServerWarning = inputs.currentServerWarning;
    snapshot.activeLocationGroupId = inputs.activeLocationGroupId;
    snapshot.activeLocationGroupMemberCount = inputs.activeLocationGroupMemberCount;
    snapshot.currentInCoreServerId = inputs.currentInCoreServerId;
    snapshot.currentInCoreServerName = inputs.currentInCoreServerName;
    snapshot.systemProxyUndoWarning = inputs.systemProxyUndoWarning;
    if (inputs.config != nullptr) {
        snapshot.routingSummary = buildRoutingSummaryText(*inputs.config);
        snapshot.listenSummary = buildListenSummaryText(*inputs.config);
    }
    snapshot.proxyUiState = computeProxyUiState(inputs);
    snapshot.systemProxyMode = inputs.systemProxyMode;
    snapshot.systemProxyApplied = inputs.systemProxyApplied;
    snapshot.coreRunning = inputs.coreRunning;
    snapshot.coreReady = inputs.coreReady;
    snapshot.outboundReachable = inputs.outboundReachable;
    snapshot.autoRunEnabled = inputs.autoRunEnabled;
    logProxySyncDiagnostic(inputs, snapshot);
    return snapshot;
}

QString RuntimeStateSnapshotBuilder::buildRoutingSummaryText(const Config& config) const
{
    const QList<RoutingItem> items = RoutingProfiles::routingItems(config.collection());
    if (items.isEmpty()) {
        return QCoreApplication::translate("AppBootstrap", "Basic");
    }

    const int index = RoutingProfiles::selectedRoutingIndex(config.collection());
    if (index >= 0 && index < items.size()) {
        const QString remarks = items.at(index).remarks.trimmed();
        return remarks.isEmpty()
            ? QCoreApplication::translate("AppBootstrap", "Routing %1").arg(index + 1)
            : remarks;
    }

    return QCoreApplication::translate("AppBootstrap", "Basic");
}

QString RuntimeStateSnapshotBuilder::buildListenSummaryText(const Config& config) const
{
    if (config.localPort <= 0) {
        return QCoreApplication::translate("AppBootstrap", "Unavailable");
    }

    return QCoreApplication::translate("AppBootstrap", "SOCKS %1 | HTTP %2")
        .arg(config.localPort)
        .arg(LocalInboundPorts::httpPort(config));
}

ProxyUiState RuntimeStateSnapshotBuilder::computeProxyUiState(const Inputs& inputs) const
{
    return decideProxyUiState(
        inputs.proxyTransitioning,
        inputs.coreReady,
        inputs.coreRunning,
        inputs.systemProxyApplied,
        inputs.outboundReachable);
}

void RuntimeStateSnapshotBuilder::logProxySyncDiagnostic(const Inputs& inputs, const RuntimeStateSnapshot& snapshot)
{
    const auto stateName = [](ProxyUiState state) -> QString {
        switch (state) {
        case ProxyUiState::Idle:
            return QStringLiteral("Idle");
        case ProxyUiState::Transitioning:
            return QStringLiteral("Transitioning");
        case ProxyUiState::Active:
            return QStringLiteral("Active");
        case ProxyUiState::Inconsistent:
            return QStringLiteral("Inconsistent");
        }
        return QStringLiteral("Unknown");
    };

    if (snapshot.proxyUiState != ProxyUiState::Inconsistent) {
        if (lastProxyUiStateLogged_.has_value()
            && *lastProxyUiStateLogged_ == ProxyUiState::Inconsistent
            && callbacks_.appendLog) {
            callbacks_.appendLog(
                QStringLiteral("Proxy UI state recovered to %1").arg(stateName(snapshot.proxyUiState)));
        }
        lastProxyUiStateLogged_ = snapshot.proxyUiState;
        return;
    }

    if (lastProxyUiStateLogged_.has_value() && *lastProxyUiStateLogged_ == ProxyUiState::Inconsistent) {
        return;
    }

    const QString diagnostic = QCoreApplication::translate(
        "AppBootstrap",
        "Proxy UI state inconsistent: phase=%1 coreProcessRunning=%2 coreReady=%3 "
        "systemProxyApplied=%4 outboundReachable=%5 currentServerLocation=\"%6\" systemProxyMode=%7")
        .arg(inputs.proxyPhaseName)
        .arg(inputs.coreRunning ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(inputs.coreReady ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(snapshot.systemProxyApplied ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(inputs.outboundReachable ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(snapshot.currentServerLocation.trimmed())
        .arg(systemProxyModeDisplayName(snapshot.systemProxyMode));

    lastProxyUiStateLogged_ = ProxyUiState::Inconsistent;
    if (callbacks_.appendLog) {
        callbacks_.appendLog(diagnostic);
        // Name the cause in plain language when it is the known one: the core
        // is still running but the system proxy is off, so somebody turned it
        // off outside the app while the session was active. The other
        // Inconsistent shapes keep only the diagnostic above.
        if (inputs.coreRunning && !snapshot.systemProxyApplied) {
            callbacks_.appendLog(QCoreApplication::translate(
                "AppBootstrap",
                "The system proxy was turned off outside the app while the session is running."));
        }
    }
}
