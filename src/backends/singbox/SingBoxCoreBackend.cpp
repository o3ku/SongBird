#include "backends/singbox/SingBoxCoreBackend.h"

#include <optional>

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

#include "common/AppPaths.h"
#include "common/GitHubUrls.h"
#include "runtime/DnsConfigFragments.h"
#include "runtime/ProtocolConfigMapper.h"
#include "runtime/RoutingConfigFragments.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/ProxyGroupTags.h"
#include "backends/singbox/SingBoxCoreDescriptor.h"
#include "backends/singbox/SingBoxConfigFragments.h"
#include "backends/singbox/SingBoxRoutingConfigFragments.h"

namespace {

// Written when the user turns logging on, next to the core like Xray's own Vaccess.log/Verror.log.
// A per-core name, so switching core does not mix two cores' output into one file.
const QString kDefaultLogFileName = QStringLiteral("singbox.log");

// The one place the bootstrap version appears.
//
// It is a freshness choice rather than a compatibility requirement: the generated config is
// accepted by 1.13.x and 1.14.x alike, so this tag is only about shipping a current core when no
// core is installed and GitHub's release lookup is unavailable. Every asset name embeds the version
// twice over -- once in the file name, once in the tag -- so keeping it in one place is what stops
// a bump from leaving three of the four names behind.
constexpr char kFallbackVersion[] = "1.14.2";

QString fallbackTagName()
{
    return QStringLiteral("v%1").arg(QLatin1String(kFallbackVersion));
}

// `platformPart` is the vendor's own platform-and-architecture token, e.g. "windows-amd64".
QString fallbackAssetName(const QString& platformPart, const QString& extension)
{
    return QStringLiteral("sing-box-%1-%2.%3")
        .arg(QLatin1String(kFallbackVersion), platformPart, extension);
}

bool isSupportedSingBoxNetwork(const QString& network)
{
    static const QSet<QString> supportedNetworks{
        QStringLiteral("tcp"),
        QStringLiteral("ws"),
        QStringLiteral("grpc"),
        QStringLiteral("h2"),
        QStringLiteral("httpupgrade"),
        QStringLiteral("quic")};
    return supportedNetworks.contains(network);
}

bool isSupportedSingBoxNonTcpTransport(ConfigType type)
{
    switch (type) {
    case ConfigType::VMess:
    case ConfigType::VLESS:
    case ConfigType::Trojan:
    case ConfigType::Shadowsocks:
    case ConfigType::Hysteria2:
    case ConfigType::TUIC:
    case ConfigType::AnyTLS:
    case ConfigType::Naive:
        return true;
    case ConfigType::WireGuard:
    case ConfigType::Socks:
    case ConfigType::HTTP:
    case ConfigType::Custom:
    case ConfigType::Unknown:
    default:
        return false;
    }
}

bool isSupportedSingBoxShadowsocksTransport(const QString& network)
{
    static const QSet<QString> supportedNetworks{
        QStringLiteral("tcp"),
        QStringLiteral("ws"),
        QStringLiteral("quic")};
    return supportedNetworks.contains(network);
}

} // namespace

CoreDescriptor SingBoxCoreBackend::descriptor() const
{
    return singBoxCoreDescriptor();
}

CoreType SingBoxCoreBackend::type() const
{
    return descriptor().type;
}

QString SingBoxCoreBackend::displayName() const
{
    return descriptor().displayName;
}

bool SingBoxCoreBackend::supportsConfigType(ConfigType configType) const
{
    return descriptor().supportedConfigTypes.contains(configType);
}

QStringList SingBoxCoreBackend::executableNames() const
{
    return descriptor().executableNames;
}

QStringList SingBoxCoreBackend::launchArguments(const QString& configPlaceholder) const
{
    return {
        QStringLiteral("run"),
        QStringLiteral("-c"),
        configPlaceholder
    };
}

bool SingBoxCoreBackend::appendConfigArgument() const
{
    return false;
}

