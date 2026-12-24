#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

struct Config;
struct TunModeItem;

namespace SingBoxTunCompatConfigFragments {

QJsonObject buildDns();
QJsonObject buildRoute(const Config& config);
QJsonObject buildDirectRoute(const Config& config);
QJsonArray buildOutbounds(const Config& config);
QJsonArray buildDirectOutbounds();
QJsonObject buildPrivateAddressDirectRule();
QJsonArray buildRejectRules();
void appendProcessRules(QJsonArray& rules);
void appendIcmpRouteRule(QJsonArray& rules, const TunModeItem& tun);
void appendUdpRouteRule(QJsonArray& rules, const TunModeItem& tun);
void appendSniffRules(QJsonArray& rules, const Config& config);
QStringList buildDnsProcessNames();
// The core processes, which must be exempt on every network: they dial the upstream nodes
// themselves, so one of their own UDP packets falling back into the tunnel would loop.
QStringList buildCoreProcessNames();
// The host application, which is exempt for TCP only. Its own update and subscription traffic
// must not go through the tunnel, but the network check sends a UDP probe from this same process:
// exempting UDP here would make that probe measure the direct path whatever the routing policy
// says, and report a leak that only the measurement has.
QStringList buildHostProcessNames();
QStringList buildDirectProcessNames();

} // namespace SingBoxTunCompatConfigFragments
