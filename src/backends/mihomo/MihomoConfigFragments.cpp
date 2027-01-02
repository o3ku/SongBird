#include "backends/mihomo/MihomoConfigFragments.h"

#include <optional>

#include <QJsonArray>
#include <QSet>

#include "backends/singbox/SingBoxOutboundConfigSupport.h"
#include "common/LocalInboundPorts.h"
#include "common/RoutingValuePattern.h"
#include "common/TunRouteExclusion.h"
#include "runtime/ProtocolConfigMapper.h"
#include "runtime/ProxyGroupTags.h"
#include "runtime/RoutingConfigFragments.h"
#include "runtime/TunAdapterNames.h"

namespace OutboundSupport = SingBoxOutboundConfigSupport;

namespace {

const QString kProxyGroupName = QStringLiteral("proxy");
const QString kPrimaryProxyName = QStringLiteral("server");
const QString kMihomoProcessName = QStringLiteral("mihomo.exe");
// Written when the user turns logging on, inside the core's home directory
// (the `-d` argument), so it is per instance with the home. mihomo has no
// TUN sidecar, so unlike sing-box there is only one process that can open it.
const QString kDefaultLogFileName = QStringLiteral("mihomo.log");

QString normalizedLogLevel(const QString& level)
{
    const QString normalized = level.trimmed().toLower();
    if (normalized.isEmpty() || normalized == QStringLiteral("warn")) {
        return QStringLiteral("warning");
    }
    return normalized;
}

int httpPort(const Config& config)
{
    return LocalInboundPorts::httpPort(config);
}

int locationProbePort(const Config& config)
{
    return LocalInboundPorts::locationProbePort(config);
}

QString clashPolicyName(const QString& outboundTag, const QString& groupName)
{
    if (outboundTag.compare(QStringLiteral("direct"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("DIRECT");
    }
    if (outboundTag.compare(QStringLiteral("block"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("REJECT");
    }
    return groupName;
}

void appendStringArray(QJsonArray& target, const QStringList& values)
{
    for (const QString& value : values) {
        const QString trimmed = value.trimmed();
        if (!trimmed.isEmpty()) {
            target.append(trimmed);
        }
    }
}

QString normalizeClashType(ConfigType type)
{
    switch (type) {
    case ConfigType::VMess:
        return QStringLiteral("vmess");
    case ConfigType::VLESS:
        return QStringLiteral("vless");
    case ConfigType::Trojan:
        return QStringLiteral("trojan");
    case ConfigType::Shadowsocks:
        return QStringLiteral("ss");
    case ConfigType::Socks:
        return QStringLiteral("socks5");
    case ConfigType::HTTP:
        return QStringLiteral("http");
    case ConfigType::Hysteria2:
        return QStringLiteral("hysteria2");
    case ConfigType::Custom:
    case ConfigType::TUIC:
    case ConfigType::WireGuard:
    case ConfigType::AnyTLS:
    case ConfigType::Naive:
    case ConfigType::Unknown:
    default:
        return {};
    }
}

void insertTlsOptions(QJsonObject& proxy, const Config& config, const VmessItem& server)
{
    const QString transportSecurity = server.streamSecurity.trimmed();
    if (transportSecurity.isEmpty()
        || (transportSecurity.compare(QStringLiteral("tls"), Qt::CaseInsensitive) != 0
            && transportSecurity.compare(QStringLiteral("xtls"), Qt::CaseInsensitive) != 0
            && !ProtocolConfigMapper::isRealityTransport(transportSecurity))) {
        return;
    }

    proxy.insert(QStringLiteral("tls"), true);
    proxy.insert(
        QStringLiteral("skip-cert-verify"),
        ProtocolConfigMapper::resolveAllowInsecure(server.allowInsecure, config.dns().defaultAllowInsecure));

    const QString serverName = ProtocolConfigMapper::resolveServerName(server).trimmed();
    if (!serverName.isEmpty()) {
        proxy.insert(QStringLiteral("servername"), serverName);
        if (server.configType == ConfigType::Trojan || server.configType == ConfigType::Hysteria2) {
            proxy.insert(QStringLiteral("sni"), serverName);
        }
    }

    const QString fingerprint = ProtocolConfigMapper::isRealityTransport(transportSecurity)
        ? ProtocolConfigMapper::resolveRealityFingerprint(config, server)
        : ProtocolConfigMapper::resolveFingerprint(config, server);
    if (!fingerprint.isEmpty()) {
        proxy.insert(QStringLiteral("client-fingerprint"), fingerprint);
    }

    if (!server.alpn.isEmpty()) {
        QJsonArray alpn;
        appendStringArray(alpn, server.alpn);
        if (!alpn.isEmpty()) {
            proxy.insert(QStringLiteral("alpn"), alpn);
        }
    }

    if (ProtocolConfigMapper::isRealityTransport(transportSecurity)) {
        QJsonObject reality;
        reality.insert(QStringLiteral("public-key"), server.publicKey.trimmed());
        reality.insert(QStringLiteral("short-id"), server.shortId.trimmed());
        proxy.insert(QStringLiteral("reality-opts"), reality);
        proxy.insert(QStringLiteral("skip-cert-verify"), false);
    }
}

void insertTransportOptions(QJsonObject& proxy, const VmessItem& server)
{
    const QString network = server.network.trimmed().isEmpty()
        ? QStringLiteral("tcp")
        : server.network.trimmed().toLower();
    if (network == QStringLiteral("tcp")) {
        return;
    }

    if (network == QStringLiteral("ws")) {
        proxy.insert(QStringLiteral("network"), QStringLiteral("ws"));
        QJsonObject wsOptions;
        if (!server.path.trimmed().isEmpty()) {
            wsOptions.insert(QStringLiteral("path"), server.path.trimmed());
        }
        const QStringList hosts = OutboundSupport::splitCsv(server.requestHost);
        if (!hosts.isEmpty()) {
            QJsonObject headers;
            headers.insert(QStringLiteral("Host"), hosts.constFirst());
            wsOptions.insert(QStringLiteral("headers"), headers);
        }
        if (!wsOptions.isEmpty()) {
            proxy.insert(QStringLiteral("ws-opts"), wsOptions);
        }
        return;
    }

    if (network == QStringLiteral("grpc")) {
        proxy.insert(QStringLiteral("network"), QStringLiteral("grpc"));
        if (!server.path.trimmed().isEmpty()) {
            QJsonObject grpcOptions;
            grpcOptions.insert(QStringLiteral("grpc-service-name"), server.path.trimmed());
            proxy.insert(QStringLiteral("grpc-opts"), grpcOptions);
        }
        return;
    }

    if (network == QStringLiteral("h2")) {
        proxy.insert(QStringLiteral("network"), QStringLiteral("h2"));
        QJsonObject h2Options;
        const QString path = OutboundSupport::resolvePrimaryPath(server.path);
        if (!path.isEmpty()) {
            h2Options.insert(QStringLiteral("path"), path);
        }
        const QStringList hosts = OutboundSupport::splitCsv(server.requestHost);
        if (!hosts.isEmpty()) {
            QJsonArray hostArray;
            appendStringArray(hostArray, hosts);
            h2Options.insert(QStringLiteral("host"), hostArray);
        }
        if (!h2Options.isEmpty()) {
            proxy.insert(QStringLiteral("h2-opts"), h2Options);
        }
    }
}

QStringList dnsServers(const Config& config)
{
    QStringList servers;
    servers.append(OutboundSupport::splitCsv(config.dns().remoteDns));
    servers.append(OutboundSupport::splitCsv(config.dns().directDns));
    servers.append(OutboundSupport::splitCsv(config.dns().bootstrapDns));
    if (servers.isEmpty()) {
        servers.append(QStringLiteral("1.1.1.1"));
    }
    servers.removeDuplicates();
    return servers;
}

QJsonObject buildDns(const Config& config)
{
    QJsonObject dns;
    dns.insert(QStringLiteral("enable"), true);
    dns.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1:0"));

    QJsonArray nameservers;
    appendStringArray(nameservers, dnsServers(config));
    dns.insert(QStringLiteral("nameserver"), nameservers);

    if (config.dns().fakeIp) {
        dns.insert(QStringLiteral("enhanced-mode"), QStringLiteral("fake-ip"));
    }
    return dns;
}

QJsonObject buildTun(const Config& config)
{
    const TunModeItem& tun = config.tun().tunModeItem;
    QJsonObject tunConfig;
    tunConfig.insert(QStringLiteral("enable"), true);
    tunConfig.insert(QStringLiteral("device"), songbirdTunAdapterName());
    tunConfig.insert(QStringLiteral("stack"), tun.stack.trimmed().isEmpty() ? QStringLiteral("system") : tun.stack.trimmed());
    tunConfig.insert(QStringLiteral("auto-route"), tun.autoRoute);
    tunConfig.insert(QStringLiteral("strict-route"), tun.strictRoute);
    tunConfig.insert(QStringLiteral("mtu"), tun.mtu > 0 ? tun.mtu : 9000);
    tunConfig.insert(QStringLiteral("dns-hijack"), QJsonArray{QStringLiteral("any:53")});
    // Same meaning as sing-box's route_exclude_address; only applied with auto-route.
    const QStringList excluded = TunRouteExclusion::normalizedCidrList(tun.routeExcludeAddress);
    if (tun.autoRoute && !excluded.isEmpty()) {
        tunConfig.insert(QStringLiteral("route-exclude-address"), QJsonArray::fromStringList(excluded));
    }
    return tunConfig;
}

QJsonObject buildProxyGroup()
{
    QJsonObject group;
    group.insert(QStringLiteral("name"), kProxyGroupName);
    group.insert(QStringLiteral("type"), QStringLiteral("select"));
    group.insert(QStringLiteral("proxies"), QJsonArray{kPrimaryProxyName});
    return group;
}

QJsonObject buildUrlTestGroup(const GroupPlan& plan, const QJsonArray& memberNames)
{
    QJsonObject group;
    group.insert(QStringLiteral("name"), plan.resolvedGroupName());
    group.insert(QStringLiteral("type"), QStringLiteral("url-test"));
    group.insert(QStringLiteral("proxies"), memberNames);
    group.insert(QStringLiteral("url"), plan.resolvedProbeUrl());
    group.insert(QStringLiteral("interval"), plan.resolvedIntervalSeconds());
    group.insert(QStringLiteral("tolerance"), plan.resolvedToleranceMs());
    // Probe only while the group is in use, not around the clock.
    group.insert(QStringLiteral("lazy"), true);
    return group;
}

void appendDomainRule(QJsonArray& rules, const QString& value, const QString& policy)
{
    const RoutingValuePattern::DomainValue parsed = RoutingValuePattern::parseDomain(value);
    if (parsed.value.isEmpty()) {
        return;
    }

    switch (parsed.kind) {
    case RoutingValuePattern::DomainKind::Geosite:
        rules.append(QStringLiteral("GEOSITE,%1,%2").arg(parsed.value, policy));
        return;
    case RoutingValuePattern::DomainKind::Exact:
        // "full:example.com" matches that host and nothing else.
        rules.append(QStringLiteral("DOMAIN,%1,%2").arg(parsed.value, policy));
        return;
    case RoutingValuePattern::DomainKind::Suffix:
        // "domain:" means "this host and every subdomain of it", which is DOMAIN-SUFFIX.
        // This used to map to DOMAIN (an exact match), so the same rule meant one thing here
        // and another thing on sing-box.
        rules.append(QStringLiteral("DOMAIN-SUFFIX,%1,%2").arg(parsed.value, policy));
        return;
    case RoutingValuePattern::DomainKind::Regex:
        rules.append(QStringLiteral("DOMAIN-REGEX,%1,%2").arg(parsed.value, policy));
        return;
    case RoutingValuePattern::DomainKind::Keyword:
    case RoutingValuePattern::DomainKind::Bare:
        // A bare value matches any part of the host, which is what "keyword:" asks for too.
        rules.append(QStringLiteral("DOMAIN-KEYWORD,%1,%2").arg(parsed.value, policy));
        return;
    case RoutingValuePattern::DomainKind::Dotless:
        // xray-only modifier with no mihomo equivalent; the closest mihomo has is a keyword
        // match. Approximated rather than dropped, and reported by the routing settings page.
        rules.append(QStringLiteral("DOMAIN-KEYWORD,%1,%2").arg(parsed.value, policy));
        return;
    case RoutingValuePattern::DomainKind::Ext:
        // A rule set loaded from a file. mihomo cannot resolve one here, and the keyword rule
        // this used to fall through to matched the literal text "ext:..." and so never
        // matched anything. Emitting nothing keeps the generated rules honest.
        return;
    }
}

void appendIpRule(QJsonArray& rules, const QString& value, const QString& policy)
{
    const RoutingValuePattern::IpValue parsed = RoutingValuePattern::parseIp(value);
    if (parsed.value.isEmpty()) {
        return;
    }

    switch (parsed.kind) {
    case RoutingValuePattern::IpKind::GeoIp:
        rules.append(QStringLiteral("GEOIP,%1,%2").arg(parsed.value.toUpper(), policy));
        return;
    case RoutingValuePattern::IpKind::Ext:
        return;
    case RoutingValuePattern::IpKind::Address:
        break;
    }

    const QString ruleType = parsed.value.contains(QChar(':')) ? QStringLiteral("IP-CIDR6") : QStringLiteral("IP-CIDR");
    rules.append(QStringLiteral("%1,%2,%3,no-resolve").arg(ruleType, parsed.value, policy));
}

void appendProcessRule(QJsonArray& rules, const QString& value, const QString& policy)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    // "self/" and "xray/" name the core's own process rather than a path. mihomo is
    // the core in this backend, so both map to its canonical executable -- the same
    // convention the sing-box backend uses when it maps them to "sing-box.exe".
    if (trimmed.compare(QStringLiteral("self/"), Qt::CaseInsensitive) == 0
        || trimmed.compare(QStringLiteral("xray/"), Qt::CaseInsensitive) == 0) {
        rules.append(QStringLiteral("PROCESS-NAME,%1,%2").arg(kMihomoProcessName, policy));
        return;
    }

    // Anything containing a separator is a path, and mihomo matches those with
    // PROCESS-PATH. Dropping them (the previous behaviour) silently disabled the
    // rule while sing-box and Xray both honoured it.
    if (trimmed.contains(QChar('/')) || trimmed.contains(QChar('\\'))) {
        QString normalizedPath = trimmed;
        normalizedPath.replace(QChar('/'), QChar('\\'));
        rules.append(QStringLiteral("PROCESS-PATH,%1,%2").arg(normalizedPath, policy));
        return;
    }

    rules.append(QStringLiteral("PROCESS-NAME,%1,%2").arg(trimmed, policy));
}

void appendRoutingRules(QJsonArray& rules, const Config& config, const QString& groupName)
{
    const std::optional<RoutingItem> selectedRouting = RoutingConfigFragments::resolveSelectedRouting(config);
    const RoutingItem* selectedRoutingPtr = selectedRouting.has_value() ? &*selectedRouting : nullptr;
    const QList<RoutingRule> effectiveRules = RoutingConfigFragments::effectiveRoutingRules(config, selectedRoutingPtr);

    for (const RoutingRule& rule : effectiveRules) {
        const QString policy = clashPolicyName(rule.outboundTag, groupName);
        for (const QString& domain : rule.domain) {
            appendDomainRule(rules, domain, policy);
        }
        for (const QString& ip : rule.ip) {
            appendIpRule(rules, ip, policy);
        }
        for (const QString& process : rule.process) {
            appendProcessRule(rules, process, policy);
        }
        for (const QString& port : OutboundSupport::splitCsv(rule.port)) {
            rules.append(QStringLiteral("DST-PORT,%1,%2").arg(port, policy));
        }
    }

    rules.append(QStringLiteral("MATCH,%1").arg(groupName));
}

} // namespace

namespace MihomoConfigFragments {

QJsonObject buildBaseClientRoot(const Config& config);
void appendRules(QJsonObject& root, const Config& config, const QString& groupName);

QJsonObject buildClientRoot(const Config& config, const VmessItem& server)
{
    const QJsonObject primaryProxy = buildPrimaryProxy(config, server, kPrimaryProxyName);
    if (primaryProxy.isEmpty()) {
        // No proxy could be produced for this protocol; emitting only the group would
        // leave the rules pointing at a proxy that does not exist.
        return {};
    }
    QJsonObject root = buildBaseClientRoot(config);
    root.insert(QStringLiteral("proxies"), QJsonArray{primaryProxy});
    root.insert(QStringLiteral("proxy-groups"), QJsonArray{buildProxyGroup()});
    appendRules(root, config, kProxyGroupName);
    return root;
}

QJsonObject buildClientRoot(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan)
{
    if (!groupPlan.has_value() || !groupPlan->isValid()) {
        return buildClientRoot(config, server);
    }
    const GroupPlan& plan = groupPlan.value();
    // DIRECT and REJECT are mihomo's built-in policies: a member proxy
    // rendered under either name collides with the built-in, so seed
    // them as used and let groupPlanUniqueNodeName suffix such nodes.
    QSet<QString> usedNames{
        plan.resolvedGroupName(),
        QStringLiteral("DIRECT"),
        QStringLiteral("REJECT")};
    QJsonArray proxies;
    QJsonArray memberNames;
    int position = 0;
    for (const VmessItem& node : plan.nodes) {
        ++position;
        if (normalizeClashType(node.configType).isEmpty()) {
            continue;
        }
        const QString name = groupPlanUniqueNodeName(node, usedNames, position);
        const QJsonObject memberProxy = buildPrimaryProxy(config, node, name);
        if (memberProxy.isEmpty()) {
            continue;
        }
        proxies.append(memberProxy);
        memberNames.append(name);
    }
    if (memberNames.size() < 2) {
        // Fewer than two usable members: exactly the fixed-mode root.
        return buildClientRoot(config, server);
    }
    QJsonObject root = buildBaseClientRoot(config);
    root.insert(QStringLiteral("proxies"), proxies);
    root.insert(
        QStringLiteral("proxy-groups"),
        QJsonArray{buildUrlTestGroup(plan, memberNames)});
    appendRules(root, config, plan.resolvedGroupName());
    return root;
}

QJsonObject buildClientGroupRoot(const Config& config, const QList<VmessItem>& members)
{
    if (members.isEmpty()) {
        return {};
    }

    // The url-test group takes over the "proxy" group name the rules already reference; every
    // member becomes its own named proxy. url/interval/tolerance stay unset so mihomo's
    // defaults apply (generate_204 / 300s / none), matching sing-box's group behavior. A
    // member with no proxy implementation is skipped with its name, so the group never
    // names a member that has no proxy.
    QJsonArray proxies;
    QJsonArray memberNames;
    for (int i = 0; i < members.size(); ++i) {
        const QString memberName = proxyGroupMemberTag(i + 1);
        const QJsonObject memberProxy = buildPrimaryProxy(config, members.at(i), memberName);
        if (memberProxy.isEmpty()) {
            continue;
        }
        memberNames.append(memberName);
        proxies.append(memberProxy);
    }
    if (proxies.isEmpty()) {
        return {};
    }

    QJsonObject group;
    group.insert(QStringLiteral("name"), kProxyGroupName);
    group.insert(QStringLiteral("type"), QStringLiteral("url-test"));
    group.insert(QStringLiteral("proxies"), memberNames);

    QJsonObject root = buildBaseClientRoot(config);
    root.insert(QStringLiteral("proxies"), proxies);
    root.insert(QStringLiteral("proxy-groups"), QJsonArray{group});
    appendRules(root, config, kProxyGroupName);
    return root;
}

QJsonObject buildBaseClientRoot(const Config& config)
{
    QJsonObject root;
    root.insert(QStringLiteral("log-level"), normalizedLogLevel(config.logLevel));
    // logEnabled means the same thing here as it does for Xray: also write the log to a file.
    // mihomo keeps logging to stdout when log-file is absent, so this only adds the file.
    if (config.logEnabled) {
        root.insert(QStringLiteral("log-file"), kDefaultLogFileName);
    }
    root.insert(QStringLiteral("mode"), QStringLiteral("rule"));
    root.insert(QStringLiteral("allow-lan"), config.allowLanConnection);
    root.insert(QStringLiteral("bind-address"), config.allowLanConnection ? QStringLiteral("*") : QStringLiteral("127.0.0.1"));
    root.insert(QStringLiteral("socks-port"), config.localPort);
    root.insert(QStringLiteral("port"), httpPort(config));

    // Only with allow-lan, matching Xray and sing-box, which put the
    // credentials on their LAN inbound alone. Mihomo's authentication is
    // global to its ports, so writing it for a loopback-only core made the
    // local system proxy and every local app authenticate to a proxy that
    // was never exposed -- the credentials exist to guard the LAN side.
    if (config.allowLanConnection
        && !config.inboundUser.trimmed().isEmpty()
        && !config.inboundPassword.trimmed().isEmpty()) {
        root.insert(
            QStringLiteral("authentication"),
            QJsonArray{QStringLiteral("%1:%2").arg(config.inboundUser, config.inboundPassword)});
    }

    const int probePort = locationProbePort(config);
    if (probePort != httpPort(config)) {
        QJsonObject listener;
        listener.insert(QStringLiteral("name"), QStringLiteral("location-probe"));
        listener.insert(QStringLiteral("type"), QStringLiteral("http"));
        listener.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
        listener.insert(QStringLiteral("port"), probePort);
        root.insert(QStringLiteral("listeners"), QJsonArray{listener});
    }

    if (config.tun().tunModeItem.enableTun) {
        root.insert(QStringLiteral("tun"), buildTun(config));
        root.insert(QStringLiteral("dns"), buildDns(config));
    }

    // Group activation only: the session's Clash API endpoint, so the front end can poll
    // which member the url-test group is currently using.
    if (config.clashApiPort > 0) {
        root.insert(QStringLiteral("external-controller"),
            QStringLiteral("127.0.0.1:%1").arg(config.clashApiPort));
        if (!config.clashApiSecret.trimmed().isEmpty()) {
            root.insert(QStringLiteral("secret"), config.clashApiSecret);
        }
    }

    return root;
}

void appendRules(QJsonObject& root, const Config& config, const QString& groupName)
{
    QJsonArray rules;
    appendRoutingRules(rules, config, groupName);
    root.insert(QStringLiteral("rules"), rules);
}

QJsonObject buildPrimaryProxy(const Config& config, const VmessItem& server, const QString& name)
{
    // This core has no proxy implementation for the protocol. Returning an empty object
    // makes the caller fail with a clear message instead of emitting a bare proxy with an
    // empty type that the core then rejects cryptically -- the same shape Xray's
    // fragment already uses.
    if (normalizeClashType(server.configType).isEmpty()) {
        return {};
    }

    QJsonObject proxy;
    proxy.insert(QStringLiteral("name"), name);
    proxy.insert(QStringLiteral("type"), normalizeClashType(server.configType));
    proxy.insert(QStringLiteral("server"), server.address);
    proxy.insert(QStringLiteral("port"), server.port);
    proxy.insert(QStringLiteral("udp"),
        config.udpEnabled && server.udpSupported.value_or(true));

    switch (server.configType) {
    case ConfigType::VMess:
        proxy.insert(QStringLiteral("uuid"), server.id);
        proxy.insert(QStringLiteral("alterId"), server.alterId);
        proxy.insert(QStringLiteral("cipher"), server.security.trimmed().isEmpty() ? QStringLiteral("auto") : server.security.trimmed());
        break;
    case ConfigType::VLESS:
        proxy.insert(QStringLiteral("uuid"), server.id);
        if (!server.flow.trimmed().isEmpty()) {
            proxy.insert(QStringLiteral("flow"), server.flow.trimmed());
        }
        break;
    case ConfigType::Trojan:
        proxy.insert(QStringLiteral("password"), server.id);
        break;
    case ConfigType::Shadowsocks:
        proxy.insert(QStringLiteral("cipher"), server.security.trimmed().isEmpty() ? QStringLiteral("aes-128-gcm") : server.security.trimmed());
        proxy.insert(QStringLiteral("password"), server.id);
        break;
    case ConfigType::Socks:
        if (!server.id.trimmed().isEmpty()) {
            proxy.insert(QStringLiteral("username"), server.id.trimmed());
        }
        if (!server.security.trimmed().isEmpty()) {
            proxy.insert(QStringLiteral("password"), server.security.trimmed());
        }
        break;
    case ConfigType::HTTP:
        if (!server.id.trimmed().isEmpty()) {
            proxy.insert(QStringLiteral("username"), server.id.trimmed());
        }
        if (!server.security.trimmed().isEmpty()) {
            proxy.insert(QStringLiteral("password"), server.security.trimmed());
        }
        break;
    case ConfigType::Hysteria2:
        proxy.insert(QStringLiteral("password"), server.id);
        if (!server.obfsPassword.trimmed().isEmpty()) {
            proxy.insert(QStringLiteral("obfs"), QStringLiteral("salamander"));
            proxy.insert(QStringLiteral("obfs-password"), server.obfsPassword.trimmed());
        }
        break;
    case ConfigType::Custom:
    case ConfigType::TUIC:
    case ConfigType::WireGuard:
    case ConfigType::AnyTLS:
    case ConfigType::Naive:
    case ConfigType::Unknown:
    default:
        break;
    }

    insertTlsOptions(proxy, config, server);
    insertTransportOptions(proxy, server);
    return proxy;
}

} // namespace MihomoConfigFragments
