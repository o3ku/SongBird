#include "appcore/ProxyHealthWatchdog.h"

#include <utility>

#include <QMetaObject>
#include <QThreadPool>
#include <QTimer>

#include "appcore/OutboundLivenessProbeService.h"
#include "domain/models/Config.h"

// Translation context: every sentence the watchdog emits already exists in the .ts under the
// "ProxySession" context. Rather than duplicating tr() calls here under a new context -- which
// would orphan the existing entries and need a retranslation -- the session hands over the two
// retraction sentences and the activation tag as finished strings (see SessionStrings, which
// the constructor takes). Everything else this class logs is produced by
// ProxyHealthWatchPolicy, which already translates through the session's context. This keeps
// the split translation-neutral: the .ts and the compiled .qm are untouched by it.

ProxyHealthWatchdog::ProxyHealthWatchdog(
    std::weak_ptr<char> sessionLifetimeGuard,
    SessionStrings sessionStrings,
    QObject* parent)
    : QObject(parent)
    , sessionLifetimeGuard_(std::move(sessionLifetimeGuard))
    , sessionStrings_(std::move(sessionStrings))
{
}

ProxyHealthWatchdog::~ProxyHealthWatchdog()
{
    // Close the gate before draining: a probe that finishes from here on has
    // nobody to answer, and postProbeAnswer must drop it without dereferencing
    // this object. A worker already inside postProbeAnswer holds the gate lock,
    // so this waits only for that queued post to land, never for the probe.
    {
        const std::lock_guard<std::mutex> lock(postGate_->mutex);
        postGate_->alive = false;
    }
    releaseWatchPool();
}

void ProxyHealthWatchdog::postProbeAnswer(
    const std::shared_ptr<PostGate>& gate,
    ProxyHealthWatchdog* self,
    const std::weak_ptr<char>& guard,
    std::function<void()> answer)
{
    // Called on the probe worker thread. The gate copy the worker captured
    // keeps the gate alive even when the watchdog is already gone; `self` is
    // only dereferenced under the lock, while the destructor is either still
    // waiting to close the gate (object alive) or has closed it (alive ==
    // false, and we return without touching `self`).
    const std::lock_guard<std::mutex> lock(gate->mutex);
    if (!gate->alive || guard.expired()) {
        return;
    }
    QMetaObject::invokeMethod(self, std::move(answer), Qt::QueuedConnection);
}

// One pooled thread, kept for the life of the watch.
//
// The watch used to launch a fresh QThread per probe: every probe interval
// a thread was created, ran one socket probe against the core, and exited. On the static
// Qt 5.15 build the app ships, that cycle retained memory in the
// network/threads layer at up to ~40 MB/hour while a node was down (and
// ~1-2 MB/hour with a healthy node), measured on the shipped binary over
// staged live runs -- while a local dynamic-Qt build of the same code stayed
// flat, which is what pins the retention to the shipped stack's per-thread
// lifecycle. A node that is down is exactly the state in which the watch
// probes hardest, so the growth was fastest when the user was already worst
// off; a multi-day run against a flaky node reached the 300 MB class of
// growth. Pooling pins the per-thread cost to once per process.
QThreadPool* ProxyHealthWatchdog::watchPool()
{
    if (watchPool_ == nullptr) {
        watchPool_ = new QThreadPool();
        watchPool_->setMaxThreadCount(1);
        // Never expire: an expired thread is destroyed on the next run, which
        // recreates the create/destroy cycle this pool exists to avoid. The
        // watch and the direct recheck queue onto the same thread by design --
        // neither is allowed to overlap itself, and a recheck queued behind one
        // availability probe is a delay the retraction cadence tolerates.
        watchPool_->setExpiryTimeout(-1);
    }
    return watchPool_;
}

void ProxyHealthWatchdog::releaseWatchPool()
{
    if (watchPool_ == nullptr) {
        return;
    }
    watchPool_->clear();
    if (watchPool_->waitForDone(kPoolDrainTimeoutMs)) {
        delete watchPool_;
        watchPool_ = nullptr;
        return;
    }
    // A probe is still running. Deleting the pool would block on it (its
    // destructor waits unbounded), so the pool is abandoned: its thread is let
    // expire, the object leaks until process exit, and the probe's answer is
    // dropped at the posting gate the destructor already closed. The same
    // trade the session's tracker makes when a worker ignores its
    // interruption budget.
    watchPool_->setExpiryTimeout(kPoolDrainTimeoutMs);
    watchPool_ = nullptr;
}

