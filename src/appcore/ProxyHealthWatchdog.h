#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

#include <QObject>
#include <QString>

#include "appcore/ProxyHealthWatchPolicy.h"
#include "common/OperationResult.h"

class QThreadPool;
class QTimer;
struct Config;
class ProxySession;

// The health watch that used to live inside ProxySession, split out along its ownership
// boundary. It owns every piece of state that exists only for the watch: two single-shot
// timers, the policy, the in-flight flags, and the two injected probes. ProxySession keeps
// the phase machine and calls arm()/cancel() from the five places that used to touch the
// watch inline.
//
// Why this split is safe where others would not be: the watch never writes the phase, never
// starts or stops the core, and never touches the registry. Its only outputs are a warning
// sentence (warningChanged) and log lines (logMessage). ProxySession remains the single
// writer of phase_; the watch is a satellite, not a co-owner of the state machine.
//
// Threading contract, inherited unchanged from the code that lived in ProxySession:
//   * The probes (AvailabilityCheck, DirectConnectivityCheck) are called on a worker
//     thread, so their implementations must not touch this object.
//   * The workers post their answers back through postProbeAnswer(), which checks the
//     lifetime guard and the posting gate (below) before it dereferences `this` in
//     QMetaObject::invokeMethod. Checking the guard inside the queued lambda is not
//     enough: the destructor abandons a probe that outlives the drain budget, and that
//     probe would then call invokeMethod on a destroyed watchdog before the queued
//     check could ever run.
// The guard used for that is supplied by the session (sessionLifetimeGuard): the session
// resets it at the start of its own destructor, before this child is destroyed, so an
// expired guard already covers every case in which the watchdog is gone too. The gate
// covers the remaining race -- the guard still alive at the check, the watchdog
// destroyed while invokeMethod is dereferencing it -- by serialising the post against
// the destructor.
class ProxyHealthWatchdog final : public QObject
{
    Q_OBJECT

public:
    // Runs the node-availability probe. Injected rather than constructed here so a test can
    // supply a scripted answer without standing up a proxy, and a host that leaves it unset
    // gets no watch at all.
    //
    // Called on a background thread, so the implementation must not touch this object.
    using AvailabilityCheck = std::function<OperationResult(const Config& config)>;

    // The unproxied cross-check consulted only while the waived-outbound warning is up:
    // true means "this machine can still reach the probe hosts on its own", which is what
    // retracts that warning. Same injection rule as AvailabilityCheck. When unset, the
    // session's real probe runs through `fallbackDirectProbe` below -- the watchdog has no
    // dependencies of its own to reach it.
    //
    // Called on a background thread, so the implementation must not touch this object.
    using DirectConnectivityCheck = std::function<bool(int timeoutMs)>;

    // Supplies what only the session knows, read on the GUI thread before a worker launches.
    struct SessionStrings {
        // The short handle this activation's log lines carry, e.g. "id=a1b2".
        std::function<QString()> activationTag;
        // The config the availability probe is run against (the session's current request).
        std::function<Config()> probeConfig;
        // The real unproxied probe, used when no DirectConnectivityCheck was injected.
        DirectConnectivityCheck fallbackDirectProbe;
        // Two finished, already-localized sentences. Supplied by the session so they stay in
        // the .ts's "ProxySession" context; a tr() here would orphan the existing entries.
        std::function<QString()> recheckStillUnavailableSentence;
        std::function<QString()> recheckAvailableAgainSentence;
        // The session owns the shutdown state. Injecting the read (rather than keeping a
        // second atomic here) is what makes "no new probe or timer during teardown" true:
        // there is no independent flag that can be left false while the session is going down.
        // Read on the GUI thread only, so a plain predicate is enough.
        std::function<bool()> isShuttingDown;
    };

    // How the watch's probes are dispatched. There is deliberately no thread tracker
    // any more: every probe runs on one pooled thread the watch owns and drains
    // itself (see watchPool()), so the session's tracker has nothing to wait for.
    ProxyHealthWatchdog(
        std::weak_ptr<char> sessionLifetimeGuard,
        SessionStrings sessionStrings,
        QObject* parent);

    // Closes the posting gate, then drains the probe pool within
    // kPoolDrainTimeoutMs; a probe still running is abandoned (its answer is
    // dropped at the gate, before it can touch this object) rather than
    // waited out, keeping the session's bounded shutdown intact.
    ~ProxyHealthWatchdog() override;

    // Test hooks, not API: the pool's existence (the "one reused thread" property
    // is pinned by ProxyHealthWatchdogTests) and whether a probe is in flight.
    // Both are read-only observations no production caller needs.
    QThreadPool* watchPoolHandleForTest() const { return watchPool_; }
    bool probeRunningForTest() const { return watchInProgress_; }
    void setAvailabilityCheck(AvailabilityCheck check);
    void setDirectConnectivityCheck(DirectConnectivityCheck check);

    // The probe period. `intervalMs` is a parameter rather than a constant because the first
    // probe only fires after a full interval, so a test that cannot shorten it can never
    // reach the watch at all. Production callers leave it at the session default.
    // 15 s with the policy's two-failure bar puts the warning roughly
    // 30-45 s after a node goes dark, instead of the previous minute-plus.
    // The probe is one small request through the local inbound, so the
    // doubled cadence costs nothing measurable.
    static constexpr int kDefaultIntervalMs = 15000;
    void setIntervalMs(int intervalMs);

    // Armed when the session reaches Proxying: resets the policy, so a fresh activation has
    // to earn its warning from zero rather than inheriting the previous attempt's count.
    void arm();

