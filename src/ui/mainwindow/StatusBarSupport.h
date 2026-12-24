#pragma once

#include <QString>

#include "domain/models/RuntimeState.h"

class QFontMetrics;

namespace StatusBarSupport {

// Everything the left-hand "what is in effect" segment needs. The window
// fills it from the runtime snapshot plus its own mirrors (group mode, TUN,
// core name); formatting stays here so it unit-tests without a window.
struct EffectiveStatusInput {
    ProxyUiState proxyUiState = ProxyUiState::Idle;
    bool hasServers = false;
    // Location view with auto-switch on: the core picks the node inside the
    // group, so the sentence names the group and the core's current pick
    // instead of the pinned server.
    bool groupAutoSwitch = false;
    QString groupLabel;
    QString currentServerName;
    // Caller-formatted by the composition root ("Group node: X" / "Group: Y",
    // translated there); parsed back apart here so the group name is never
    // mistaken for a node name.
    QString coreSelectedNodeText;
    QString currentServerLocation;
    QString warningText;
    bool tunEnabled = false;
    bool systemProxyApplied = false;
    bool systemProxyExpected = false;
    // Tooltip-only detail (ports, core): the permanent "Listening:" segment
    // is gone, but the numbers stay one hover away.
    QString listenSummary;
    QString coreName;
};

struct EffectiveStatus {
    QString text;
    QString toolTip;
    // QSS semanticState value: success / warning / error / neutral.
    QString semanticState;
};

QString elideTextWithThreeDots(const QFontMetrics& fontMetrics, const QString& text, int availableWidth);

EffectiveStatus effectiveStatus(const EffectiveStatusInput& input);

// The right-hand segment is on demand only: a running task, an available
// update, or nothing. The idle version string no longer earns permanent
// width at the window's usual ~800px.
QString backgroundTaskStatusText(
    bool backgroundTaskRunning,
    const QString& backgroundTaskDescription,
    const QString& updateAvailableText);

} // namespace StatusBarSupport