void ProxyHealthWatchdog::setAvailabilityCheck(AvailabilityCheck check)
{
    availabilityCheck_ = std::move(check);
}

void ProxyHealthWatchdog::setDirectConnectivityCheck(DirectConnectivityCheck check)
{
    directConnectivityCheck_ = std::move(check);
}

void ProxyHealthWatchdog::setIntervalMs(int intervalMs)
{
    intervalMs_ = intervalMs > 0 ? intervalMs : kDefaultIntervalMs;
}

void ProxyHealthWatchdog::arm()
{
    // A fresh activation supersedes whatever the previous attempt concluded: any warning that is
    // up describes a core that is no longer the one running. The policy is reset with it, so the
    // new watch has to earn its warning again from zero rather than inheriting a count.
    policy_.reset();
    ++generation_;
    watchInProgress_ = false;
    directRecheckInProgress_ = false;
    active_.store(true);
    scheduleWatch();
}

void ProxyHealthWatchdog::cancel()
{
    active_.store(false);
    if (watchTimer_ != nullptr) {
        watchTimer_->stop();
    }
    if (directRecheckTimer_ != nullptr) {
        directRecheckTimer_->stop();
    }
    watchInProgress_ = false;
    directRecheckInProgress_ = false;
    ++generation_;
    policy_.reset();
}

void ProxyHealthWatchdog::notifyWaivedOutboundWarningShown()
{
    waivedOutboundWarningShown_ = true;
    scheduleDirectRecheck();
}

void ProxyHealthWatchdog::notifyFreshActivation()
{
    // A fresh start owns the status bar again: whatever the previous session concluded about the
    // local network is replaced by this session's own gate.
    waivedOutboundWarningShown_ = false;
    directRecheckInProgress_ = false;
    ++generation_;
    if (directRecheckTimer_ != nullptr) {
        directRecheckTimer_->stop();
    }
}

void ProxyHealthWatchdog::scheduleWatch()
{
    if (isShuttingDown() || !active_.load() || !availabilityCheck_) {
        return;
    }
    if (watchTimer_ == nullptr) {
        watchTimer_ = new QTimer(this);
        watchTimer_->setSingleShot(true);
        QObject::connect(watchTimer_, &QTimer::timeout, this, [this]() { runWatch(); });
    }
    watchTimer_->start(intervalMs_);
}

Config ProxyHealthWatchdog::currentProbeConfig() const
{
    // The whole config rather than a `localPort + 1` computed here: resolving the HTTP inbound
    // is common/LocalInboundPorts' job, and the session used to guess it. The provider is
    // read on the GUI thread, before the worker is launched.
    if (sessionStrings_.probeConfig) {
        return sessionStrings_.probeConfig();
    }
    return {};
}

// --- Waived outbound warning retraction -------------------------------------
//
// The gate has one branch that comes up anyway: the node answered nothing *and* this machine
// cannot reach the probe hosts directly, which makes the node innocent and the local network
// the suspect. That branch raises a warning and lets the session run.
//
// Nothing used to retract it. The health watch only speaks for the node, and this sentence is
// about the machine, so a user who fixed their network (joined a different Wi-Fi, restored a
// VPN) kept reading "this machine cannot reach the probe hosts directly either" for the rest
// of the session and had to restart the proxy to be told the truth. This is the retraction:
// while that specific warning is up, the same unproxied probe runs again on the watch's
// cadence, and the warning is dropped the moment it answers.

void ProxyHealthWatchdog::scheduleDirectRecheck()
{
    if (!waivedOutboundWarningShown_ || isShuttingDown() || !active_.load()) {
        return;
    }
    if (directRecheckTimer_ == nullptr) {
        directRecheckTimer_ = new QTimer(this);
        directRecheckTimer_->setSingleShot(true);
        QObject::connect(directRecheckTimer_, &QTimer::timeout, this, [this]() { runDirectRecheck(); });
    }
    directRecheckTimer_->start(intervalMs_);
}

