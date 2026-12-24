#pragma once

#include <QString>
#include <QStringList>

struct TunModeItem {
    bool enableTun = false;
    bool autoRoute = true;
    bool strictRoute = true;
    QString stack = QStringLiteral("system");
    int mtu = 9000;
    bool enableIPv6Address = false;
    QString icmpRouting = QStringLiteral("rule");
    // "rule", not "direct": enabling TUN is the user saying "nothing of mine leaves
    // unproxied", and a UDP rule pinned to direct silently breaks that promise -- WebRTC
    // hands the real public address to any page that asks for it, and QUIC carries the
    // plaintext SNI to the very host being proxied. Compatibility loss is visible and
    // fixable (the settings page warns, and UdpRelayDiagnosisCoordinator reports a node
    // that cannot relay UDP); an address leak is neither.
    QString udpRouting = QStringLiteral("rule");
    bool enableLegacyProtect = false;
    // Subnets kept out of the TUN adapter (sing-box `route_exclude_address`,
    // Mihomo `route-exclude-address`). Only applied with autoRoute on. Empty by
    // default on purpose: an excluded subnet also stops LAN DNS from being
    // hijacked and bypasses strict_route, so it is an explicit user choice.
    QStringList routeExcludeAddress;
};
