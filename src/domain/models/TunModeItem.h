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
    QString udpRouting = QStringLiteral("direct");
    bool enableLegacyProtect = false;
    // Subnets kept out of the TUN adapter (sing-box `route_exclude_address`,
    // Mihomo `route-exclude-address`). Only applied with autoRoute on. Empty by
    // default on purpose: an excluded subnet also stops LAN DNS from being
    // hijacked and bypasses strict_route, so it is an explicit user choice.
    QStringList routeExcludeAddress;
};
