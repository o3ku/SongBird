#pragma once

#include <functional>

#include <QList>
#include <QObject>
#include <QString>

#include "app/UdpRelayDiagnosisLogic.h"
#include "app/UdpRelayProbe.h"

// Runs the UDP relay diagnosis once per activation, and says something exactly once when it fails.
//
// The probe answers "did a UDP datagram come back"; UdpRelayDiagnosisLogic decides whether that
// answer is worth a message. This class owns only the two things neither of them can: when to ask
// (once per session, after the session is up) and how often to repeat the message (never, for a
// given session). A failure is a hint about the node, not a verdict on it -- the user's node may
// simply not relay UDP, which is exactly the case the message is for.
//
// It never changes a setting. Auto-falling back to `direct` would trade a visible failure for an
// invisible leak, which is the trade this whole feature exists to refuse.
class UdpRelayDiagnosisCoordinator final : public QObject
{
    Q_OBJECT

public:
    struct Dependencies {
        // Read at check time, not at startup: a policy the user just changed in settings is the
        // one that must be judged.
        std::function<bool()> tunEnabled;
        std::function<QString()> udpRouting;
        // The one-time user-visible notice. Empty in a host with no UI; the diagnosis then only
        // reaches the log.
        std::function<void(const QString& title, const QString& message)> notify;
        std::function<void(const QString& message, bool warning)> log;
    };

    explicit UdpRelayDiagnosisCoordinator(Dependencies deps, QObject* parent = nullptr);

    // Test seams, meaningful only before the first probe: production keeps
    // UdpRelayProbe::defaultEndpoints() and UdpRelayProbe::kEndpointTimeoutMs, and a test that
    // cannot shorten the deadline cannot assert on the silent branch without spending the real
    // three seconds per endpoint doing it.
    void setProbeEndpoints(QList<UdpRelayProbe::Endpoint> endpoints);
    void setProbeTimeoutMs(int ms);

    // Called by the host when a session came up. Starts the probe at most once per session.
    void noteSessionActivated();
    // Called when the session is gone: the next activation probes again, and a message is allowed
    // again -- a node switch between sessions is exactly when the answer can change.
    void noteSessionStopped();

    // The probe this coordinator drives, or null before the first activation. Exposed so a test
    // can wait on the signal instead of polling a private member.
    UdpRelayProbe* probe() const { return probe_; }

private:
    void runProbe();
    void reportResult(const UdpRelayProbe::Result& result);

    Dependencies deps_;
    // Built on first use, so setProbeEndpoints() can be called before anything runs.
    QList<UdpRelayProbe::Endpoint> endpoints_ = UdpRelayProbe::defaultEndpoints();
    int probeTimeoutMs_ = UdpRelayProbe::kEndpointTimeoutMs;
    UdpRelayProbe* probe_ = nullptr;
    bool probedThisSession_ = false;
    bool notifiedThisSession_ = false;
};
