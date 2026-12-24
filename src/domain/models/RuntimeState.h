#pragma once

#include <QObject>
#include <QString>

#include "common/SystemProxyMode.h"

enum class ProxyUiState {
    Idle,
    Transitioning,
    Active,
    Inconsistent
};

struct RuntimeStateSnapshot {
    QString currentServerName;
    QString currentServerLocation;
    QString currentServerWarning;
    // Group activation: the location group the session runs ("" = single-node), how many
    // members its config embeds, and the member the core's auto-select group is currently on
    // (empty until the Clash-API poll answers). currentServerName already carries the composed
    // "GROUP ×N · node" display; the id is for marking the row the core is actually using.
    QString activeLocationGroupId;
    int activeLocationGroupMemberCount = 0;
    QString currentInCoreServerId;
    QString currentInCoreServerName;
    // Set when the session could not undo its registry write (display only, like the
    // OutboundLocationProbe warning): non-empty means the user must act or wait for the
    // next launch's recovery. Cleared when a new activation succeeds.
    QString systemProxyUndoWarning;
    QString routingSummary;
    QString listenSummary;
    ProxyUiState proxyUiState = ProxyUiState::Idle;
    // True while the session is up on a waived outbound check (the gate and the direct
    // cross-check both failed, so the exit was never verified). The tray and the window
    // title qualify their running text with it; the status bar already carries the full
    // warning sentence in currentServerWarning. Only meaningful while proxyUiState is
    // Active -- the flag can outlive the session until the next activation supersedes it.
    bool exitUnverified = false;
    SystemProxyMode systemProxyMode = SystemProxyMode::ForcedClear;
    bool systemProxyApplied = false;
    // The decision inputs behind proxyUiState, carried so the toolbar can name
    // the unmet condition and offer the right action instead of a generic
    // "inconsistent" label. They are display inputs only: RuntimeState's
    // change signals still compare the fields they always compared.
    bool coreRunning = false;
    bool coreReady = false;
    bool outboundReachable = false;
    bool autoRunEnabled = false;
};

class RuntimeState final : public QObject {
    Q_OBJECT

public:
    explicit RuntimeState(QObject* parent = nullptr);

    RuntimeStateSnapshot snapshot() const;
    void applySnapshot(const RuntimeStateSnapshot& snapshot);

signals:
    void snapshotApplied(const RuntimeStateSnapshot& snapshot);
    void currentServerSegmentChanged(const QString& name, const QString& location, const QString& warning);
    void proxyUiStateChanged(ProxyUiState state);
    void exitUnverifiedChanged(bool exitUnverified);
    void systemProxyStateChanged(int mode, bool enabled);
    void autoRunChanged(bool enabled);
    void routingStatusChanged(const QString& routingText, const QString& listenText);

private:
    RuntimeStateSnapshot snapshot_;
};