    // Disarmed whenever the session leaves Proxying. Stops both timers and forgets the
    // in-flight flags; a probe already on a worker is dropped by the generation check.
    void cancel();

    // The session's outbound gate has one branch that comes up anyway: the node answered
    // nothing *and* this machine cannot reach the probe hosts directly. That branch raises a
    // warning the watch itself can never retract (the node is known fine; the sentence is
    // about the local network). This call tells the watchdog the sentence is up, which arms
    // the direct-connectivity retraction on the watch's own cadence.
    void notifyWaivedOutboundWarningShown();

    // A fresh activation supersedes whatever the previous attempt concluded about the local
    // network: the sentence describing the old core's gate must not describe the new one.
    void notifyFreshActivation();

    bool waivedOutboundWarningActive() const { return waivedOutboundWarningShown_; }

    // The check the session's outbound gate consults after the gate has already failed: the
    // injected check when a host supplied one, otherwise the real probe. Returned as a copy
    // so the caller can carry it into a worker lambda without the worker touching this
    // object -- the same seam-copy rule the watch itself follows.
    DirectConnectivityCheck directConnectivityCheckForGate() const
    {
        if (directConnectivityCheck_) {
            return directConnectivityCheck_;
        }
        return sessionStrings_.fallbackDirectProbe;
    }

signals:
    // The sentence for the status bar, already localized. Empty means "nothing to show";
    // the session forwards it to setServerWarning, which deduplicates unchanged values.
    void warningChanged(const QString& warning);
    // The waived-outbound sentence is no longer true (the direct recheck found a route again).
    // A signal of its own rather than warningChanged(""): by the time the retraction fires the
    // status bar may be showing the watch's own node warning instead, and an empty
    // warningChanged would wipe that too -- leaving the node's warning gone while the policy
    // still counts it as shown, so the watch never warned about the dead node again. The
    // session compares against the waived sentence it set and clears only that one.
    void waivedWarningRetracted();
    void logMessage(const QString& message);

private:
    // Posts a probe answer to `self` from the worker thread, or drops it when
    // the session is gone or destruction has begun. Static, and the worker
    // captures the gate by value: reading a member (or calling a member
    // function) on a watchdog that may already be destroyed would be the very
    // use-after-free this exists to prevent, so `self` travels as a bare
    // pointer value and is dereferenced only under the gate lock. The lock is
    // held across invokeMethod (a queued post, so it never blocks on the GUI
    // thread): the destructor either closes the gate first, and the answer is
    // dropped without touching `self`, or waits for the post to finish while
    // the object is still alive. The queued lambda still re-checks the guard,
    // because the session can go away after a successful post.
    struct PostGate;
    static void postProbeAnswer(
        const std::shared_ptr<PostGate>& gate,
        ProxyHealthWatchdog* self,
        const std::weak_ptr<char>& guard,
        std::function<void()> answer);

    void scheduleWatch();
    void scheduleDirectRecheck();
    void runWatch();
    void finishWatch(const OperationResult& result, quint64 generation);
    void runDirectRecheck();
    void finishDirectRecheck(bool directReachable, quint64 generation);
    Config currentProbeConfig() const;
    bool isShuttingDown() const
    {
        return sessionStrings_.isShuttingDown && sessionStrings_.isShuttingDown();
    }

    // The one thread every probe of this watch runs on, created on first use and
    // never expired. See the watchPool() definition for why it must not be a
    // thread per check.
    QThreadPool* watchPool();
    void releaseWatchPool();

    // Shared with every in-flight probe worker, so the gate outlives this
    // object exactly as long as a worker might still try to post through it.
    struct PostGate {
        std::mutex mutex;
        bool alive = true;
    };
    std::shared_ptr<PostGate> postGate_ = std::make_shared<PostGate>();

    std::weak_ptr<char> sessionLifetimeGuard_;
    SessionStrings sessionStrings_;
    AvailabilityCheck availabilityCheck_;
    DirectConnectivityCheck directConnectivityCheck_;
    ProxyHealthWatchPolicy policy_;
    int intervalMs_ = kDefaultIntervalMs;

    // Null until the first probe; one pooled thread that never expires.
    QThreadPool* watchPool_ = nullptr;

    QTimer* watchTimer_ = nullptr;
    QTimer* directRecheckTimer_ = nullptr;
    // The shutdown budget for draining the probe pool: bounded on purpose (the
    // session's ladder is bounded), and a probe still running past it is
    // abandoned rather than waited out -- the same escape the session's
    // BackgroundThreadTracker has.
    static constexpr int kPoolDrainTimeoutMs = 1500;
    bool watchInProgress_ = false;
    bool directRecheckInProgress_ = false;
    // Bumped on every arm/cancel/fresh-activation. A probe captures the
    // generation it was launched under and its answer is dropped when the
    // generation has moved on: without this, a slow probe from the
    // previous activation could land after a re-arm (active_ true again)
    // and be recorded against the new node, or clear the new watch's
    // in-flight flag. GUI-thread only, like the flags above.
    quint64 generation_ = 0;
    // Set only while the status bar shows the "cannot reach the probe hosts directly either"
    // waiver. That sentence describes the local network, not the node, so nothing in the
    // health watch ever retracts it -- the dedicated recheck does, and only when the machine
    // can reach the probe hosts again.
    bool waivedOutboundWarningShown_ = false;
    // Stays false while the session is not Proxying: a probe before the core is confirmed
    // listening says nothing about the node, and after the session leaves Proxying the
    // core-exit path owns the reporting.
    std::atomic_bool active_{false};
};
