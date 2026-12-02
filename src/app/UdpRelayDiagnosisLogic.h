#pragma once

#include <QString>

// The pure half of "does the UDP policy still keep the promise TUN was enabled for".
//
// TUN mode means "nothing of mine leaves unproxied". The UDP routing policy breaks that promise
// silently when it is `direct`: WebRTC hands the machine's real public address to any page that
// asks for it, and QUIC carries the plaintext SNI to the very host being proxied, both while the
// user believes everything goes through the node. The crash course is that the leak is invisible
// from inside the app -- so the app has to say something, and it has to say it only when there is
// something to say.
//
// This header decides when. The socket half (UdpRelayProbe) supplies "did a UDP datagram come
// back", the coordinator supplies "did we already tell them", and everything that follows from
// the config lives here, where a test can drive it without a core, a socket or a TUN adapter.
// Same discipline as AutoSwitchGroupLogic.h.

namespace UdpRelayDiagnosisLogic {

enum class Status {
    // Nothing is claimed: TUN is off, or the policy deliberately does not send UDP through the
    // proxy (`direct` leaks, `drop`/`unreachable`/`reply` refuse it). No probe, no message.
    NotChecked,
    // The policy asks for UDP to follow the rules and a STUN binding response came back.
    Relayed,
    // The policy asks for UDP to follow the rules and nothing came back. Either the node cannot
    // relay UDP or the path in between eats it; the visible cost is voice, games and QUIC.
    Unconfirmed,
};

struct Inputs {
    bool tunEnabled = false;
    // The configured udpRouting policy, verbatim.
    QString udpRouting;
    // Whether the probe ran and got an answer. Meaningless unless the policy relays UDP.
    bool probeAnswered = false;
};

// True only for "rule". `direct` is the leak this module exists to catch, and the other policies
// are a deliberate refusal -- neither wants a "your node cannot do UDP" message.
inline bool policyRelaysUdp(const QString& policy)
{
    return policy.trimmed().compare(QLatin1String("rule"), Qt::CaseInsensitive) == 0;
}

// The verdict is a status and nothing else: the wording the user reads is built by the
// coordinator, which is the layer that owns translations. A prose field here would be an
// untranslated string on the shortest path to the tray.
inline Status evaluate(const Inputs& inputs)
{
    if (!inputs.tunEnabled) {
        return Status::NotChecked;
    }
    if (!policyRelaysUdp(inputs.udpRouting)) {
        return Status::NotChecked;
    }
    if (!inputs.probeAnswered) {
        return Status::Unconfirmed;
    }
    return Status::Relayed;
}

} // namespace UdpRelayDiagnosisLogic
