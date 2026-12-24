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
// (once per session, after the session is up) and how often to repeat the message (exactly once
// for the profile: every activation of a node that cannot relay UDP would repeat it, and one
// explanation is enough). A failure is a hint about the node, not a verdict on it -- the user's
// node may simply not relay UDP, which is exactly the case the message is for.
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
        // Whether the host has already shown the notice, and how to record that it has. The
        // prompt is global and one-shot, so the memory is one flag the host persists; a host
        // without one still gets a notice per session (the in-session fallback below).
        std::function<bool()> noticeAlreadyGiven;
        std::function<void()> markNoticeGiven;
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
    // Called when the session is gone: the next activation probes again. A node switch between
    // sessions is exactly when the answer can change, but the one-shot memory -- not this call --
    // is what decides whether a failure is still worth a notice.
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