QStringList SingBoxCoreBackend::configPreflightArguments(const QString& configFilePath) const
{
    return {
        QStringLiteral("check"),
        QStringLiteral("-c"),
        QDir::toNativeSeparators(configFilePath)
    };
}

QStringList SingBoxCoreBackend::versionCommandArguments() const
{
    return {QStringLiteral("version")};
}

QString SingBoxCoreBackend::extractVersionFromOutput(const QString& output) const
{
    const QRegularExpressionMatch match =
        QRegularExpression(QStringLiteral("\\bsing-box\\s+version\\s+([0-9A-Za-z._-]+)")).match(output.trimmed());
    return match.hasMatch() ? normalizeCoreVersionTag(match.captured(1)) : QString();
}

OperationResult SingBoxCoreBackend::validateServer(const VmessItem& server) const
{
    if (ProtocolConfigMapper::resolveSingBoxOutboundType(server.configType).isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate(
            "SingBoxCoreBackend", "Server %1 (%2) is not supported by the sing-box generator.")
            .arg(server.remarks.trimmed().isEmpty() ? server.address : server.remarks,
                 configTypeDisplayName(server.configType)));
    }

    const QString network = server.network.trimmed().isEmpty()
        ? QStringLiteral("tcp")
        : server.network.trimmed().toLower();
    if (!isSupportedSingBoxNetwork(network)) {
        return OperationResult::fail(
            QCoreApplication::translate("SingBoxCoreBackend", "sing-box config generation does not support network %1 yet.").arg(network));
    }

    if (network != QStringLiteral("tcp") && !isSupportedSingBoxNonTcpTransport(server.configType)) {
        return OperationResult::fail(
            QCoreApplication::translate("SingBoxCoreBackend", "sing-box does not support %1 transport for %2 nodes.")
                .arg(network, configTypeDisplayName(server.configType)));
    }

    if (server.configType == ConfigType::Shadowsocks
        && !isSupportedSingBoxShadowsocksTransport(network)) {
        return OperationResult::fail(
            QCoreApplication::translate("SingBoxCoreBackend", "sing-box does not support %1 transport for %2 nodes.")
                .arg(network, configTypeDisplayName(server.configType)));
    }

    return OperationResult::ok();
}

QJsonObject SingBoxCoreBackend::buildClientRoot(const Config& config, const VmessItem& server) const
{
    return buildClientRoot(config, server, std::nullopt);
}

QJsonObject SingBoxCoreBackend::buildClientRoot(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan) const
{
    return assembleClientRoot(config, buildOutbounds(config, server, groupPlan));
}

QJsonObject SingBoxCoreBackend::buildClientGroupRoot(const Config& config, const QList<VmessItem>& members) const
{
    if (members.isEmpty()) {
        return {};
    }
    const QJsonArray outbounds = buildGroupOutbounds(config, members);
    if (outbounds.isEmpty()) {
        return {};
    }
    return assembleClientRoot(config, outbounds);
}

QJsonObject SingBoxCoreBackend::assembleClientRoot(const Config& config, const QJsonArray& outbounds)
{
    if (outbounds.isEmpty()) {
        // No proxy outbound could be produced for these servers; emitting only inbounds
        // and routes would leave a config that starts the core with nothing to proxy
        // through.
        return {};
    }

    QJsonObject root;
    root.insert(QStringLiteral("log"), buildLog(config, true));
    root.insert(QStringLiteral("inbounds"), buildInbounds(config));
    root.insert(QStringLiteral("outbounds"), outbounds);
    const std::optional<RoutingItem> selectedRouting = RoutingConfigFragments::resolveSelectedRouting(config);
    const RoutingItem* selectedRoutingPtr = selectedRouting.has_value() ? &*selectedRouting : nullptr;

    // The DNS servers come first because the route has to name one of them: sing-box refuses to
    // start when the config declares more than one server and no default resolver, so the tag is
    // read back from the servers that were actually emitted.
    const QJsonObject dns = DnsConfigFragments::buildSingBoxDns(config, selectedRoutingPtr);
    if (!dns.isEmpty()) {
        root.insert(QStringLiteral("dns"), dns);
    }

    root.insert(QStringLiteral("route"),
        SingBoxRoutingConfigFragments::buildRoute(
            config,
            selectedRoutingPtr,
            dns.value(QStringLiteral("servers")).toArray()));

    const QJsonObject experimental = buildExperimental(config);
    if (!experimental.isEmpty()) {
        root.insert(QStringLiteral("experimental"), experimental);
    }

    SingBoxRoutingConfigFragments::migrateGeoToRuleSet(root);

    // The route, the DNS detour and the rule-set downloads all name the
    // fixed outbound "proxy". That is also the default group name, so this
    // only fires for a caller-chosen name -- and only when a urltest really
    // was rendered, not when the plan fell back to the fixed node.
    for (const QJsonValue& value : outbounds) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("type")).toString() == QStringLiteral("urltest")) {
            rewriteProxyReferences(root, outbound.value(QStringLiteral("tag")).toString());
            break;
        }
    }
    return root;
}

