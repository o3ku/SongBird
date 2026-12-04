#pragma once

#include <QCoreApplication>
#include <QString>

#include "common/NetworkCheckParsing.h"
#include "common/NetworkCheckReport.h"

// Turns the three measured addresses plus the configuration they were measured under into a list
// of findings. Pure: no socket, no config file -- a test drives every branch by handing it a
// filled report, the same discipline as AutoSwitchGroupLogic.h.
//
// The rule this file exists to keep honest: a finding is only ever derived from two measured
// values disagreeing, never from "this looks suspicious". A check that speculates is worse than
// no check, because the user will act on it.
namespace NetworkCheckPolicy {

// The first three octets of an IPv4 dotted quad, or an empty string when `address` is not one.
// Enough to answer "is this the same /24 as that", which is the precision an ECS value and a
// residential address share.
inline QString ipv4Slash24(const QString& address)
{
    const QString trimmed = address.trimmed();
    const int firstDot = trimmed.indexOf(QLatin1Char('.'));
    if (firstDot <= 0) {
        return {};
    }
    int dots = 0;
    for (int index = 0; index < trimmed.size(); ++index) {
        const QChar character = trimmed.at(index);
        if (character == QLatin1Char('.')) {
            ++dots;
        } else if (!character.isDigit()) {
            return {};
        }
    }
    if (dots != 3) {
        return {};
    }
    return trimmed.left(trimmed.lastIndexOf(QLatin1Char('.')));
}

inline NetworkCheckFinding makeFinding(
    NetworkCheckSeverity severity,
    const QString& title,
    const QString& detail)
{
    NetworkCheckFinding finding;
    finding.severity = severity;
    finding.title = title;
    finding.detail = detail;
    return finding;
}

// Fills `report.findings` from the report's own evidence. Idempotent: clears first.
inline void evaluate(NetworkCheckReport& report)
{
    report.findings.clear();
    const QString policy = report.udpRouting.trimmed().toLower();
    const bool hasExit = !report.proxyExitIp.isEmpty();
    const bool hasDirect = !report.directIp.isEmpty();
    const bool hasUdp = !report.udpMappedIp.isEmpty();

    // --- 1. Is the baseline trustworthy at all? -------------------------------------------
    // "Direct" only means something when the host process is excluded from the tunnel or no
    // tunnel is running. When the two addresses agree, the check cannot tell "the process-name
    // rule did not match" from "nothing is proxied", and every conclusion below inherits that
    // ambiguity -- so it is said first, and said plainly.
    if (hasExit && hasDirect && report.proxyExitIp == report.directIp) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Warning,
            QCoreApplication::translate(
                "NetworkCheckPolicy", "The direct baseline equals the proxy exit; this check cannot judge anything"),
            QCoreApplication::translate(
                "NetworkCheckPolicy",
                "Either the host process is not excluded from the tunnel (the process-name rule did "
                "not match), or nothing is proxied at all. Read every result below as \"direct = proxy\".")));
    } else if (!hasDirect) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Unknown,
            QCoreApplication::translate("NetworkCheckPolicy", "The direct baseline is unavailable"),
            report.directError.isEmpty()
                ? QCoreApplication::translate("NetworkCheckPolicy", "The unproxied probe got no answer.")
                : QCoreApplication::translate("NetworkCheckPolicy", "The unproxied probe failed: %1")
                      .arg(report.directError)));
    }

    // --- 2. The proxy exit itself ---------------------------------------------------------
    if (!hasExit) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Unknown,
            QCoreApplication::translate("NetworkCheckPolicy", "The proxy exit is unavailable"),
            report.proxyExitError.isEmpty()
                ? QCoreApplication::translate("NetworkCheckPolicy", "The probe through the local inbound got no answer.")
                : QCoreApplication::translate("NetworkCheckPolicy", "The probe through the local inbound failed: %1")
                      .arg(report.proxyExitError)));
    }

    // --- 3. UDP: the channel that leaked in the incident this check was built for ----------
    if (policy == QLatin1String("rule")) {
        if (!hasUdp) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Notice,
                QCoreApplication::translate(
                    "NetworkCheckPolicy", "UDP did not answer: this node most likely cannot relay UDP"),
                report.udpError.isEmpty()
                    ? QCoreApplication::translate(
                          "NetworkCheckPolicy",
                          "Voice and video calls to servers outside China, games and QUIC will fail; "
                          "China-hosted UDP still goes direct.")
                    : QCoreApplication::translate("NetworkCheckPolicy", "The STUN probe failed: %1")
                          .arg(report.udpError)));
        } else if (hasDirect && report.udpMappedIp == report.directIp && report.directIp != report.proxyExitIp) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Warning,
                QCoreApplication::translate("NetworkCheckPolicy", "UDP leaves with the real public address"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "STUN saw %1 as the sender, the same as the direct baseline and not the proxy "
                    "exit %2. Browser WebRTC and QUIC can read that address.")
                    .arg(report.udpMappedIp, report.proxyExitIp)));
        } else if (hasExit && report.udpMappedIp == report.proxyExitIp) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Ok,
                QCoreApplication::translate("NetworkCheckPolicy", "UDP goes through the proxy too"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy", "STUN saw the proxy exit %1 (%2 ms via %3).")
                    .arg(report.udpMappedIp)
                    .arg(report.udpLatencyMs)
                    .arg(report.udpEndpoint)));
        } else if (!report.udpMappedCountryCode.isEmpty() && !report.proxyExitCountry.isEmpty()
                   && report.udpMappedCountryCode.compare(report.proxyExitCountry, Qt::CaseInsensitive) != 0) {
            // The decisive case: the answer came back claiming the sender sits in another country
            // than the node. That is not a "this node relays UDP from elsewhere" quirk -- a node in
            // one country does not answer from another one.
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Warning,
                QCoreApplication::translate("NetworkCheckPolicy", "UDP leaves from a different country than the proxy"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "STUN saw %1 (%2, %3), while the proxy exits in %4 (%5). The datagram did not "
                    "come back through the tunnel. Check the TUN UDP routing policy, and whether a "
                    "second uplink or a carrier-grade NAT can carry UDP out.")
                    .arg(report.udpMappedIp,
                         report.udpMappedCountry,
                         report.udpMappedIsp,
                         report.proxyExitCountry,
                         report.proxyExitIp)));
        } else if (!report.udpMappedCountryCode.isEmpty()) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Notice,
                QCoreApplication::translate("NetworkCheckPolicy", "The UDP exit is a third address inside the proxy's country"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "STUN saw %1 (%2, %3); the proxy exit is %4. A node that relays UDP from its own "
                    "address looks like this.")
                    .arg(report.udpMappedIp, report.udpMappedCountry, report.udpMappedIsp, report.proxyExitIp)));
        } else {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Notice,
                QCoreApplication::translate("NetworkCheckPolicy", "The UDP exit matches neither known address"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "STUN saw %1; the proxy exit is %2 and the direct baseline is %3. Two explanations: "
                    "the node relays UDP from a separate address, or the datagram left outside the "
                    "tunnel. Set the TUN UDP Routing to drop and run the check again -- an answer that "
                    "survives proves the second.")
                    .arg(report.udpMappedIp, report.proxyExitIp, report.directIp)));
        }
    } else if (policy == QLatin1String("direct")) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Warning,
            QCoreApplication::translate("NetworkCheckPolicy", "UDP routing is direct: UDP bypasses the proxy"),
            QCoreApplication::translate(
                "NetworkCheckPolicy",
                "Non-DNS UDP follows the direct rules, so WebRTC and QUIC use the real public "
                "address. Setting the TUN UDP Routing to rule closes this channel.")));
    } else if (!policy.isEmpty()) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Notice,
            QCoreApplication::translate(
                "NetworkCheckPolicy", "UDP routing is %1: non-DNS UDP is deliberately blocked")
                .arg(policy),
            QCoreApplication::translate(
                "NetworkCheckPolicy",
                "That is a valid privacy choice; the cost is that voice calls, games and QUIC fail.")));
    }

    // --- 4. TUN coverage -------------------------------------------------------------------
    if (!report.tunEnabled) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Warning,
            QCoreApplication::translate("NetworkCheckPolicy", "TUN is off: only programs that honour the system proxy are proxied"),
            QCoreApplication::translate(
                "NetworkCheckPolicy",
                "Browsers with their own proxy settings, UWP apps, games and almost all UDP traffic "
                "are not controlled.")));
    }
    if (report.tunEnabled && report.autoRoute && !report.strictRoute) {
        // strict_route is what installs the rules that keep traffic from escaping the tunnel; with
        // it off, a program that binds to an interface (or another user's traffic) can leave
        // directly, and nothing reports it.
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Notice,
            QCoreApplication::translate("NetworkCheckPolicy", "TUN strict route is off"),
            QCoreApplication::translate(
                "NetworkCheckPolicy",
                "Without it sing-box installs no rules that force traffic into the tunnel, so a "
                "program that binds to an interface can leave directly.")));
    }
    if (!report.globalIpv6Addresses.isEmpty()) {
        const QString addresses = report.globalIpv6Addresses.join(QStringLiteral(", "));
        if (report.tunEnabled && !report.tunIpv6Enabled) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Warning,
                QCoreApplication::translate("NetworkCheckPolicy", "This machine has global IPv6, but TUN only carries IPv4"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "Found %1. Without a TUN IPv6 address, IPv6 traffic bypasses the tunnel. Enable "
                    "IPv6 in the TUN settings, or disable IPv6 on this machine.")
                    .arg(addresses)));
        } else {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Notice,
                QCoreApplication::translate("NetworkCheckPolicy", "This machine has global IPv6: %1").arg(addresses),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "Make sure TUN carries IPv6 and covers the v6 routes: %1")
                    .arg(addresses)));
        }
    }

    // --- 5. DNS: what the resolver tells the authorities about us --------------------------
    if (!report.dnsEcs.isEmpty()) {
        const QString ecs = NetworkCheckParsing::ecsNetwork(report.dnsEcs);
        const QString ecsSlash24 = ipv4Slash24(ecs);
        const QString directSlash24 = ipv4Slash24(report.directIp);
        const QString exitSlash24 = ipv4Slash24(report.proxyExitIp);
        if (!ecsSlash24.isEmpty() && !directSlash24.isEmpty() && ecsSlash24 == directSlash24) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Warning,
                QCoreApplication::translate("NetworkCheckPolicy", "DNS tells authoritative servers the real subnet"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "The resolver advertises %1, the same /24 as the direct baseline; an authoritative "
                    "server for a foreign domain can infer the city from that.")
                    .arg(ecs)));
        } else if (!ecsSlash24.isEmpty() && !exitSlash24.isEmpty() && ecsSlash24 == exitSlash24) {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Ok,
                QCoreApplication::translate("NetworkCheckPolicy", "DNS advertises the proxy subnet"),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "The resolver advertises %1, the same /24 as the proxy exit; the local subnet stays hidden.")
                    .arg(ecs)));
        } else {
            report.findings.append(makeFinding(
                NetworkCheckSeverity::Notice,
                QCoreApplication::translate("NetworkCheckPolicy", "DNS advertises %1").arg(ecs),
                QCoreApplication::translate(
                    "NetworkCheckPolicy",
                    "That is neither the direct baseline's /24 nor the proxy exit's; usually a public "
                    "resolver's own transit network.")));
        }
    } else if (!report.dnsError.isEmpty()) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Unknown,
            QCoreApplication::translate("NetworkCheckPolicy", "The DNS declaration is unavailable"),
            report.dnsError));
    }

    // --- 6. Nothing was measured at all ----------------------------------------------------
    if (!report.hasAnyAddress() && report.findings.isEmpty()) {
        report.findings.append(makeFinding(
            NetworkCheckSeverity::Unknown,
            QCoreApplication::translate("NetworkCheckPolicy", "No address was measured"),
            QCoreApplication::translate(
                "NetworkCheckPolicy", "Every probe failed; that is not evidence of no leak.")));
    }
}

} // namespace NetworkCheckPolicy
