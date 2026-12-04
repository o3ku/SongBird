#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What the network check observed, and what it concluded. A pure value type so the dialog can
// render it without knowing how any of it was measured.
//
// The three addresses are the whole point: `proxyExitIp` is what the internet sees when traffic
// goes through the node, `directIp` is what it sees when it does not, and `udpMappedIp` is what a
// UDP datagram's sender looked like to the outside. A leak is one of those three being the wrong
// one of the other two -- never a guess about a fourth thing the program cannot see.

enum class NetworkCheckSeverity {
    Ok,
    Notice,
    Warning,
    // The measurement did not happen (no answer, node down). Distinct from Ok: silence is not
    // evidence of safety.
    Unknown,
};

struct NetworkCheckFinding {
    NetworkCheckSeverity severity = NetworkCheckSeverity::Unknown;
    QString title;
    QString detail;
};

struct NetworkCheckReport {
    // --- proxy side, measured through the core's location-probe inbound ---
    QString proxyExitIp;
    QString proxyExitCountry;   // Cloudflare trace `loc`, a country code
    QString proxyExitColo;      // Cloudflare trace `colo`, e.g. EWR
    QString proxyExitError;

    // --- direct side: no proxy set anywhere, so this is the machine's own public address ---
    QString directIp;
    QString directError;

    // --- UDP side: a STUN binding request sent from this machine ---
    QString udpMappedIp;
    // Whose address that is, when it matches neither of the two above. A third address means
    // nothing on its own -- a node with its own UDP relay looks exactly like a leak -- so the
    // country is what separates "the node relays UDP from elsewhere" from "this datagram left
    // outside the tunnel".
    QString udpMappedCountryCode;
    QString udpMappedCountry;
    QString udpMappedIsp;
    QString udpEndpoint;
    int udpLatencyMs = 0;
    QString udpError;

    // --- DNS side: what the resolver tells authoritative servers about us ---
    QString dnsEcs;        // "202.78.172.0/24/24", the network the resolver advertises
    QString dnsResolvedIp; // the resolver's own egress address, as the authority saw it
    QString dnsError;

    // --- configuration the findings are judged against ---
    bool tunEnabled = false;
    bool tunIpv6Enabled = false;
    bool autoRoute = false;
    bool strictRoute = false;
    bool systemProxyConfigured = false;
    QString udpRouting;
    QStringList globalIpv6Addresses;

    QList<NetworkCheckFinding> findings;

    bool hasAnyAddress() const
    {
        return !proxyExitIp.isEmpty() || !directIp.isEmpty() || !udpMappedIp.isEmpty();
    }
};