QJsonObject SingBoxCoreBackend::buildClientRoot(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan,
    const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint) const
{
    QJsonObject root = buildClientRoot(config, server, groupPlan);
    if (root.isEmpty() || !controlEndpoint.has_value() || !controlEndpoint->isValid()) {
        return root;
    }
    // clash_api shares the experimental object with cache_file; keep
    // whatever buildExperimental put there and only add the API beside it.
    QJsonObject experimental = root.value(QStringLiteral("experimental")).toObject();
    QJsonObject clashApi;
    clashApi.insert(
        QStringLiteral("external_controller"),
        QStringLiteral("127.0.0.1:%1").arg(controlEndpoint->port));
    clashApi.insert(QStringLiteral("secret"), controlEndpoint->secret);
    experimental.insert(QStringLiteral("clash_api"), clashApi);
    root.insert(QStringLiteral("experimental"), experimental);
    return root;
}

QJsonObject SingBoxCoreBackend::buildAuxiliaryTunClientRoot(const Config& config, AuxiliaryTunRouting routing) const
{
    return buildTunCompatClientRoot(config, routing);
}

QUrl SingBoxCoreBackend::releasesApiUrl() const
{
    return githubReleasesApiUrl(singBoxRepositoryPath(), 20);
}

CoreUpdateAssetPolicy SingBoxCoreBackend::updateAssetPolicy(CoreAssetPlatform platform) const
{
    // macOS publishes the core as a .tar.gz rather than a .zip, one per architecture and with no
    // 32-bit build at all, so only the primary slot is filled there.
    if (platform.isMacOS()) {
        const QString macosAssetName = fallbackAssetName(
            platform.appleSilicon ? QStringLiteral("darwin-arm64") : QStringLiteral("darwin-amd64"),
            QStringLiteral("tar.gz"));
        return CoreUpdateAssetPolicy{
            fallbackTagName(),
            macosAssetName,
            {},
            QStringLiteral("SagerNet/sing-box"),
            {},
            {},
            {},
            {}
        };
    }

    return CoreUpdateAssetPolicy{
        fallbackTagName(),
        fallbackAssetName(QStringLiteral("windows-amd64"), QStringLiteral("zip")),
        fallbackAssetName(QStringLiteral("windows-386"), QStringLiteral("zip")),
        QStringLiteral("SagerNet/sing-box"),
        {},
        {},
        {},
        {}
    };
}

