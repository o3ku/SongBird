#pragma once

#include <QString>
#include <QStringList>

#include "common/NetworkCheckReport.h"

// The copyable form of a network check. Deliberately untranslated, the same way StartupBanner's
// identification lines are: every slot is an address, a country code or a port, there is no prose
// for a translator to move, and a reordered or localised line would break the one thing this text
// is for -- being pasted into a report and read back by whoever is diagnosing it.
namespace NetworkCheckText {

inline QString severityMarker(NetworkCheckSeverity severity)
{
    switch (severity) {
    case NetworkCheckSeverity::Ok:
        return QStringLiteral("[OK]");
    case NetworkCheckSeverity::Notice:
        return QStringLiteral("[N]");
    case NetworkCheckSeverity::Warning:
        return QStringLiteral("[W]");
    case NetworkCheckSeverity::Unknown:
        break;
    }
    return QStringLiteral("[?]");
}

inline QString addressOrDash(const QString& value)
{
    return value.trimmed().isEmpty() ? QStringLiteral("-") : value.trimmed();
}

inline QString buildPlainTextReport(const NetworkCheckReport& report)
{
    QStringList lines;
    lines.append(QStringLiteral("proxy exit     : %1").arg(addressOrDash(report.proxyExitIp)));
    if (!report.proxyExitCountry.isEmpty() || !report.proxyExitColo.isEmpty()) {
        lines.append(QStringLiteral("proxy edge     : %1 / %2")
                         .arg(addressOrDash(report.proxyExitCountry), addressOrDash(report.proxyExitColo)));
    }
    if (!report.proxyExitError.isEmpty()) {
        lines.append(QStringLiteral("proxy error    : %1").arg(report.proxyExitError));
    }
    lines.append(QStringLiteral("direct baseline: %1").arg(addressOrDash(report.directIp)));
    if (!report.directError.isEmpty()) {
        lines.append(QStringLiteral("direct error   : %1").arg(report.directError));
    }
    lines.append(QStringLiteral("udp exit       : %1").arg(addressOrDash(report.udpMappedIp)));
    if (!report.udpMappedCountryCode.isEmpty()) {
        lines.append(QStringLiteral("udp exit org   : %1 / %2")
                         .arg(addressOrDash(report.udpMappedCountry), addressOrDash(report.udpMappedIsp)));
    }
    if (!report.udpEndpoint.isEmpty()) {
        lines.append(QStringLiteral("udp stun       : %1, %2 ms").arg(report.udpEndpoint).arg(report.udpLatencyMs));
        // Said out loud because it decides how to read the line above: the probe leaves from this
        // program's own socket, and the host process is exempt from the tunnel on TCP only -- so
        // the address really is what any other program's UDP would leave as.
        lines.append(QStringLiteral("udp probe      : this program's socket (host process is TCP-only "
                                    "in the tunnel exclusion)"));
    }
    if (!report.udpError.isEmpty()) {
        lines.append(QStringLiteral("udp error      : %1").arg(report.udpError));
    }
    lines.append(QStringLiteral("dns ecs        : %1").arg(addressOrDash(report.dnsEcs)));
    if (!report.dnsResolvedIp.isEmpty()) {
        lines.append(QStringLiteral("dns resolver   : %1").arg(report.dnsResolvedIp));
    }
    if (!report.dnsError.isEmpty()) {
        lines.append(QStringLiteral("dns error      : %1").arg(report.dnsError));
    }
    lines.append(QStringLiteral("tun            : %1 (auto_route %2, strict_route %3, ipv6 %4)")
                     .arg(report.tunEnabled ? QStringLiteral("on") : QStringLiteral("off"),
                          report.autoRoute ? QStringLiteral("on") : QStringLiteral("off"),
                          report.strictRoute ? QStringLiteral("on") : QStringLiteral("off"),
                          report.tunIpv6Enabled ? QStringLiteral("on") : QStringLiteral("off")));
    lines.append(QStringLiteral("udp routing    : %1").arg(addressOrDash(report.udpRouting)));
    lines.append(QStringLiteral("system proxy   : %1")
                     .arg(report.systemProxyConfigured ? QStringLiteral("applied") : QStringLiteral("none")));
    lines.append(QStringLiteral("global ipv6    : %1").arg(
        report.globalIpv6Addresses.isEmpty() ? QStringLiteral("none")
                                             : report.globalIpv6Addresses.join(QStringLiteral(", "))));
    if (!report.findings.isEmpty()) {
        lines.append(QString());
        for (const NetworkCheckFinding& finding : report.findings) {
            lines.append(QStringLiteral("%1 %2").arg(severityMarker(finding.severity), finding.title));
            if (!finding.detail.isEmpty()) {
                lines.append(QStringLiteral("     %1").arg(finding.detail));
            }
        }
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace NetworkCheckText
