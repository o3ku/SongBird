#pragma once

#include <functional>

#include <QString>

#include "common/OperationResult.h"
#include "common/SystemProxyMode.h"
#include "common/SystemProxySnapshot.h"
#include "domain/models/Config.h"

class ISystemProxyService;
class ProxySession;
class ServerService;

class SystemProxyCoordinator final {
public:
    struct Dependencies {
        Config& config;
        ServerService& serverService;
        ISystemProxyService* systemProxyService = nullptr;
        ProxySession* proxySession = nullptr;
    };

    struct Callbacks {
        std::function<void(const OperationResult&)> appendResult;
        std::function<void()> syncStatusIndicators;
        std::function<void(bool, bool)> startManagedProxyCore;
        // Persists config_ (including the spent system-proxy snapshot) after a restore. Optional:
        // the exit path already saves on its way out, and a test does not need a repository.
        std::function<void()> persistConfig;
    };

    SystemProxyCoordinator(Dependencies deps, Callbacks callbacks);

    bool saveMode(SystemProxyMode mode);
    void setMode(
        SystemProxyMode mode,
        bool skipTunCleanup = false,
        bool immediateStop = false,
        bool showStartupOverlay = false);
    void clearStateAfterCoreStopped();
    void applyModeOnExit(bool windowsShutdown);
    void cleanupRuntimeForExit(bool windowsShutdown);
    void enable(bool showStartupOverlay = false);
    void retryStartup(bool showStartupOverlay = true);
    void disable();
    // Startup with the app's proxy off: restore a snapshot that survived a crash, otherwise leave
    // the registry untouched -- unless the registry still points at our own port with nothing
    // listening on it, which is a dead leftover no snapshot is needed to recognise: with no
    // snapshot to restore, the sanitized capture (proxy off) is restored instead. A listener
    // means the proxy may be working, so it is left alone. Never clears blindly (see the
    // definition for why).
    void recoverOwnedSystemProxyOnStartup();
    bool updateMode(SystemProxyMode mode) const;
    QString buildExceptions() const;

private:
    void appendResult(const OperationResult& result) const;
    void syncStatusIndicators() const;
    void startManagedProxyCore(bool skipTunCleanup, bool showStartupOverlay) const;
    // Captures the user's own proxy settings the first time this session writes to the registry.
    void captureSnapshotIfNeeded();
    // The three ways a snapshot restore can end. They must not collapse into
    // a bool: "no snapshot survived" is the one case where clearing is the
    // fallback, while "the restore write failed" means the snapshot is the
    // only record of the user's own proxy and clearing would delete the
    // very settings it exists to put back.
    enum class SnapshotRestoreOutcome {
        NoSnapshot,
        Restored,
        Failed
    };
    SnapshotRestoreOutcome restoreCapturedSnapshotOutcome();
    // Puts the captured snapshot back and marks it spent. False when there is no snapshot to
    // restore or the write failed.
    bool restoreCapturedSnapshot();

    Dependencies deps_;
    Callbacks callbacks_;
    bool exitProxyStateApplied_ = false;
};