int SingBoxCoreBackend::scoreReleaseAssetName(const QString& assetName, CoreAssetPlatform platform) const
{
    const QString normalized = assetName.trimmed().toLower();
    if (!normalized.startsWith(QStringLiteral("sing-box-"))) {
        return -1;
    }

    if (platform.isMacOS()) {
        // The darwin assets are .tar.gz, not .zip, and "legacy-macos-10.13" is the Intel build for
        // macOS releases before 11 -- the plain "darwin-amd64" one is the answer for every machine
        // that can run the rest of this app.
        if (!normalized.endsWith(QStringLiteral(".tar.gz"))
            || !normalized.contains(QStringLiteral("darwin-"))
            || normalized.contains(QStringLiteral("legacy-macos-"))) {
            return -1;
        }
        const bool assetIsArm64 = normalized.contains(QStringLiteral("arm64"));
        return assetIsArm64 == platform.appleSilicon ? 350 : -1;
    }

    if (!normalized.endsWith(QStringLiteral(".zip")) && !normalized.endsWith(QStringLiteral(".exe"))) {
        return -1;
    }
    if (normalized.contains(QStringLiteral("arm64")) || normalized.contains(QStringLiteral("armv"))) {
        return -1;
    }
    if (!normalized.contains(QStringLiteral("windows-"))
        || normalized.contains(QStringLiteral("legacy-windows-7"))) {
        return -1;
    }

    if (platform.sixtyFourBit) {
        return normalized.contains(QStringLiteral("windows-amd64.zip")) ? 350 : -1;
    }

    return normalized.contains(QStringLiteral("windows-386.zip")) ? 350 : -1;
}

QJsonObject SingBoxCoreBackend::buildTunCompatClientRoot(const Config& config, AuxiliaryTunRouting routing)
{
    const bool relayToProxy = routing == AuxiliaryTunRouting::RelayToLocalProxy;

    QJsonObject root;
    root.insert(QStringLiteral("log"), buildLog(config, false));

    QJsonArray inbounds;
    inbounds.append(SingBoxConfigFragments::buildTunInbound(config));
    root.insert(QStringLiteral("inbounds"), inbounds);

    root.insert(QStringLiteral("outbounds"), relayToProxy
                                                ? SingBoxConfigFragments::buildTunCompatOutbounds(config)
                                                : SingBoxConfigFragments::buildTunCompatDirectOutbounds());
    root.insert(QStringLiteral("route"), relayToProxy
                                             ? SingBoxConfigFragments::buildTunCompatRoute(config)
                                             : SingBoxConfigFragments::buildTunCompatDirectRoute(config));

    const QJsonObject dns = SingBoxConfigFragments::buildTunCompatDns();
    if (!dns.isEmpty()) {
        root.insert(QStringLiteral("dns"), dns);
    }

    return root;
}

QJsonObject SingBoxCoreBackend::buildLog(const Config& config, bool writeLogFile)
{
    QJsonObject log;
    log.insert(QStringLiteral("disabled"), false);
    log.insert(QStringLiteral("level"), ProtocolConfigMapper::normalizeSingBoxLogLevel(config.logLevel));
    // logEnabled means the same thing here as it does for Xray: also write the log to a file.
    // Logging to stdout continues either way, because the front end reads the core's output from
    // the process pipe, so "disabled" stays false.
    //
    // writeLogFile is false for the TUN sidecar. That root exists only when Xray is the real core
    // (sing-box's own descriptor lists no auxiliary TUN core), so naming a file there would leave a
    // singbox.log containing an internal helper's output while the user's actual core is Xray.
    if (writeLogFile && config.logEnabled) {
        log.insert(
            QStringLiteral("output"),
            AppPaths::instanceCoreLogFilePath(kDefaultLogFileName));
    }
    return log;
}

QJsonObject SingBoxCoreBackend::buildExperimental(const Config& config)
{
    QJsonObject experimental;

    if (config.dns().enableCacheFile4Sbox) {
        QJsonObject cacheFile;
        cacheFile.insert(QStringLiteral("enabled"), true);
        // Runtime state, not installation data: the cache is regenerable
        // and must stay writable when the executable sits in a synced or
        // read-only portable folder, so it lives with the generated
        // configs under runtimeDirectory() instead of beside the exe.
        cacheFile.insert(
            QStringLiteral("path"),
            QDir(AppPaths::runtimeDirectory()).filePath(QStringLiteral("cache.db")));
        cacheFile.insert(QStringLiteral("store_fakeip"), config.dns().fakeIp);
        experimental.insert(QStringLiteral("cache_file"), cacheFile);
    }

    // Group activation only: the session's Clash API endpoint, so the front end can poll
    // which member the urltest group is currently using. Single-node runs leave the port at
    // zero and expose nothing.
    if (config.clashApiPort > 0) {
        QJsonObject clashApi;
        clashApi.insert(
            QStringLiteral("external_controller"),
            QStringLiteral("127.0.0.1:%1").arg(config.clashApiPort));
        if (!config.clashApiSecret.trimmed().isEmpty()) {
            clashApi.insert(QStringLiteral("secret"), config.clashApiSecret);
        }
        experimental.insert(QStringLiteral("clash_api"), clashApi);
    }

    return experimental;
}