void ProxyHealthWatchdog::runWatch()
{
    if (isShuttingDown() || !active_.load() || watchInProgress_) {
        return;
    }

    // Copy the seam before leaving the main thread: the worker must not read a member of an object
    // it does not own, and the host may clear it at any time.
    const AvailabilityCheck check = availabilityCheck_;
    if (!check) {
        return;
    }

    const Config config = currentProbeConfig();

    watchInProgress_ = true;
    const quint64 generation = generation_;
    const std::weak_ptr<char> guard = sessionLifetimeGuard_;
    const std::shared_ptr<PostGate> gate = postGate_;
    // The pooled thread, not a fresh one per probe: see watchPool(). The
    // generation rides along so an answer from a previous activation is
    // dropped instead of being recorded against the node now running. The
    // gate is captured by value so the worker can post (or drop) its answer
    // without dereferencing a watchdog that may already be destroyed.
    watchPool()->start([this, gate, guard, check, config, generation]() {
        const OperationResult result = check(config);
        postProbeAnswer(gate, this, guard, [this, result, guard, generation]() {
            if (guard.expired()) {
                return;
            }
            finishWatch(result, generation);
        });
    });
}

void ProxyHealthWatchdog::finishWatch(const OperationResult& result, quint64 generation)
{
    if (generation != generation_) {
        // Answer from a previous activation: recording it would blame (or
        // clear) the node now running for a probe it never took. The
        // in-flight flag belongs to the current generation, so it is not
        // touched here either.
        return;
    }
    watchInProgress_ = false;
    if (isShuttingDown() || !active_.load()) {
        return;
    }

    // The probe's own message is the reason appended to the warning. It is already localized by the
    // service that produced it, so the warning stays one language.
    const ProxyHealthWatchPolicy::Decision decision =
        policy_.recordResult(result.success, result.message);

    switch (decision.action) {
    case ProxyHealthWatchPolicy::Action::Warn:
        emit warningChanged(decision.message);
        emit logMessage(decision.message);
        break;
    case ProxyHealthWatchPolicy::Action::Clear:
        // Clearing means the node answered again, so the warning the user is looking at is no
        // longer true. The sentence still goes to the log, because a warning that disappears
        // without a trace reads as a glitch.
        emit warningChanged(QString());
        emit logMessage(decision.message);
        break;
    case ProxyHealthWatchPolicy::Action::None:
        break;
    }

    scheduleWatch();
}

void ProxyHealthWatchdog::runDirectRecheck()
{
    if (!waivedOutboundWarningShown_ || isShuttingDown() || !active_.load()
        || directRecheckInProgress_) {
        return;
    }

    // Copy the seam before leaving the main thread, same rule as runWatch. The fallback is
    // the session's real probe: the watchdog has no dependencies of its own to reach it.
    const DirectConnectivityCheck check = directConnectivityCheck_;
    const DirectConnectivityCheck fallback = sessionStrings_.fallbackDirectProbe;
    const int timeoutMs = OutboundLivenessProbeService::LivenessProbeDirectTimeoutMs;

    directRecheckInProgress_ = true;
    const quint64 generation = generation_;
    const std::weak_ptr<char> guard = sessionLifetimeGuard_;
    const std::shared_ptr<PostGate> gate = postGate_;
    // The pooled thread, not a fresh one per probe: see watchPool(). The
    // generation rides along, same rule as runWatch().
    watchPool()->start([this, gate, guard, check, fallback, timeoutMs, generation]() {
        // Unproxied, and therefore independent of this object: the worker reads nothing but
        // the copied checks and the timeout, so a watchdog torn down mid-probe only loses
        // the answer.
        const bool directReachable = check ? check(timeoutMs) : fallback(timeoutMs);
        postProbeAnswer(gate, this, guard, [this, guard, directReachable, generation]() {
            if (guard.expired()) {
                return;
            }
            finishDirectRecheck(directReachable, generation);
        });
    });
}

void ProxyHealthWatchdog::finishDirectRecheck(bool directReachable, quint64 generation)
{
    if (generation != generation_) {
        return;
    }
    directRecheckInProgress_ = false;
    if (isShuttingDown() || !active_.load() || !waivedOutboundWarningShown_) {
        return;
    }

    if (!directReachable) {
        // Still no route without the core. The warning stays and the retraction keeps trying --
        // a local outage is exactly the case the user expects to be told about once and then left
        // alone until it ends.
        emit logMessage(sessionStrings_.recheckStillUnavailableSentence());
        scheduleDirectRecheck();
        return;
    }

    // The sentence is no longer true, so it goes. Logged because a warning that disappears without
    // a trace reads as a glitch.
    waivedOutboundWarningShown_ = false;
    emit warningChanged(QString());
    emit logMessage(sessionStrings_.recheckAvailableAgainSentence());
}
