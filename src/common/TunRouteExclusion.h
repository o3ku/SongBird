#pragma once

#include <QHostAddress>
#include <QPair>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

// Pure helpers for the TUN route exclusion list (sing-box `route_exclude_address`,
// Mihomo `route-exclude-address`). The list keeps whole subnets out of the TUN
// adapter at the kernel routing table, so only CIDR notation with an explicit
// prefix length is accepted: a bare address or a dotted netmask is rejected
// rather than guessed at.
namespace TunRouteExclusion {

// Canonical "network/prefix" form of one CIDR entry, or an empty string when the
// entry is not a valid IPv4/IPv6 CIDR. Host bits are cleared, so
// "192.168.1.7/24" becomes "192.168.1.0/24".
inline QString canonicalCidr(const QString& entry)
{
    const QString trimmed = entry.trimmed();
    const int slash = trimmed.indexOf(QLatin1Char('/'));
    if (slash <= 0 || slash == trimmed.size() - 1) {
        return {};
    }

    static const QRegularExpression prefixPattern(QStringLiteral("^[0-9]{1,3}$"));
    const QString prefixText = trimmed.mid(slash + 1);
    if (!prefixPattern.match(prefixText).hasMatch()) {
        return {};
    }

    const QPair<QHostAddress, int> subnet = QHostAddress::parseSubnet(trimmed);
    if (subnet.first.isNull() || subnet.second < 0) {
        return {};
    }

    const QAbstractSocket::NetworkLayerProtocol protocol = subnet.first.protocol();
    const int maxPrefix = protocol == QAbstractSocket::IPv6Protocol ? 128 : 32;
    if (protocol != QAbstractSocket::IPv4Protocol && protocol != QAbstractSocket::IPv6Protocol) {
        return {};
    }
    if (subnet.second > maxPrefix || prefixText.toInt() != subnet.second) {
        return {};
    }

    return QStringLiteral("%1/%2").arg(subnet.first.toString()).arg(subnet.second);
}

inline bool isValidCidr(const QString& entry)
{
    return !canonicalCidr(entry).isEmpty();
}

// The list as it is persisted and handed to a core: canonical entries only,
// invalid and blank entries dropped, duplicates removed, order kept.
inline QStringList normalizedCidrList(const QStringList& entries)
{
    QStringList normalized;
    for (const QString& entry : entries) {
        const QString canonical = canonicalCidr(entry);
        if (!canonical.isEmpty() && !normalized.contains(canonical)) {
            normalized.append(canonical);
        }
    }
    return normalized;
}

// Splits free text (one entry per line; commas, semicolons and spaces also
// separate) into raw entries. Blank pieces are dropped; validity is not checked.
inline QStringList splitEntries(const QString& text)
{
    static const QRegularExpression separators(QStringLiteral("[\\s,;]+"));
    return text.split(separators, Qt::SkipEmptyParts);
}

// Entries of `text` that are not valid CIDRs, as typed, for an inline warning.
inline QStringList invalidEntries(const QString& text)
{
    QStringList invalid;
    for (const QString& entry : splitEntries(text)) {
        if (!isValidCidr(entry) && !invalid.contains(entry)) {
            invalid.append(entry);
        }
    }
    return invalid;
}

} // namespace TunRouteExclusion