QJsonArray SingBoxCoreBackend::buildInbounds(const Config& config)
{
    QJsonArray inbounds;
    if (config.tun().tunModeItem.enableTun) {
        inbounds.append(SingBoxConfigFragments::buildTunInbound(config));
    }
    inbounds.append(SingBoxConfigFragments::buildSocksInbound(config, false, 0));
    inbounds.append(SingBoxConfigFragments::buildHttpInbound(config, false, 1));
    inbounds.append(SingBoxConfigFragments::buildHttpInboundWithTag(
        config,
        RoutingConfigFragments::locationProbeTag(),
        RoutingConfigFragments::locationProbePortOffset()));

    if (config.allowLanConnection) {
        inbounds.append(SingBoxConfigFragments::buildSocksInbound(config, true, 2));
        inbounds.append(SingBoxConfigFragments::buildHttpInbound(config, true, 3));
    }

    return inbounds;
}

QJsonArray SingBoxCoreBackend::buildOutbounds(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan) const
{
    if (groupPlan.has_value() && groupPlan->isValid()) {
        const GroupPlan& plan = groupPlan.value();
        const QString groupName = plan.resolvedGroupName();
        QSet<QString> usedTags{groupName, QStringLiteral("direct"), QStringLiteral("block")};
        QJsonArray outbounds;
        QJsonArray memberTags;
        int position = 0;
        for (const VmessItem& node : plan.nodes) {
            ++position;
            // A plan is core-agnostic, so it can carry nodes this core
            // cannot render; drop those instead of emitting an outbound
            // sing-box would reject at startup.
            if (!validateServer(node).success) {
                continue;
            }
            const QString tag = groupPlanUniqueNodeName(node, usedTags, position);
            QJsonObject outbound = SingBoxConfigFragments::buildPrimaryOutbound(config, node, tag);
            if (outbound.isEmpty()
                || outbound.value(QStringLiteral("type")).toString().trimmed().isEmpty()) {
                continue;
            }
            outbounds.append(outbound);
            memberTags.append(tag);
        }
        if (memberTags.size() >= 2) {
            QJsonObject urlTest;
            urlTest.insert(QStringLiteral("tag"), groupName);
            urlTest.insert(QStringLiteral("type"), QStringLiteral("urltest"));
            urlTest.insert(QStringLiteral("outbounds"), memberTags);
            urlTest.insert(QStringLiteral("url"), plan.resolvedProbeUrl());
            urlTest.insert(
                QStringLiteral("interval"),
                QStringLiteral("%1s").arg(plan.resolvedIntervalSeconds()));
            urlTest.insert(QStringLiteral("tolerance"), plan.resolvedToleranceMs());
            // Existing connections keep their node when the pick changes;
            // sing-box probes lazily on its own (idle_timeout), so there is
            // no "lazy" field to emit here -- that spelling is mihomo's.
            urlTest.insert(QStringLiteral("interrupt_exist_connections"), false);
            outbounds.append(urlTest);
            outbounds.append(SingBoxConfigFragments::buildDirectOutbound());
            outbounds.append(SingBoxConfigFragments::buildBlockOutbound());
            return outbounds;
        }
        // Fewer than two usable members: fall through to the fixed node
        // rather than rendering a one-node "group".
    }

    QJsonArray outbounds;
    const QJsonObject primaryOutbound =
        SingBoxConfigFragments::buildPrimaryOutbound(config, server, QStringLiteral("proxy"));
    if (primaryOutbound.isEmpty()) {
        // No proxy outbound could be produced for this protocol; emitting only
        // direct/block would silently route everything around the proxy.
        return {};
    }
    outbounds.append(primaryOutbound);
    outbounds.append(SingBoxConfigFragments::buildDirectOutbound());
    outbounds.append(SingBoxConfigFragments::buildBlockOutbound());
    return outbounds;
}

QJsonArray SingBoxCoreBackend::buildGroupOutbounds(const Config& config, const QList<VmessItem>& members)
{
    // The urltest group takes over the "proxy" tag the route names, and every member becomes
    // its own tagged outbound the group references; direct/block stay last exactly as in a
    // single-node start. A member with no outbound implementation is skipped with its tag, so
    // the group never names a member that has no outbound.
    QStringList memberTags;
    QJsonArray memberOutbounds;
    for (int i = 0; i < members.size(); ++i) {
        const QString memberTag = proxyGroupMemberTag(i + 1);
        const QJsonObject memberOutbound =
            SingBoxConfigFragments::buildPrimaryOutbound(config, members.at(i), memberTag);
        if (memberOutbound.isEmpty()) {
            continue;
        }
        memberTags.append(memberTag);
        memberOutbounds.append(memberOutbound);
    }
    if (memberOutbounds.isEmpty()) {
        return {};
    }

    QJsonArray outbounds;
    outbounds.append(SingBoxConfigFragments::buildUrlTestOutbound(memberTags));
    for (const QJsonValue& memberOutbound : memberOutbounds) {
        outbounds.append(memberOutbound);
    }
    outbounds.append(SingBoxConfigFragments::buildDirectOutbound());
    outbounds.append(SingBoxConfigFragments::buildBlockOutbound());
    return outbounds;
}

void SingBoxCoreBackend::rewriteProxyReferences(QJsonObject& root, const QString& groupName)
{
    if (groupName.isEmpty() || groupName == QStringLiteral("proxy")) {
        return;
    }

    QJsonObject route = root.value(QStringLiteral("route")).toObject();
    if (route.value(QStringLiteral("final")).toString() == QStringLiteral("proxy")) {
        route.insert(QStringLiteral("final"), groupName);
    }
    QJsonArray rules = route.value(QStringLiteral("rules")).toArray();
    for (int index = 0; index < rules.size(); ++index) {
        QJsonObject rule = rules.at(index).toObject();
        if (rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("proxy")) {
            rule.insert(QStringLiteral("outbound"), groupName);
            rules[index] = rule;
        }
    }
    if (!rules.isEmpty()) {
        route.insert(QStringLiteral("rules"), rules);
    }
    QJsonArray ruleSets = route.value(QStringLiteral("rule_set")).toArray();
    for (int index = 0; index < ruleSets.size(); ++index) {
        QJsonObject ruleSet = ruleSets.at(index).toObject();
        if (ruleSet.value(QStringLiteral("download_detour")).toString() == QStringLiteral("proxy")) {
            ruleSet.insert(QStringLiteral("download_detour"), groupName);
            ruleSets[index] = ruleSet;
        }
    }
    if (!ruleSets.isEmpty()) {
        route.insert(QStringLiteral("rule_set"), ruleSets);
    }
    root.insert(QStringLiteral("route"), route);

    QJsonObject dns = root.value(QStringLiteral("dns")).toObject();
    QJsonArray servers = dns.value(QStringLiteral("servers")).toArray();
    bool dnsChanged = false;
    for (int index = 0; index < servers.size(); ++index) {
        QJsonObject dnsServer = servers.at(index).toObject();
        if (dnsServer.value(QStringLiteral("detour")).toString() == QStringLiteral("proxy")) {
            dnsServer.insert(QStringLiteral("detour"), groupName);
            servers[index] = dnsServer;
            dnsChanged = true;
        }
    }
    if (dnsChanged) {
        dns.insert(QStringLiteral("servers"), servers);
        root.insert(QStringLiteral("dns"), dns);
    }
}
