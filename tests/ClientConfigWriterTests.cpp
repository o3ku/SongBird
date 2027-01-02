#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>

#include "common/AppPaths.h"
#include "common/LoopbackControlEndpoint.h"
#include "runtime/ClientConfigWriter.h"
#include "runtime/CoreVersionCache.h"
#include "runtime/TunAdapterNames.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/ICoreBackend.h"
#include "persistence/JsonConfigServerSerialization.h"
#include "subscription/SubscriptionContentParser.h"

class ClientConfigWriterTests : public QObject {
    Q_OBJECT

private slots:
    void coreVersionIsProbedOncePerBinary();
    void validateServerRejectsUnsupportedSingBoxTransportForSocks();
    void validateServerRejectsUnsupportedSingBoxTransportForShadowsocks();
    void generateClientConfigsDoesNotEmitSingBoxSocksPasswordWithoutUsername();
    void generateClientConfigsBuildsSingBoxHttpOutbound();
    void generateClientConfigsDefaultsHttpAutoCoreToSingBox();
    void generateClientConfigsBuildsMihomoVmessProxy();
    void generateSingBoxConfigKeepsImportedTrojanTls();
    void generateMihomoConfigKeepsImportedTrojanTls();
    void generateSingBoxConfigKeepsSavedTrojanTls();
    void generateMihomoConfigKeepsSavedTrojanTls();
    void generateXrayConfigKeepsImportedTrojanTls();
    void generateXrayConfigKeepsSavedTrojanTls();
    void generateSingBoxConfigRespectsNodeAndDefaultCertificateSettings();
    void generateMihomoConfigRespectsNodeAndDefaultCertificateSettings();
    void generateXrayConfigRespectsNodeAndDefaultCertificateSettings();
    void generateXrayConfigRejectsUnsupportedSkippingBeforeWriting();
    void generateXrayConfigAcceptsTrustedPinsOnModernVersions();
    void generateXrayConfigKeepsResolvedCoreWhenProtocolPolicyIsEmpty();
    void generateClientConfigsUsesWarnSingBoxLogLevelByDefault();
    void generateClientConfigsMapsConfiguredSingBoxWarningLogLevel();
    void generateClientConfigsWritesTheSingBoxLogFileOnlyWhenLoggingIsEnabled();
    void generateClientConfigsWritesTheMihomoLogFileOnlyWhenLoggingIsEnabled();
    void validateServerRejectsInvalidXhttpExtraJson();
    void validateServerRejectsInvalidFinalmaskJson();
    void validateServerRejectsMihomoTcpHttpHeaderType();
    void validateServerRejectsUnsupportedXrayNetwork();
    void validateServerAcceptsSupportedXrayNetworks();
    void validateServerRejectsUnsupportedXrayConfigType();
    void validateServerNamesServerProtocolAndCore();
    void generateClientConfigsRefusesUnknownProtocol();
    void buildClientRootEmitsNoOutboundForUnsupportedProtocol();
    void validateServerIgnoresNetworkForXrayHysteria2();
    void generateClientConfigsSetsLegacySniffRouteOnlyWhenEnabled();
    void generateClientConfigsAddsLegacyFragmentOutboundWhenEnabled();
    void generateClientConfigsUsesDefaultAllowInsecureForLegacyTlsWhenServerValueMissing();
    void generateClientConfigsUsesDefaultUserAgentForLegacyWebSocketWhenServerValueMissing();
    void generateClientConfigsUsesFallbackUserAgentForLegacyWebSocketWhenNoValueSpecified();
    void generateClientConfigsUsesDefaultUserAgentForLegacyHttpupgradeWhenServerValueMissing();
    void generateClientConfigsUsesServerUserAgentBeforeDefaultForLegacyHttpupgrade();
    void generateClientConfigsUsesDefaultUserAgentForLegacyTcpHttpWhenServerValueMissing();
    void generateClientConfigsUsesDefaultFingerprintForLegacyTlsWhenServerValueMissing();
    void generateClientConfigsAppliesLegacyFinalmaskOverride();
    void generateClientConfigsUsesLegacyTlsCertificates();
    void generateClientConfigsUsesLegacyPinnedPeerCertSha256();
    void generateClientConfigsBuildsLegacySimpleDnsServersAndHosts();
    void generateClientConfigsUsesLegacyDirectDnsAsFinalServerForCatchAllDirectRouting();
    void generateClientConfigsAddsCommonHostsToLegacyDnsHosts();
    void generateClientConfigsAddsSystemHostsToLegacyDnsHostsWhenEnabled();
    void generateClientConfigsAddsLegacyServeStaleAndParallelQueryWhenEnabled();
    void generateClientConfigsUsesLegacyRealityMldsa65Verify();
    void generateClientConfigsUsesLegacyRealityPublicKeyField();
    void generateClientConfigsUsesLegacyTlsEchFields();
    void generateClientConfigsEmitsSingBoxTlsEchFields();
    void generateClientConfigsUsesDefaultAllowInsecureForSingBoxTlsWhenServerValueMissing();
    void generateClientConfigsUsesSingBoxTlsCertificates();
    void generateClientConfigsUsesSingBoxPinnedCertificatePublicKeyHashes();
    void generateClientConfigsUsesDefaultFingerprintForSingBoxTlsWhenServerValueMissing();
    void generateClientConfigsForcesSingBoxRealityTlsInsecureFalse();
    void generateClientConfigsUsesDefaultFingerprintForLegacyRealityWhenServerValueMissing();
    void generateClientConfigsAddsDefaultSingBoxWebSocketEarlyDataHeader();
    void generateClientConfigsOverridesSingBoxWebSocketEarlyDataHeaderFromEh();
    void generateClientConfigsOmitsSingBoxNetworkForWebSocketTransport();
    void generateClientConfigsWritesTcpNetworkWhenUdpDisabled();
    void generateClientConfigsWritesTcpNetworkWhenNodeDeclaresNoUdp();
    void generateClientConfigsCreatesTunCompatSingBoxRelayForXray();
    void generateClientConfigsCreatesTunCompatSingBoxRelayForXrayWithoutLegacyProtect();
    void generateClientConfigsUsesModernLocalDnsServerForTunCompatSingBoxRelay();
    void generateClientConfigsMovesTunCompatSniffToRouteAction();
    void generateClientConfigsAddsTunCompatRejectRules();
    void generateClientConfigsSplitsTunCompatDnsAndDirectProcessRules();
    void generateClientConfigsAddsPrivateAddressDirectRuleForTunCompatRelay();
    void generateClientConfigsAddsTunRoutePackForNativeSingBoxCore();
    void generateClientConfigsAddsPrivateAddressDirectRuleForSingBoxCore();
    void generateClientConfigsUsesDirectIcmpRoutingForNativeSingBoxCore();
    void generateClientConfigsUsesRejectIcmpRoutingForNativeSingBoxCore();
    void generateClientConfigsIgnoresInvalidIcmpRoutingForNativeSingBoxCore();
    void generateClientConfigsUsesDirectUdpRoutingWhenConfiguredForNativeSingBoxCore();
    void generateClientConfigsIgnoresRuleUdpRoutingForNativeSingBoxCore();
    void generateClientConfigsKeepsDirectUdpRuleBeforeUserRoutingRules();
    void generateClientConfigsOmitsTunRouteExcludeAddressByDefault();
    void generateClientConfigsWritesSingBoxTunRouteExcludeAddress();
    void generateClientConfigsWritesTunRouteExcludeAddressInXrayTunSidecar();
    void generateClientConfigsWritesMihomoTunRouteExcludeAddress();
    void generateClientConfigsSkipsTunRouteExcludeAddressWithoutAutoRoute();
    void generateClientConfigsDefaultsTunInboundToIpv4OnlyWhenIpv6AddressNotEnabled();
    void generateClientConfigsUsesServerMuxOverrideToDisableMultiplex();
    void generateClientConfigsUsesServerMuxOverrideToEnableMultiplex();
    void generateClientConfigsEmitsFlatXrayOutboundSettings();
    void generateClientConfigsUsesConfiguredSingBoxMultiplexProtocol();
    void generateClientConfigsUsesConfiguredSingBoxMultiplexMaxConnectionsAndPadding();
    void generateClientConfigsUsesServerMuxOverrideToDisableSingBoxMultiplex();
    void generateClientConfigsUsesServerMuxOverrideToEnableSingBoxMultiplex();
    void generateClientConfigsSkipsSingBoxMultiplexWhenConfiguredProtocolEmpty();
    void generateClientConfigsAddsSingBoxCacheFileExperimentalWhenEnabled();
    void generateClientConfigsEmbedsControlEndpointPerCore();
    void generateClientConfigsWithoutControlEndpointIsUnchangedOnEveryCore();
    void generateClientConfigsBuildsSimpleDnsPackForSingBoxCore();
    void generateClientConfigsUsesDirectDnsAsFinalServerForCatchAllDirectRouting();
    void generateClientConfigsAddsSingBoxFakeDnsServerAndCacheStorageWhenEnabled();
    void generateClientConfigsNamesCustomDnsObjectServerAsDefaultResolver();
    void generateClientConfigsKeepsDefaultResolverWhenDirectDnsIsCleared();
    void generateClientConfigsAddsProxyServerDnsServerAndResolverToProxyOutbound();
    void generateClientConfigsKeepsDirectDnsAheadOfNonGlobalFakeDnsFallback();
    void generateClientConfigsUsesLogicalFakeIpFilterWhenGlobalFakeIpEnabled();
    void generateClientConfigsAddsCommonHostsWithoutRouteResolveRuleForSingBoxCore();
    void generateClientConfigsAddsSystemHostsForSingBoxDnsAndResolveRulesWhenEnabled();
    void generateClientConfigsUsesHostsDnsResolverForSingBoxDnsServerHostnames();
    void generateClientConfigsAddsLegacyDirectExpectedIpsForMatchingDirectGeosite();
    void generateClientConfigsAddsPredefinedAnswerForNonFullHostRule();
    void generateClientConfigsAddsSniffAndDnsHijackRulesForNativeSingBoxCore();
    void generateClientConfigsSetsSingBoxSniffOverrideDestinationWhenRouteOnlyFalse();
    void generateClientConfigsOmitsSingBoxSniffOverrideDestinationWhenRouteOnlyTrue();
    void generateClientConfigsAddsUdpDnsHijackRuleWhenSniffingDisabledForNativeSingBoxCore();
    void generateClientConfigsAddsSingBoxClashModeRouteRules();
    void generateClientConfigsDownloadsSingBoxRemoteRuleSetsThroughProxy();
    void generateClientConfigsPrefersLocalSingBoxRuleSetsWhenPresent();
    void generateClientConfigsAddsDedicatedLegacyLocationProbeInboundAndRoute();
    void generateClientConfigsAddsDedicatedSingBoxLocationProbeInboundAndRoute();
    void generateClientConfigsMapsSingBoxBlockRoutingRuleToRejectAction();
    void generateClientConfigsTreatsPlainSingBoxRoutingDomainsAsKeywords();
    void generateClientConfigsSplitsSingBoxRoutingPortsIntoPortAndRangeFields();
    void generateClientConfigsOmitsDeprecatedFieldsFromSingBoxDnsRules();
    void generateClientConfigsCarriesLegacyRoutingNetworkIntoProcessRules();
    void generateClientConfigsSplitsSingBoxRoutingProcessNameAndPathRules();
    void generateClientConfigsSplitsMihomoRoutingProcessNameAndPathRules();
    void generateClientConfigsMapsMihomoRoutingDomainPrefixes();
    void generateClientConfigsMapsSingBoxRoutingDomainPrefixes();
    void generateClientConfigsDropsRulesWhoseOnlyConditionsAreUnpublishedRuleSets();
    void generateClientConfigsMergesCustomRulesBeforeSelectedBaseRoute();
    void generateClientConfigsUsesCustomDirectDomainsForSingBoxDnsRules();
    void generateClientConfigsDoesNotCreateTunCompatRelayForSingBoxCore();
    void generateClientConfigsDoesNotCreateTunCompatRelayForProtocolConfiguredSingBoxCore();
    void generateClientConfigsBuildsSingBoxHysteria2Outbound();
    void generateClientConfigsOmitsSingBoxDnsAndDefaultResolverWhenDnsInputsAreEmpty();
    void generateClientConfigsDnsRoutingRulesFallBackWhenDirectDnsIsCleared();
    void generateClientConfigsDnsRoutingRulesFallBackWhenRemoteDnsIsCleared();
    void generateClientConfigsDnsRulesNameNoMissingServerWhenOnlyFakeDnsExists();
    void generateClientConfigsOmitsBootstrapResolverReferenceWhenBootstrapDnsIsCleared();
    void generateClientConfigsDoesNotEmitSingBoxNetworkForAnyTls();
    void generateClientConfigsWritesSingBoxAnyTlsIdleSessionSettings();
    void generateClientConfigsWritesSingBoxVlessPacketEncoding();

private:
    void verifyImplicitTrojanTlsConfig(CoreType coreType, bool savedServer);
    void verifyCertificateSettings(CoreType coreType);
};

namespace {

Config baseConfig()
{
    Config config;
    config.localPort = 10808;
    config.sniffingEnabled = true;
    config.tun().tunModeItem.enableTun = true;
    config.tun().tunModeItem.enableLegacyProtect = true;
    config.collection().routingModeId = QStringLiteral("builtin:rule");
    return config;
}

void setProtocolCore(Config& config, ConfigType configType, CoreType coreType)
{
    config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(configType),
        static_cast<int>(coreType)});
}

// VmessItem::coreType is informational; the TUN compat / writer path drives
// core selection through coreTypeItems. Tests that exercise "Xray with TUN ->
// emit sing-box sidecar" must therefore configure VMess -> Xray explicitly.
Config tunCompatXrayBaseConfig()
{
    Config config = baseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);
    return config;
}

Config legacyConfig(ConfigType configType = ConfigType::VMess)
{
    Config config = baseConfig();
    setProtocolCore(config, configType, CoreType::Xray);
    return config;
}

VmessItem baseServer()
{
    VmessItem item;
    item.coreType = CoreType::Xray;
    item.configType = ConfigType::VMess;
    item.address = QStringLiteral("example.com");
    item.port = 443;
    item.id = QStringLiteral("11111111-1111-1111-1111-111111111111");
    item.security = QStringLiteral("auto");
    item.network = QStringLiteral("tcp");
    item.remarks = QStringLiteral("test");
    return item;
}

QJsonObject findObjectByTag(const QJsonArray& array, const QString& tag)
{
    for (const QJsonValue& value : array) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("tag")).toString() == tag) {
            return object;
        }
    }
    return {};
}

QJsonObject findRouteRuleByAction(const QJsonArray& rules, const QString& action)
{
    for (const QJsonValue& value : rules) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("action")).toString() == action) {
            return object;
        }
    }
    return {};
}

QJsonObject findRouteRuleByOutbound(const QJsonArray& rules, const QString& outbound)
{
    for (const QJsonValue& value : rules) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("outbound")).toString() == outbound) {
            return object;
        }
    }
    return {};
}

QJsonObject findDnsRuleByServer(const QJsonArray& rules, const QString& server)
{
    for (const QJsonValue& value : rules) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("server")).toString() == server) {
            return object;
        }
    }
    return {};
}

// Every server tag a generated dns section names -- in a rule, in `final`,
// or as another server's domain_resolver -- has to be a server the section
// actually carries. A dangling tag is not a degraded config; the core
// refuses it, so the whole session fails to start over a cleared DNS field.
bool singBoxDnsReferencesResolve(const QJsonObject& dns)
{
    QSet<QString> tags;
    for (const QJsonValue& value : dns.value(QStringLiteral("servers")).toArray()) {
        const QString tag = value.toObject().value(QStringLiteral("tag")).toString();
        if (!tag.isEmpty()) {
            tags.insert(tag);
        }
    }
    for (const QJsonValue& value : dns.value(QStringLiteral("servers")).toArray()) {
        const QString resolver = value.toObject().value(QStringLiteral("domain_resolver")).toString();
        if (!resolver.isEmpty() && !tags.contains(resolver)) {
            return false;
        }
    }
    for (const QJsonValue& value : dns.value(QStringLiteral("rules")).toArray()) {
        const QString server = value.toObject().value(QStringLiteral("server")).toString();
        if (!server.isEmpty() && !tags.contains(server)) {
            return false;
        }
    }
    const QString finalServer = dns.value(QStringLiteral("final")).toString();
    return finalServer.isEmpty() || tags.contains(finalServer);
}

QString testPemChain()
{
    return QStringLiteral(
        "-----BEGIN CERTIFICATE-----\n"
        "CERT-ONE\n"
        "-----END CERTIFICATE-----\n"
        "-----BEGIN CERTIFICATE-----\n"
        "CERT-TWO\n"
        "-----END CERTIFICATE-----");
}

bool jsonArrayContainsString(const QJsonArray& array, const QString& value)
{
    for (const QJsonValue& item : array) {
        if (item.toString() == value) {
            return true;
        }
    }
    return false;
}

// The direct-process rules come in pairs now (cores on every network, the host on TCP only), so a
// test has to say which one it means.
QJsonObject findRouteRuleByProcessName(const QJsonArray& rules, const QString& processName)
{
    for (const QJsonValue& value : rules) {
        const QJsonObject object = value.toObject();
        if (jsonArrayContainsString(object.value(QStringLiteral("process_name")).toArray(), processName)) {
            return object;
        }
    }
    return {};
}

bool ruleHasNetwork(const QJsonObject& rule, const QString& network)
{
    return jsonArrayContainsString(rule.value(QStringLiteral("network")).toArray(), network);
}

bool isDefaultDirectUdpRule(const QJsonObject& rule)
{
    return rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("direct")
        && ruleHasNetwork(rule, QStringLiteral("udp"))
        && rule.value(QStringLiteral("port")).toArray().isEmpty()
        && rule.value(QStringLiteral("domain")).toArray().isEmpty()
        && rule.value(QStringLiteral("domain_keyword")).toArray().isEmpty()
        && rule.value(QStringLiteral("rule_set")).toArray().isEmpty()
        && rule.value(QStringLiteral("process_name")).toArray().isEmpty()
        && rule.value(QStringLiteral("process_path")).toArray().isEmpty();
}

RoutingRule createRoutingRule(
    const QString& outboundTag,
    const QStringList& domains = {},
    const QStringList& ips = {},
    const QStringList& protocols = {},
    const QString& port = {},
    const QString& network = {},
    const QStringList& process = {})
{
    RoutingRule rule;
    rule.type = QStringLiteral("field");
    rule.outboundTag = outboundTag;
    rule.domain = domains;
    rule.ip = ips;
    rule.protocol = protocols;
    rule.port = port;
    rule.network = network;
    rule.process = process;
    rule.enabled = true;
    return rule;
}

} // namespace

void ClientConfigWriterTests::validateServerRejectsUnsupportedSingBoxTransportForSocks()
{
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::Socks;
    server.network = QStringLiteral("ws");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        baseConfig(),
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("Socks")));
    QVERIFY(result.message.contains(QStringLiteral("ws")));
}

void ClientConfigWriterTests::validateServerRejectsUnsupportedSingBoxTransportForShadowsocks()
{
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::Shadowsocks;
    server.id = QStringLiteral("password");
    server.network = QStringLiteral("grpc");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        baseConfig(),
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("Shadowsocks")));
    QVERIFY(result.message.contains(QStringLiteral("grpc")));
}

void ClientConfigWriterTests::generateClientConfigsDoesNotEmitSingBoxSocksPasswordWithoutUsername()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::Socks;
    server.address = QStringLiteral("192.168.100.117");
    server.port = 1080;
    server.id.clear();
    server.security = QStringLiteral("auto");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("socks"));
    QVERIFY(!proxyOutbound.contains(QStringLiteral("username")));
    QVERIFY(!proxyOutbound.contains(QStringLiteral("password")));
}

void ClientConfigWriterTests::generateClientConfigsBuildsSingBoxHttpOutbound()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::HTTP;
    server.id = QStringLiteral("http-user");
    server.security = QStringLiteral("http-pass");
    server.streamSecurity = QStringLiteral("tls");
    server.sni = QStringLiteral("proxy.example.com");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("http"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server")).toString(), QStringLiteral("example.com"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server_port")).toInt(), 443);
    QCOMPARE(proxyOutbound.value(QStringLiteral("username")).toString(), QStringLiteral("http-user"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("password")).toString(), QStringLiteral("http-pass"));
    QVERIFY(!proxyOutbound.contains(QStringLiteral("network")));
    QVERIFY(!proxyOutbound.contains(QStringLiteral("transport")));

    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();
    QCOMPARE(tls.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(tls.value(QStringLiteral("server_name")).toString(), QStringLiteral("proxy.example.com"));
    QCOMPARE(tls.value(QStringLiteral("insecure")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsDefaultsHttpAutoCoreToSingBox()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::HTTP;
    server.id = QStringLiteral("http-user");
    server.security = QStringLiteral("http-pass");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("http"));
    QVERIFY(generated.auxiliary.isEmpty());
}

void ClientConfigWriterTests::generateClientConfigsBuildsMihomoVmessProxy()
{
    Config config = baseConfig();
    config.localHttpPort = 18080;
    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);

    VmessItem server = baseServer();
    server.coreType = CoreType::Mihomo;
    server.network = QStringLiteral("ws");
    server.streamSecurity = QStringLiteral("tls");
    server.requestHost = QStringLiteral("cdn.example.com");
    server.path = QStringLiteral("/ws");
    server.sni = QStringLiteral("tls.example.com");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QCOMPARE(generated.primary.root.value(QStringLiteral("socks-port")).toInt(), 10808);
    QCOMPARE(generated.primary.root.value(QStringLiteral("port")).toInt(), 18080);
    QCOMPARE(
        generated.primary.root.value(QStringLiteral("tun")).toObject().value(QStringLiteral("device")).toString(),
        songbirdTunAdapterName());

    const QJsonArray proxies = generated.primary.root.value(QStringLiteral("proxies")).toArray();
    QCOMPARE(proxies.size(), 1);
    const QJsonObject proxy = proxies.at(0).toObject();
    QCOMPARE(proxy.value(QStringLiteral("type")).toString(), QStringLiteral("vmess"));
    QCOMPARE(proxy.value(QStringLiteral("server")).toString(), QStringLiteral("example.com"));
    QCOMPARE(proxy.value(QStringLiteral("port")).toInt(), 443);
    QCOMPARE(proxy.value(QStringLiteral("uuid")).toString(), QStringLiteral("11111111-1111-1111-1111-111111111111"));
    QCOMPARE(proxy.value(QStringLiteral("cipher")).toString(), QStringLiteral("auto"));
    QCOMPARE(proxy.value(QStringLiteral("network")).toString(), QStringLiteral("ws"));
    QCOMPARE(proxy.value(QStringLiteral("servername")).toString(), QStringLiteral("tls.example.com"));

    const QJsonObject wsOptions = proxy.value(QStringLiteral("ws-opts")).toObject();
    QCOMPARE(wsOptions.value(QStringLiteral("path")).toString(), QStringLiteral("/ws"));
    QCOMPARE(
        wsOptions.value(QStringLiteral("headers")).toObject().value(QStringLiteral("Host")).toString(),
        QStringLiteral("cdn.example.com"));
}

void ClientConfigWriterTests::generateSingBoxConfigKeepsImportedTrojanTls()
{
    verifyImplicitTrojanTlsConfig(CoreType::SingBox, false);
}

void ClientConfigWriterTests::generateMihomoConfigKeepsImportedTrojanTls()
{
    verifyImplicitTrojanTlsConfig(CoreType::Mihomo, false);
}

void ClientConfigWriterTests::generateSingBoxConfigKeepsSavedTrojanTls()
{
    verifyImplicitTrojanTlsConfig(CoreType::SingBox, true);
}

void ClientConfigWriterTests::generateMihomoConfigKeepsSavedTrojanTls()
{
    verifyImplicitTrojanTlsConfig(CoreType::Mihomo, true);
}

void ClientConfigWriterTests::generateXrayConfigKeepsImportedTrojanTls()
{
    verifyImplicitTrojanTlsConfig(CoreType::Xray, false);
}

void ClientConfigWriterTests::generateXrayConfigKeepsSavedTrojanTls()
{
    verifyImplicitTrojanTlsConfig(CoreType::Xray, true);
}

void ClientConfigWriterTests::verifyImplicitTrojanTlsConfig(CoreType coreType, bool savedServer)
{
    QList<VmessItem> servers;
    if (savedServer) {
        servers = JsonConfigServerSerialization::readServers(QJsonArray{QJsonObject{
            {QStringLiteral("configType"), static_cast<int>(ConfigType::Trojan)},
            {QStringLiteral("address"), QStringLiteral("example.com")},
            {QStringLiteral("port"), 443},
            {QStringLiteral("id"), QStringLiteral("password")},
            {QStringLiteral("sni"), QStringLiteral("tls.example.com")},
            {QStringLiteral("allowInsecure"), QStringLiteral("true")}}});
    } else {
        const QByteArray content = QByteArrayLiteral(
            "trojan://password@example.com:443?sni=tls.example.com&allowInsecure=true");
        servers = SubscriptionContentParser::parseMany(QString::fromUtf8(content.toBase64()));
    }
    QCOMPARE(servers.size(), 1);
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    setProtocolCore(config, ConfigType::Trojan, coreType);

    ClientConfigWriter writer;
    CoreInfo coreInfo;
    coreInfo.type = coreType;
    writer.setRuntimeCoreInfo(coreInfo, QStringLiteral("26.1.23"));
    const auto generated = writer.generateClientConfigs(config, servers.constFirst());
    QVERIFY2(generated.result.success, qPrintable(generated.result.message));
    if (coreType == CoreType::SingBox) {
        const QJsonObject outbound = findObjectByTag(
            generated.primary.root.value(QStringLiteral("outbounds")).toArray(), QStringLiteral("proxy"));
        const QJsonObject tls = outbound.value(QStringLiteral("tls")).toObject();
        QVERIFY(tls.value(QStringLiteral("enabled")).toBool());
        QCOMPARE(tls.value(QStringLiteral("server_name")).toString(), QStringLiteral("tls.example.com"));
        QVERIFY(tls.value(QStringLiteral("insecure")).toBool());
    } else if (coreType == CoreType::Xray) {
        const QJsonObject outbound = findObjectByTag(
            generated.primary.root.value(QStringLiteral("outbounds")).toArray(), QStringLiteral("proxy"));
        const QJsonObject stream = outbound.value(QStringLiteral("streamSettings")).toObject();
        QCOMPARE(stream.value(QStringLiteral("security")).toString(), QStringLiteral("tls"));
        const QJsonObject tls = stream.value(QStringLiteral("tlsSettings")).toObject();
        QCOMPARE(tls.value(QStringLiteral("serverName")).toString(), QStringLiteral("tls.example.com"));
        QVERIFY(tls.value(QStringLiteral("allowInsecure")).toBool());
    } else {
        const QJsonObject proxy = generated.primary.root.value(QStringLiteral("proxies")).toArray().at(0).toObject();
        QVERIFY(proxy.value(QStringLiteral("tls")).toBool());
        QCOMPARE(proxy.value(QStringLiteral("sni")).toString(), QStringLiteral("tls.example.com"));
        QVERIFY(proxy.value(QStringLiteral("skip-cert-verify")).toBool());
    }
}

void ClientConfigWriterTests::generateSingBoxConfigRespectsNodeAndDefaultCertificateSettings()
{
    verifyCertificateSettings(CoreType::SingBox);
}

void ClientConfigWriterTests::generateMihomoConfigRespectsNodeAndDefaultCertificateSettings()
{
    verifyCertificateSettings(CoreType::Mihomo);
}

void ClientConfigWriterTests::generateXrayConfigRespectsNodeAndDefaultCertificateSettings()
{
    verifyCertificateSettings(CoreType::Xray);
}

void ClientConfigWriterTests::verifyCertificateSettings(CoreType coreType)
{
    for (bool defaultInsecure : {false, true}) {
        for (const QString& nodeSetting : {QString(), QStringLiteral("false"), QStringLiteral("true")}) {
            Config config = baseConfig();
            config.tun().tunModeItem.enableTun = false;
            config.dns().defaultAllowInsecure = defaultInsecure;
            setProtocolCore(config, ConfigType::Trojan, coreType);
            VmessItem server = baseServer();
            server.configType = ConfigType::Trojan;
            server.streamSecurity = QStringLiteral("tls");
            server.allowInsecure = nodeSetting;
            ClientConfigWriter writer;
            CoreInfo coreInfo;
            coreInfo.type = coreType;
            writer.setRuntimeCoreInfo(coreInfo, QStringLiteral("26.1.23"));
            const auto generated = writer.generateClientConfigs(config, server);
            QVERIFY2(generated.result.success, qPrintable(generated.result.message));
            const bool expected = nodeSetting.isEmpty() ? defaultInsecure : nodeSetting == QStringLiteral("true");
            if (coreType == CoreType::Mihomo) {
                const QJsonObject proxy = generated.primary.root.value(QStringLiteral("proxies")).toArray().at(0).toObject();
                QCOMPARE(proxy.value(QStringLiteral("skip-cert-verify")).toBool(), expected);
            } else {
                const QJsonObject outbound = findObjectByTag(
                    generated.primary.root.value(QStringLiteral("outbounds")).toArray(), QStringLiteral("proxy"));
                const QJsonObject tls = coreType == CoreType::SingBox
                    ? outbound.value(QStringLiteral("tls")).toObject()
                    : outbound.value(QStringLiteral("streamSettings")).toObject().value(QStringLiteral("tlsSettings")).toObject();
                QCOMPARE(tls.value(coreType == CoreType::SingBox
                    ? QStringLiteral("insecure") : QStringLiteral("allowInsecure")).toBool(), expected);
            }
        }
    }
}

void ClientConfigWriterTests::generateXrayConfigRejectsUnsupportedSkippingBeforeWriting()
{
    Config config = legacyConfig(ConfigType::Trojan);
    config.tun().tunModeItem.enableTun = false;
    // The rejection under test needs certificate skipping to be requested: the server leaves
    // allowInsecure unset, so the default decides it, and the default is false since the
    // security review -- spell the true out instead of relying on it.
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.configType = ConfigType::Trojan;
    server.streamSecurity = QStringLiteral("tls");
    ClientConfigWriter writer;
    CoreInfo coreInfo;
    coreInfo.type = CoreType::Xray;
    writer.setRuntimeCoreInfo(coreInfo, QStringLiteral("26.1.31"));
    QTemporaryDir temporaryDirectory;
    QVERIFY(temporaryDirectory.isValid());
    const QString path = temporaryDirectory.filePath(QStringLiteral("runtime.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("existing configuration");
    file.close();
    QVERIFY(!writer.writeClientConfig(config, server, path).success);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArrayLiteral("existing configuration"));
    file.close();
    server.allowInsecure = QStringLiteral("false");
    QVERIFY(writer.generateClientConfigs(config, server).result.success);
    config.dns().defaultAllowInsecure = false;
    server.allowInsecure = QStringLiteral("true");
    const auto generated = writer.generateClientConfigs(config, server);
    QVERIFY(!generated.result.success);
    QVERIFY(generated.primary.root.isEmpty());
    QVERIFY(generated.result.message.contains(QStringLiteral("General settings")));
}

void ClientConfigWriterTests::generateXrayConfigAcceptsTrustedPinsOnModernVersions()
{
    Config config = legacyConfig(ConfigType::Trojan);
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.configType = ConfigType::Trojan;
    server.streamSecurity = QStringLiteral("tls");
    server.allowInsecure = QStringLiteral("true");
    server.certSha = QString(64, QChar('a'));
    ClientConfigWriter writer;
    CoreInfo coreInfo;
    coreInfo.type = CoreType::Xray;
    writer.setRuntimeCoreInfo(coreInfo, QStringLiteral("26.10.10"));
    const auto generated = writer.generateClientConfigs(config, server);
    QVERIFY2(generated.result.success, qPrintable(generated.result.message));
    const QJsonObject tls = findObjectByTag(generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy")).value(QStringLiteral("streamSettings")).toObject().value(QStringLiteral("tlsSettings")).toObject();
    QCOMPARE(tls.value(QStringLiteral("pinnedPeerCertSha256")).toString(), server.certSha);
    QVERIFY(!tls.value(QStringLiteral("allowInsecure")).toBool());
}

void ClientConfigWriterTests::generateXrayConfigKeepsResolvedCoreWhenProtocolPolicyIsEmpty()
{
    Config config = baseConfig();
    config.policy().coreTypeItems.clear();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.configType = ConfigType::Trojan;
    server.streamSecurity = QStringLiteral("tls");
    server.allowInsecure = QStringLiteral("false");
    CoreInfo coreInfo;
    coreInfo.type = CoreType::Xray;
    ClientConfigWriter writer;
    writer.setRuntimeCoreInfo(coreInfo, QStringLiteral("26.3.27"));
    const auto generated = writer.generateClientConfigs(config, server);
    QVERIFY2(generated.result.success, qPrintable(generated.result.message));
    const QJsonObject proxy = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(), QStringLiteral("proxy"));
    QCOMPARE(proxy.value(QStringLiteral("protocol")).toString(), QStringLiteral("trojan"));
    QVERIFY(!proxy.contains(QStringLiteral("type")));
}

void ClientConfigWriterTests::generateClientConfigsUsesWarnSingBoxLogLevelByDefault()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject log = generated.primary.root.value(QStringLiteral("log")).toObject();
    QCOMPARE(log.value(QStringLiteral("level")).toString(), QStringLiteral("warn"));
}

void ClientConfigWriterTests::generateClientConfigsMapsConfiguredSingBoxWarningLogLevel()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.logLevel = QStringLiteral("warning");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject log = generated.primary.root.value(QStringLiteral("log")).toObject();
    QCOMPARE(log.value(QStringLiteral("level")).toString(), QStringLiteral("warn"));
}

void ClientConfigWriterTests::generateClientConfigsWritesTheSingBoxLogFileOnlyWhenLoggingIsEnabled()
{
    // logEnabled used to reach only the Xray config, so turning it on for a sing-box core changed
    // nothing at all. It adds a file now -- and must still leave "disabled" false, because the
    // front end reads the core's output from the process pipe.
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;

    Config quiet = baseConfig();
    quiet.tun().tunModeItem.enableTun = false;
    const QJsonObject quietLog =
        writer.generateClientConfigs(quiet, server).primary.root.value(QStringLiteral("log")).toObject();
    QVERIFY2(!quietLog.contains(QStringLiteral("output")), "logging off must not name a log file");
    QCOMPARE(quietLog.value(QStringLiteral("disabled")).toBool(), false);

    Config logging = baseConfig();
    logging.tun().tunModeItem.enableTun = false;
    logging.logEnabled = true;
    const QJsonObject loggingLog =
        writer.generateClientConfigs(logging, server).primary.root.value(QStringLiteral("log")).toObject();
    QCOMPARE(loggingLog.value(QStringLiteral("output")).toString(), QStringLiteral("singbox.log"));
    QCOMPARE(loggingLog.value(QStringLiteral("disabled")).toBool(), false);
}

void ClientConfigWriterTests::generateClientConfigsWritesTheMihomoLogFileOnlyWhenLoggingIsEnabled()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);

    VmessItem server = baseServer();
    server.coreType = CoreType::Mihomo;

    ClientConfigWriter writer;

    QVERIFY2(!writer.generateClientConfigs(config, server).primary.root.contains(QStringLiteral("log-file")),
             "logging off must not name a log file");

    config.logEnabled = true;
    QCOMPARE(writer.generateClientConfigs(config, server).primary.root.value(QStringLiteral("log-file")).toString(),
             QStringLiteral("mihomo.log"));
}

void ClientConfigWriterTests::validateServerRejectsInvalidXhttpExtraJson()
{
    VmessItem server = baseServer();
    server.network = QStringLiteral("xhttp");
    server.extra = QStringLiteral("[1,2,3]");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        baseConfig(),
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("XHTTP")));
}

void ClientConfigWriterTests::validateServerRejectsInvalidFinalmaskJson()
{
    VmessItem server = baseServer();
    server.finalmask = QStringLiteral("[1,2,3]");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        baseConfig(),
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("Finalmask")));
}

void ClientConfigWriterTests::validateServerRejectsMihomoTcpHttpHeaderType()
{
    Config config = baseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);

    VmessItem server = baseServer();
    server.coreType = CoreType::Mihomo;
    server.network = QStringLiteral("tcp");
    server.headerType = QStringLiteral("http");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        config,
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("headerType")));
}

void ClientConfigWriterTests::validateServerRejectsUnsupportedXrayNetwork()
{
    // appendTransportSettings() understands a fixed set of networks and has no fallback,
    // so an unknown value used to be written out as {"network": "<value>"} with no
    // matching transport settings, and only xray-core would reject it at startup.
    Config config = legacyConfig(ConfigType::VMess);
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.network = QStringLiteral("splithttp");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        config,
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("splithttp")));
}

void ClientConfigWriterTests::validateServerAcceptsSupportedXrayNetworks()
{
    // Positive control for validateServerRejectsUnsupportedXrayNetwork(): every network
    // the generator emits transport settings for must still pass validation.
    const QStringList networks{
        QStringLiteral("tcp"),
        QStringLiteral("ws"),
        QStringLiteral("grpc"),
        QStringLiteral("h2"),
        QStringLiteral("httpupgrade"),
        QStringLiteral("xhttp"),
        QStringLiteral("kcp"),
        QStringLiteral("quic")};

    for (const QString& network : networks) {
        Config config = legacyConfig(ConfigType::VMess);
        config.tun().tunModeItem.enableTun = false;

        VmessItem server = baseServer();
        server.network = network;

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        ClientConfigWriter writer;
        const OperationResult result = writer.writeClientConfig(
            config,
            server,
            tempDir.filePath(QStringLiteral("config.json")));

        QVERIFY2(result.success, qPrintable(QStringLiteral("%1: %2").arg(network, result.message)));
    }
}

void ClientConfigWriterTests::validateServerRejectsUnsupportedXrayConfigType()
{
    // Xray has no outbound generator for TUIC, so validation must reject it instead of
    // falling through to an empty config. Core selection already refuses to pair TUIC
    // with Xray, so this is asserted against the backend contract directly.
    const ICoreBackend* backend = coreBackend(CoreType::Xray);
    QVERIFY(backend != nullptr);

    VmessItem server = baseServer();
    server.configType = ConfigType::TUIC;

    const OperationResult result = backend->validateServer(server);

    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("Xray")));
    QVERIFY2(result.message.contains(QStringLiteral("test")), qPrintable(result.message));
    QVERIFY2(result.message.contains(QStringLiteral("TUIC")), qPrintable(result.message));
}

void ClientConfigWriterTests::validateServerNamesServerProtocolAndCore()
{
    // The refusal has to name all three things the user needs to act on: which server,
    // which protocol, and which core's generator refused it. "The selected server type
    // is not supported" named none of them.
    VmessItem server = baseServer();
    server.configType = ConfigType::Unknown;

    const ICoreBackend* singBoxBackend = coreBackend(CoreType::SingBox);
    QVERIFY(singBoxBackend != nullptr);
    const OperationResult singBoxResult = singBoxBackend->validateServer(server);
    QVERIFY2(!singBoxResult.success, qPrintable(singBoxResult.message));
    QVERIFY2(singBoxResult.message.contains(QStringLiteral("test")), qPrintable(singBoxResult.message));
    QVERIFY2(singBoxResult.message.contains(QStringLiteral("Unknown")), qPrintable(singBoxResult.message));
    QVERIFY2(singBoxResult.message.contains(QStringLiteral("sing-box")), qPrintable(singBoxResult.message));

    server.configType = ConfigType::TUIC;
    const ICoreBackend* mihomoBackend = coreBackend(CoreType::Mihomo);
    QVERIFY(mihomoBackend != nullptr);
    const OperationResult mihomoResult = mihomoBackend->validateServer(server);
    QVERIFY2(!mihomoResult.success, qPrintable(mihomoResult.message));
    QVERIFY2(mihomoResult.message.contains(QStringLiteral("test")), qPrintable(mihomoResult.message));
    QVERIFY2(mihomoResult.message.contains(QStringLiteral("TUIC")), qPrintable(mihomoResult.message));
    QVERIFY2(mihomoResult.message.contains(QStringLiteral("Mihomo")), qPrintable(mihomoResult.message));
}

void ClientConfigWriterTests::generateClientConfigsRefusesUnknownProtocol()
{
    // An Unknown protocol resolves to no core, so generation must fail with the named
    // error and an empty root, never a bare outbound with an empty type for the
    // speed-test batch runner to extract and probe. No core name is given because none
    // could be selected for this protocol.
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.configType = ConfigType::Unknown;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QVERIFY2(!generated.result.success, qPrintable(generated.result.message));
    QVERIFY2(generated.result.message.contains(QStringLiteral("test")), qPrintable(generated.result.message));
    QVERIFY2(generated.result.message.contains(QStringLiteral("Unknown")), qPrintable(generated.result.message));
    QVERIFY(generated.primary.root.isEmpty());
}

void ClientConfigWriterTests::buildClientRootEmitsNoOutboundForUnsupportedProtocol()
{
    // Each backend's root is empty for a protocol it has no outbound for, so no bare
    // outbound (sing-box) or bare proxy (Mihomo) with an empty type is ever emitted.
    // Core selection refuses these pairings before generation, so this is asserted
    // against the backend contract directly, like the Xray validation test above.
    Config config = baseConfig();

    VmessItem server = baseServer();
    server.configType = ConfigType::Unknown;
    const ICoreBackend* singBoxBackend = coreBackend(CoreType::SingBox);
    QVERIFY(singBoxBackend != nullptr);
    QVERIFY(singBoxBackend->buildClientRoot(config, server).isEmpty());

    server.configType = ConfigType::TUIC;
    const ICoreBackend* mihomoBackend = coreBackend(CoreType::Mihomo);
    QVERIFY(mihomoBackend != nullptr);
    QVERIFY(mihomoBackend->buildClientRoot(config, server).isEmpty());

    const ICoreBackend* xrayBackend = coreBackend(CoreType::Xray);
    QVERIFY(xrayBackend != nullptr);
    QVERIFY(xrayBackend->buildClientRoot(config, server).isEmpty());
}

void ClientConfigWriterTests::validateServerIgnoresNetworkForXrayHysteria2()
{
    // Hysteria2 always emits a hysteria transport and never reads `network`, so an
    // otherwise unsupported value must not fail validation. This also pins that Xray is
    // the backend being asked: sing-box rejects "splithttp" outright.
    Config config = legacyConfig(ConfigType::Hysteria2);
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.configType = ConfigType::Hysteria2;
    server.network = QStringLiteral("splithttp");

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ClientConfigWriter writer;
    const OperationResult result = writer.writeClientConfig(
        config,
        server,
        tempDir.filePath(QStringLiteral("config.json")));

    QVERIFY2(result.success, qPrintable(result.message));
}

void ClientConfigWriterTests::generateClientConfigsSetsLegacySniffRouteOnlyWhenEnabled()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.routeOnly = true;
    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject inbound = generated.primary.root.value(QStringLiteral("inbounds")).toArray().at(0).toObject();
    const QJsonObject sniffing = inbound.value(QStringLiteral("sniffing")).toObject();

    QCOMPARE(sniffing.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(sniffing.value(QStringLiteral("routeOnly")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsAddsLegacyFragmentOutboundWhenEnabled()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().enableFragment = true;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("tls");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject fragmentOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("frag-proxy"));

    QCOMPARE(proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                 .value(QStringLiteral("sockopt")).toObject()
                 .value(QStringLiteral("dialerProxy")).toString(),
             QStringLiteral("frag-proxy"));
    QCOMPARE(fragmentOutbound.value(QStringLiteral("protocol")).toString(), QStringLiteral("freedom"));
    const QJsonObject fragmentSettings = fragmentOutbound.value(QStringLiteral("settings")).toObject()
                                             .value(QStringLiteral("fragment")).toObject();
    QCOMPARE(fragmentSettings.value(QStringLiteral("packets")).toString(), QStringLiteral("tlshello"));
    QCOMPARE(fragmentSettings.value(QStringLiteral("length")).toString(), QStringLiteral("100-200"));
    QCOMPARE(fragmentSettings.value(QStringLiteral("interval")).toString(), QStringLiteral("10-20"));
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultAllowInsecureForLegacyTlsWhenServerValueMissing()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("tls");
    server.allowInsecure.clear();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject streamSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject();
    const QJsonObject tlsSettings = streamSettings.value(QStringLiteral("tlsSettings")).toObject();

    QCOMPARE(tlsSettings.value(QStringLiteral("allowInsecure")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultUserAgentForLegacyWebSocketWhenServerValueMissing()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultUserAgent = QStringLiteral("Mozilla/5.0");
    VmessItem server = baseServer();
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject wsSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("wsSettings"))
                                      .toObject();
    const QJsonObject headers = wsSettings.value(QStringLiteral("headers")).toObject();

    QCOMPARE(headers.value(QStringLiteral("User-Agent")).toString(), QStringLiteral("Mozilla/5.0"));
}

void ClientConfigWriterTests::generateClientConfigsUsesFallbackUserAgentForLegacyWebSocketWhenNoValueSpecified()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultUserAgent.clear();
    VmessItem server = baseServer();
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws");
    server.userAgent.clear();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject wsSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("wsSettings"))
                                      .toObject();
    const QJsonObject headers = wsSettings.value(QStringLiteral("headers")).toObject();

    QCOMPARE(
        headers.value(QStringLiteral("User-Agent")).toString(),
        QStringLiteral("mihomo/1.19.28"));
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultUserAgentForLegacyHttpupgradeWhenServerValueMissing()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultUserAgent = QStringLiteral("Mozilla/5.0");
    VmessItem server = baseServer();
    server.network = QStringLiteral("httpupgrade");
    server.path = QStringLiteral("/upgrade");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject httpupgradeSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                               .value(QStringLiteral("httpupgradeSettings"))
                                               .toObject();
    const QJsonObject headers = httpupgradeSettings.value(QStringLiteral("headers")).toObject();

    QCOMPARE(headers.value(QStringLiteral("User-Agent")).toString(), QStringLiteral("Mozilla/5.0"));
}

void ClientConfigWriterTests::generateClientConfigsUsesServerUserAgentBeforeDefaultForLegacyHttpupgrade()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultUserAgent = QStringLiteral("Mozilla/5.0");
    VmessItem server = baseServer();
    server.network = QStringLiteral("httpupgrade");
    server.userAgent = QStringLiteral("CustomUA/1.0");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject httpupgradeSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                               .value(QStringLiteral("httpupgradeSettings"))
                                               .toObject();
    const QJsonObject headers = httpupgradeSettings.value(QStringLiteral("headers")).toObject();

    QCOMPARE(headers.value(QStringLiteral("User-Agent")).toString(), QStringLiteral("CustomUA/1.0"));
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultUserAgentForLegacyTcpHttpWhenServerValueMissing()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultUserAgent = QStringLiteral("Mozilla/5.0");
    VmessItem server = baseServer();
    server.network = QStringLiteral("tcp");
    server.headerType = QStringLiteral("http");
    server.requestHost = QStringLiteral("cdn.example.com");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject requestHeaders = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                         .value(QStringLiteral("tcpSettings")).toObject()
                                         .value(QStringLiteral("header")).toObject()
                                         .value(QStringLiteral("request")).toObject()
                                         .value(QStringLiteral("headers")).toObject();
    const QJsonArray userAgents = requestHeaders.value(QStringLiteral("User-Agent")).toArray();

    QCOMPARE(userAgents.size(), 1);
    QCOMPARE(userAgents.at(0).toString(), QStringLiteral("Mozilla/5.0"));
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultFingerprintForLegacyTlsWhenServerValueMissing()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultFingerprint = QStringLiteral("firefox");
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("tls");
    server.fingerprint.clear();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tlsSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("tlsSettings"))
                                      .toObject();

    QCOMPARE(tlsSettings.value(QStringLiteral("fingerprint")).toString(), QStringLiteral("firefox"));
}

void ClientConfigWriterTests::generateClientConfigsAppliesLegacyFinalmaskOverride()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.network = QStringLiteral("kcp");
    server.headerType = QStringLiteral("wireguard");
    server.path = QStringLiteral("seed-value");
    server.finalmask =
        QStringLiteral("{\"udp\":[{\"type\":\"mkcp-aes128gcm\",\"settings\":{\"password\":\"override\"}}]}");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject finalmask = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("finalmask"))
                                      .toObject();
    const QJsonArray udp = finalmask.value(QStringLiteral("udp")).toArray();

    QCOMPARE(udp.size(), 1);
    QCOMPARE(udp.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("mkcp-aes128gcm"));
    QCOMPARE(
        udp.at(0).toObject().value(QStringLiteral("settings")).toObject().value(QStringLiteral("password")).toString(),
        QStringLiteral("override"));
}

void ClientConfigWriterTests::generateClientConfigsUsesLegacyTlsCertificates()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("tls");
    server.cert = testPemChain();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tlsSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("tlsSettings"))
                                      .toObject();
    const QJsonArray certificates = tlsSettings.value(QStringLiteral("certificates")).toArray();

    QCOMPARE(tlsSettings.value(QStringLiteral("disableSystemRoot")).toBool(), true);
    QCOMPARE(tlsSettings.value(QStringLiteral("allowInsecure")).toBool(), false);
    QVERIFY(tlsSettings.value(QStringLiteral("pinnedPeerCertSha256")).isUndefined());
    QCOMPARE(certificates.size(), 2);
    QCOMPARE(
        certificates.at(0).toObject().value(QStringLiteral("certificate")).toArray().at(1).toString(),
        QStringLiteral("CERT-ONE"));
    QCOMPARE(
        certificates.at(1).toObject().value(QStringLiteral("certificate")).toArray().at(1).toString(),
        QStringLiteral("CERT-TWO"));
}

void ClientConfigWriterTests::generateClientConfigsUsesLegacyPinnedPeerCertSha256()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("tls");
    server.certSha = QStringLiteral("sha256/base64-one,sha256/base64-two");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tlsSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("tlsSettings"))
                                      .toObject();

    QCOMPARE(
        tlsSettings.value(QStringLiteral("pinnedPeerCertSha256")).toString(),
        QStringLiteral("sha256/base64-one,sha256/base64-two"));
    QCOMPARE(tlsSettings.value(QStringLiteral("allowInsecure")).toBool(), false);
}

void ClientConfigWriterTests::generateClientConfigsBuildsLegacySimpleDnsServersAndHosts()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().directDns = QStringLiteral("223.5.5.5");
    config.dns().remoteDns = QStringLiteral("https://dns.google/dns-query");
    config.dns().bootstrapDns = QStringLiteral("119.29.29.29");
    config.dns().domainStrategyForFreedom = QStringLiteral("UseIPv4");
    config.dns().domainStrategyForProxy = QStringLiteral("UseIPv6");
    config.dns().dnsHosts = QStringLiteral("example.com 1.2.3.4");
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("full:cn.example.com")}),
            createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("full:google.com")})};

    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    QCOMPARE(dns.value(QStringLiteral("tag")).toString(), QStringLiteral("dns-module"));

    const QJsonArray servers = dns.value(QStringLiteral("servers")).toArray();
    bool foundDirectServer = false;
    bool foundRemoteServer = false;
    bool foundBootstrapServer = false;
    for (const QJsonValue& value : servers) {
        if (!value.isObject()) {
            continue;
        }

        const QJsonObject serverObject = value.toObject();
        const QJsonArray domains = serverObject.value(QStringLiteral("domains")).toArray();
        if (serverObject.value(QStringLiteral("tag")).toString() == QStringLiteral("direct-dns-1")) {
            QCOMPARE(serverObject.value(QStringLiteral("address")).toString(), QStringLiteral("223.5.5.5"));
            QVERIFY(jsonArrayContainsString(domains, QStringLiteral("full:cn.example.com")));
            QCOMPARE(serverObject.value(QStringLiteral("skipFallback")).toBool(), true);
            foundDirectServer = true;
        }
        if (serverObject.value(QStringLiteral("address")).toString() == QStringLiteral("https://dns.google/dns-query")
            && jsonArrayContainsString(domains, QStringLiteral("full:google.com"))) {
            QCOMPARE(serverObject.value(QStringLiteral("skipFallback")).toBool(), true);
            foundRemoteServer = true;
        }
        if (serverObject.value(QStringLiteral("address")).toString() == QStringLiteral("119.29.29.29")
            && jsonArrayContainsString(domains, QStringLiteral("full:dns.google"))) {
            QCOMPARE(serverObject.value(QStringLiteral("skipFallback")).toBool(), true);
            foundBootstrapServer = true;
        }
    }
    QVERIFY(foundDirectServer);
    QVERIFY(foundRemoteServer);
    QVERIFY(foundBootstrapServer);

    const QJsonObject hosts = dns.value(QStringLiteral("hosts")).toObject();
    QCOMPARE(hosts.value(QStringLiteral("example.com")).toArray().at(0).toString(), QStringLiteral("1.2.3.4"));

    const QJsonArray routingRules = generated.primary.root.value(QStringLiteral("routing")).toObject().value(QStringLiteral("rules")).toArray();
    bool foundDirectDnsRoute = false;
    bool foundDnsFinalRoute = false;
    for (const QJsonValue& value : routingRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("outboundTag")).toString() == QStringLiteral("direct")
            && jsonArrayContainsString(rule.value(QStringLiteral("inboundTag")).toArray(), QStringLiteral("direct-dns-1"))) {
            foundDirectDnsRoute = true;
        }
        if (rule.value(QStringLiteral("outboundTag")).toString() == QStringLiteral("proxy")
            && jsonArrayContainsString(rule.value(QStringLiteral("inboundTag")).toArray(), QStringLiteral("dns-module"))) {
            foundDnsFinalRoute = true;
        }
    }
    QVERIFY(foundDirectDnsRoute);
    QVERIFY(foundDnsFinalRoute);

    const QJsonObject outboundsDirect = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("direct"));
    QCOMPARE(
        outboundsDirect.value(QStringLiteral("settings")).toObject().value(QStringLiteral("domainStrategy")).toString(),
        QStringLiteral("UseIPv4"));

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("targetStrategy")).toString(), QStringLiteral("UseIPv6"));
}

void ClientConfigWriterTests::generateClientConfigsUsesLegacyDirectDnsAsFinalServerForCatchAllDirectRouting()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().directDns = QStringLiteral("223.5.5.5");
    config.dns().remoteDns = QStringLiteral("8.8.8.8");
        config.collection().routingModeId = QStringLiteral("builtin:direct");

    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray servers = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("servers")).toArray();
    bool foundDirectFinalServer = false;
    for (const QJsonValue& value : servers) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject serverObject = value.toObject();
        if (serverObject.value(QStringLiteral("tag")).toString() == QStringLiteral("direct-dns-1")
            && serverObject.value(QStringLiteral("skipFallback")).toBool() == false) {
            foundDirectFinalServer = true;
            break;
        }
    }
    QVERIFY(foundDirectFinalServer);

    const QJsonArray routingRules = generated.primary.root.value(QStringLiteral("routing")).toObject().value(QStringLiteral("rules")).toArray();
    bool foundDnsFinalDirectRoute = false;
    for (const QJsonValue& value : routingRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("outboundTag")).toString() == QStringLiteral("direct")
            && jsonArrayContainsString(rule.value(QStringLiteral("inboundTag")).toArray(), QStringLiteral("dns-module"))) {
            foundDnsFinalDirectRoute = true;
            break;
        }
    }
    QVERIFY(foundDnsFinalDirectRoute);
}

void ClientConfigWriterTests::generateClientConfigsAddsCommonHostsToLegacyDnsHosts()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().addCommonHosts = true;
    config.dns().dnsHosts.clear();

    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject hosts = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("hosts")).toObject();
    QVERIFY(hosts.contains(QStringLiteral("dns.google")));
}

void ClientConfigWriterTests::generateClientConfigsAddsSystemHostsToLegacyDnsHostsWhenEnabled()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString hostsPath = tempDir.filePath(QStringLiteral("hosts"));
    QFile hostsFile(hostsPath);
    QVERIFY(hostsFile.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(hostsFile.write("1.2.3.4 sys.example.com\n") >= 0);
    hostsFile.close();

    QVERIFY(qputenv("SONGBIRD_SYSTEM_HOSTS_PATH", hostsPath.toUtf8()));

    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().addCommonHosts = false;
    config.dns().useSystemHosts = true;
    config.dns().dnsHosts.clear();

    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    qunsetenv("SONGBIRD_SYSTEM_HOSTS_PATH");

    const QJsonObject hosts = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("hosts")).toObject();
    QCOMPARE(hosts.value(QStringLiteral("sys.example.com")).toArray().at(0).toString(), QStringLiteral("1.2.3.4"));
}

void ClientConfigWriterTests::generateClientConfigsAddsLegacyServeStaleAndParallelQueryWhenEnabled()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().serveStale = true;
    config.dns().parallelQuery = true;

    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    QCOMPARE(dns.value(QStringLiteral("serveStale")).toBool(), true);
    QCOMPARE(dns.value(QStringLiteral("enableParallelQuery")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsUsesLegacyRealityMldsa65Verify()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("reality");
    server.publicKey = QStringLiteral("reality-public-key");
    server.mldsa65Verify = QStringLiteral("mldsa65-public-key");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject realitySettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                          .value(QStringLiteral("realitySettings"))
                                          .toObject();

    QCOMPARE(realitySettings.value(QStringLiteral("mldsa65Verify")).toString(), QStringLiteral("mldsa65-public-key"));
}

void ClientConfigWriterTests::generateClientConfigsUsesLegacyRealityPublicKeyField()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("reality");
    server.publicKey = QStringLiteral("reality-public-key");
    server.shortId = QStringLiteral("0123456789abcdef");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject realitySettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                          .value(QStringLiteral("realitySettings"))
                                          .toObject();

    QCOMPARE(realitySettings.value(QStringLiteral("publicKey")).toString(), QStringLiteral("reality-public-key"));
    QVERIFY(realitySettings.value(QStringLiteral("password")).isUndefined());
}

void ClientConfigWriterTests::generateClientConfigsUsesLegacyTlsEchFields()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("tls");
    server.echConfigList = QStringLiteral("ECHCONFIGBASE64");
    server.echForceQuery = QStringLiteral("half");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tlsSettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                      .value(QStringLiteral("tlsSettings"))
                                      .toObject();

    QCOMPARE(tlsSettings.value(QStringLiteral("echConfigList")).toString(), QStringLiteral("ECHCONFIGBASE64"));
    QCOMPARE(tlsSettings.value(QStringLiteral("echForceQuery")).toString(), QStringLiteral("half"));
}

void ClientConfigWriterTests::generateClientConfigsEmitsSingBoxTlsEchFields()
{
    // sing-box 1.13/1.14 outbound TLS carries ECH as a sub-block: enabled plus a config
    // list holding the same base64 ECHConfigList Xray's echConfigList carries. ECH needs
    // TLS 1.3, so the minimum is pinned while a pinned config is present. echForceQuery
    // is an Xray-only mode (none/half/full), not a hostname, so it is not mapped to
    // query_server_name.
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.streamSecurity = QStringLiteral("tls");
    server.echConfigList = QStringLiteral("ECHCONFIGBASE64");
    server.echForceQuery = QStringLiteral("half");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();
    const QJsonObject ech = tls.value(QStringLiteral("ech")).toObject();

    QVERIFY(ech.value(QStringLiteral("enabled")).toBool());
    QCOMPARE(ech.value(QStringLiteral("config")).toArray().size(), 1);
    QCOMPARE(ech.value(QStringLiteral("config")).toArray().at(0).toString(), QStringLiteral("ECHCONFIGBASE64"));
    QCOMPARE(tls.value(QStringLiteral("min_version")).toString(), QStringLiteral("1.3"));
    QVERIFY(!ech.contains(QStringLiteral("query_server_name")));
    QVERIFY(!ech.contains(QStringLiteral("pq_signature_schemes_enabled")));
    QVERIFY(!ech.contains(QStringLiteral("dynamic_record_sizing_disabled")));
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultAllowInsecureForSingBoxTlsWhenServerValueMissing()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.streamSecurity = QStringLiteral("tls");
    server.allowInsecure.clear();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();

    QCOMPARE(tls.value(QStringLiteral("insecure")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsUsesSingBoxTlsCertificates()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.streamSecurity = QStringLiteral("tls");
    server.cert = testPemChain();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();
    const QJsonArray certificates = tls.value(QStringLiteral("certificate")).toArray();

    QCOMPARE(tls.value(QStringLiteral("insecure")).toBool(), false);
    QCOMPARE(certificates.size(), 2);
    QCOMPARE(
        certificates.at(0).toString(),
        QStringLiteral("-----BEGIN CERTIFICATE-----\nCERT-ONE\n-----END CERTIFICATE-----"));
    QCOMPARE(
        certificates.at(1).toString(),
        QStringLiteral("-----BEGIN CERTIFICATE-----\nCERT-TWO\n-----END CERTIFICATE-----"));
}

void ClientConfigWriterTests::generateClientConfigsUsesSingBoxPinnedCertificatePublicKeyHashes()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultAllowInsecure = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.streamSecurity = QStringLiteral("tls");
    server.certSha = QStringLiteral("sha256/base64-one,sha256/base64-two");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();
    const QJsonArray pinnedHashes = tls.value(QStringLiteral("certificate_public_key_sha256")).toArray();

    QCOMPARE(tls.value(QStringLiteral("insecure")).toBool(), false);
    QCOMPARE(pinnedHashes.size(), 2);
    QCOMPARE(pinnedHashes.at(0).toString(), QStringLiteral("base64-one"));
    QCOMPARE(pinnedHashes.at(1).toString(), QStringLiteral("base64-two"));
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultFingerprintForSingBoxTlsWhenServerValueMissing()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultFingerprint = QStringLiteral("firefox");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.streamSecurity = QStringLiteral("tls");
    server.fingerprint.clear();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject utls = proxyOutbound.value(QStringLiteral("tls")).toObject()
                                  .value(QStringLiteral("utls"))
                                  .toObject();

    QCOMPARE(utls.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(utls.value(QStringLiteral("fingerprint")).toString(), QStringLiteral("firefox"));
}

void ClientConfigWriterTests::generateClientConfigsForcesSingBoxRealityTlsInsecureFalse()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.streamSecurity = QStringLiteral("reality");
    server.allowInsecure = QStringLiteral("true");
    server.publicKey = QStringLiteral("abcdefghijklmnopqrstuvwxyzABCDEFG");
    server.shortId = QStringLiteral("0123456789abcdef");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();

    QCOMPARE(tls.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(tls.value(QStringLiteral("insecure")).toBool(), false);
}

void ClientConfigWriterTests::generateClientConfigsUsesDefaultFingerprintForLegacyRealityWhenServerValueMissing()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().defaultFingerprint = QStringLiteral("firefox");
    VmessItem server = baseServer();
    server.streamSecurity = QStringLiteral("reality");
    server.fingerprint.clear();
    server.publicKey = QStringLiteral("abcdefghijklmnopqrstuvwxyzABCDEFG");
    server.shortId = QStringLiteral("0123456789abcdef");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject realitySettings = proxyOutbound.value(QStringLiteral("streamSettings")).toObject()
                                          .value(QStringLiteral("realitySettings"))
                                          .toObject();

    QCOMPARE(realitySettings.value(QStringLiteral("fingerprint")).toString(), QStringLiteral("firefox"));
}

void ClientConfigWriterTests::generateClientConfigsAddsDefaultSingBoxWebSocketEarlyDataHeader()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws?ed=2048");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject transport = proxyOutbound.value(QStringLiteral("transport")).toObject();

    QCOMPARE(transport.value(QStringLiteral("type")).toString(), QStringLiteral("ws"));
    QCOMPARE(transport.value(QStringLiteral("path")).toString(), QStringLiteral("/ws"));
    QCOMPARE(transport.value(QStringLiteral("max_early_data")).toInt(), 2048);
    QCOMPARE(
        transport.value(QStringLiteral("early_data_header_name")).toString(),
        QStringLiteral("Sec-WebSocket-Protocol"));
}

void ClientConfigWriterTests::generateClientConfigsOverridesSingBoxWebSocketEarlyDataHeaderFromEh()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws?eh=X-Ed-Header&ed=1024");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject transport = proxyOutbound.value(QStringLiteral("transport")).toObject();

    QCOMPARE(transport.value(QStringLiteral("path")).toString(), QStringLiteral("/ws?eh=X-Ed-Header"));
    QCOMPARE(transport.value(QStringLiteral("max_early_data")).toInt(), 1024);
    QCOMPARE(
        transport.value(QStringLiteral("early_data_header_name")).toString(),
        QStringLiteral("X-Ed-Header"));
}

void ClientConfigWriterTests::generateClientConfigsOmitsSingBoxNetworkForWebSocketTransport()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    // No `network` field: sing-box reads it as "which networks this outbound
    // may carry", so the old "tcp" here disabled UDP for the node outright
    // ("UDP is not supported by outbound: proxy") even though ws is only the
    // transport. Omitting it is sing-box's tcp+udp default.
    QVERIFY(proxyOutbound.value(QStringLiteral("network")).isUndefined());
    QCOMPARE(proxyOutbound.value(QStringLiteral("transport")).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("ws"));
}

void ClientConfigWriterTests::generateClientConfigsWritesTcpNetworkWhenUdpDisabled()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.udpEnabled = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    // The global UDP switch is the one case that still writes "tcp": that
    // restriction is exactly what the field expresses. This path previously
    // ignored config.udpEnabled entirely.
    QCOMPARE(proxyOutbound.value(QStringLiteral("network")).toString(), QStringLiteral("tcp"));
}

void ClientConfigWriterTests::generateClientConfigsWritesTcpNetworkWhenNodeDeclaresNoUdp()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.udpEnabled = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.network = QStringLiteral("ws");
    server.path = QStringLiteral("/ws");
    server.udpSupported = false;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);
    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    // The subscription declared udp: false for this node; UDP must be
    // rejected at the outbound instead of timing out per application.
    QCOMPARE(proxyOutbound.value(QStringLiteral("network")).toString(), QStringLiteral("tcp"));
}

void ClientConfigWriterTests::generateClientConfigsCreatesTunCompatSingBoxRelayForXray() 
{
    const Config config = tunCompatXrayBaseConfig();
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QCOMPARE(generated.auxiliary.size(), 1);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonArray inbounds = compatRoot.value(QStringLiteral("inbounds")).toArray();
    const QJsonArray outbounds = compatRoot.value(QStringLiteral("outbounds")).toArray();
    const QJsonObject tunInbound = findObjectByTag(inbounds, QStringLiteral("tun-in"));
    const QJsonObject proxyOutbound = findObjectByTag(outbounds, QStringLiteral("proxy"));

    QCOMPARE(tunInbound.value(QStringLiteral("type")).toString(), QStringLiteral("tun"));
    QCOMPARE(tunInbound.value(QStringLiteral("interface_name")).toString(), songbirdTunAdapterName());
    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("socks"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server_port")).toInt(), config.localPort);
}

void ClientConfigWriterTests::generateClientConfigsCreatesTunCompatSingBoxRelayForXrayWithoutLegacyProtect()
{
    Config config = tunCompatXrayBaseConfig();
    config.tun().tunModeItem.enableLegacyProtect = false;
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QCOMPARE(generated.auxiliary.size(), 1);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonArray inbounds = compatRoot.value(QStringLiteral("inbounds")).toArray();
    const QJsonArray outbounds = compatRoot.value(QStringLiteral("outbounds")).toArray();
    const QJsonObject tunInbound = findObjectByTag(inbounds, QStringLiteral("tun-in"));
    const QJsonObject proxyOutbound = findObjectByTag(outbounds, QStringLiteral("proxy"));

    QCOMPARE(tunInbound.value(QStringLiteral("type")).toString(), QStringLiteral("tun"));
    QCOMPARE(tunInbound.value(QStringLiteral("interface_name")).toString(), songbirdTunAdapterName());
    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("socks"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server_port")).toInt(), config.localPort);
}

void ClientConfigWriterTests::generateClientConfigsUsesModernLocalDnsServerForTunCompatSingBoxRelay()
{
    const Config config = tunCompatXrayBaseConfig();
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonObject dns = compatRoot.value(QStringLiteral("dns")).toObject();
    const QJsonArray servers = dns.value(QStringLiteral("servers")).toArray();

    QCOMPARE(servers.size(), 1);

    const QJsonObject localServer = servers.at(0).toObject();
    QCOMPARE(localServer.value(QStringLiteral("tag")).toString(), QStringLiteral("local"));
    QCOMPARE(localServer.value(QStringLiteral("type")).toString(), QStringLiteral("local"));
    QVERIFY(!localServer.contains(QStringLiteral("address")));
    QCOMPARE(dns.value(QStringLiteral("final")).toString(), QStringLiteral("local"));
}

void ClientConfigWriterTests::generateClientConfigsMovesTunCompatSniffToRouteAction()
{
    const Config config = tunCompatXrayBaseConfig();
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonObject tunInbound = findObjectByTag(
        compatRoot.value(QStringLiteral("inbounds")).toArray(),
        QStringLiteral("tun-in"));
    const QJsonArray rules = compatRoot.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    QVERIFY(!tunInbound.contains(QStringLiteral("sniff")));

    bool foundSniffRule = false;
    for (const QJsonValue& value : rules) {
        if (value.toObject().value(QStringLiteral("action")).toString() == QStringLiteral("sniff")) {
            foundSniffRule = true;
            break;
        }
    }

    QVERIFY(foundSniffRule);
}

void ClientConfigWriterTests::generateClientConfigsAddsTunCompatRejectRules()
{
    const Config config = tunCompatXrayBaseConfig();
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonArray rules = compatRoot.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundUdpRejectRule = false;
    bool foundMulticastRejectRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() != QStringLiteral("reject")) {
            continue;
        }

        const QJsonArray ports = rule.value(QStringLiteral("port")).toArray();
        if (!ports.isEmpty()) {
            if (ports.size() == 5
                && ports.at(0).toInt() == 135
                && ports.at(1).toInt() == 137
                && ports.at(2).toInt() == 138
                && ports.at(3).toInt() == 139
                && ports.at(4).toInt() == 5353) {
                foundUdpRejectRule = true;
            }
        }

        const QJsonArray ipCidrs = rule.value(QStringLiteral("ip_cidr")).toArray();
        if (jsonArrayContainsString(ipCidrs, QStringLiteral("224.0.0.0/3"))
            && jsonArrayContainsString(ipCidrs, QStringLiteral("ff00::/8"))) {
            foundMulticastRejectRule = true;
        }
    }

    QVERIFY(foundUdpRejectRule);
    QVERIFY(foundMulticastRejectRule);
}

void ClientConfigWriterTests::generateClientConfigsSplitsTunCompatDnsAndDirectProcessRules()
{
    const Config config = tunCompatXrayBaseConfig();
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonArray rules = compatRoot.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    const QJsonObject dnsHijackRule = findRouteRuleByAction(rules, QStringLiteral("hijack-dns"));
    const QJsonArray dnsProcessNames = dnsHijackRule.value(QStringLiteral("process_name")).toArray();
    QVERIFY(jsonArrayContainsString(dnsProcessNames, QStringLiteral("xray.exe")));
    QVERIFY(!jsonArrayContainsString(dnsProcessNames, QStringLiteral("sing-box.exe")));
    QVERIFY(!jsonArrayContainsString(dnsProcessNames, QStringLiteral("sing-box-client.exe")));

    // Two direct-process rules: the cores keep the exemption on every network (their own UDP would
    // loop back into the tunnel otherwise), the host application is TCP-only so the network check's
    // UDP probe follows the routing rules like any other program's UDP does.
    const QJsonObject coreProcessRule = findRouteRuleByProcessName(rules, QStringLiteral("sing-box.exe"));
    const QJsonArray coreProcessNames = coreProcessRule.value(QStringLiteral("process_name")).toArray();
    QVERIFY(jsonArrayContainsString(coreProcessNames, QStringLiteral("xray.exe")));
    QVERIFY(jsonArrayContainsString(coreProcessNames, QStringLiteral("sing-box-client.exe")));
    QVERIFY(!jsonArrayContainsString(coreProcessNames, QStringLiteral("SongBird.exe")));
    QVERIFY(!coreProcessRule.contains(QStringLiteral("network")));

    const QJsonObject hostProcessRule = findRouteRuleByProcessName(rules, QStringLiteral("SongBird.exe"));
    const QJsonArray hostProcessNames = hostProcessRule.value(QStringLiteral("process_name")).toArray();
    QVERIFY(jsonArrayContainsString(hostProcessNames, QStringLiteral("SongBird.exe")));
    QVERIFY(!jsonArrayContainsString(hostProcessNames, QStringLiteral("sing-box.exe")));
    QCOMPARE(hostProcessRule.value(QStringLiteral("network")).toArray(), QJsonArray{QStringLiteral("tcp")});
}

void ClientConfigWriterTests::generateClientConfigsAddsPrivateAddressDirectRuleForTunCompatRelay()
{
    const Config config = tunCompatXrayBaseConfig();
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject compatRoot = generated.auxiliary.constFirst().root;
    const QJsonArray rules = compatRoot.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundPrivateDirectRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("direct")
            && rule.value(QStringLiteral("ip_is_private")).toBool()) {
            foundPrivateDirectRule = true;
            break;
        }
    }

    QVERIFY(foundPrivateDirectRule);
}

void ClientConfigWriterTests::generateClientConfigsAddsTunRoutePackForNativeSingBoxCore()
{
    const Config config = baseConfig();
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject route = generated.primary.root.value(QStringLiteral("route")).toObject();
    const QJsonObject tunInbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("inbounds")).toArray(),
        QStringLiteral("tun-in"));
    const QJsonArray rules = route.value(QStringLiteral("rules")).toArray();

    QCOMPARE(tunInbound.value(QStringLiteral("interface_name")).toString(), songbirdTunAdapterName());
    QCOMPARE(route.value(QStringLiteral("auto_detect_interface")).toBool(), true);

    bool foundUdpRejectRule = false;
    bool foundDnsHijackRule = false;
    bool foundDirectProcessRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("reject")
            && rule.value(QStringLiteral("port")).toArray().size() == 5) {
            foundUdpRejectRule = true;
        }
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("hijack-dns")
            && jsonArrayContainsString(rule.value(QStringLiteral("process_name")).toArray(), QStringLiteral("xray.exe"))) {
            foundDnsHijackRule = true;
        }
        if (rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("direct")
            && jsonArrayContainsString(rule.value(QStringLiteral("process_name")).toArray(), QStringLiteral("sing-box.exe"))) {
            foundDirectProcessRule = true;
        }
    }

    QVERIFY(foundUdpRejectRule);
    QVERIFY(foundDnsHijackRule);
    QVERIFY(foundDirectProcessRule);
}

void ClientConfigWriterTests::generateClientConfigsAddsPrivateAddressDirectRuleForSingBoxCore()
{
    Config config = baseConfig();
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    int locationProbeIndex = -1;
    int privateDirectIndex = -1;
    for (int i = 0; i < rules.size(); ++i) {
        const QJsonObject rule = rules.at(i).toObject();
        if (jsonArrayContainsString(rule.value(QStringLiteral("inbound")).toArray(), QStringLiteral("location-probe"))
            && rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("proxy")) {
            locationProbeIndex = i;
        }
        if (rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("direct")
            && rule.value(QStringLiteral("ip_is_private")).toBool()) {
            privateDirectIndex = i;
        }
    }

    QVERIFY(locationProbeIndex >= 0);
    QVERIFY(privateDirectIndex >= 0);
    QVERIFY(locationProbeIndex < privateDirectIndex);
}

void ClientConfigWriterTests::generateClientConfigsUsesDirectIcmpRoutingForNativeSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.icmpRouting = QStringLiteral("direct");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundDirectIcmpRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("direct")
            && ruleHasNetwork(rule, QStringLiteral("icmp"))) {
            foundDirectIcmpRule = true;
            break;
        }
    }

    QVERIFY(foundDirectIcmpRule);
}

void ClientConfigWriterTests::generateClientConfigsUsesRejectIcmpRoutingForNativeSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.icmpRouting = QStringLiteral("drop");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundRejectIcmpRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("reject")
            && rule.value(QStringLiteral("method")).toString() == QStringLiteral("drop")
            && ruleHasNetwork(rule, QStringLiteral("icmp"))) {
            foundRejectIcmpRule = true;
            break;
        }
    }

    QVERIFY(foundRejectIcmpRule);
}

void ClientConfigWriterTests::generateClientConfigsIgnoresInvalidIcmpRoutingForNativeSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.icmpRouting = QStringLiteral("bogus");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundIcmpRule = false;
    for (const QJsonValue& value : rules) {
        if (ruleHasNetwork(value.toObject(), QStringLiteral("icmp"))) {
            foundIcmpRule = true;
            break;
        }
    }

    QVERIFY(!foundIcmpRule);
}

void ClientConfigWriterTests::generateClientConfigsUsesDirectUdpRoutingWhenConfiguredForNativeSingBoxCore()
{
    Config config = baseConfig();
    // "direct" is no longer the default: TUN mode with UDP pinned to direct leaked the real
    // public address through WebRTC and QUIC, so the policy has to be asked for now.
    config.tun().tunModeItem.udpRouting = QStringLiteral("direct");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundDirectUdpRule = false;
    for (const QJsonValue& value : rules) {
        if (isDefaultDirectUdpRule(value.toObject())) {
            foundDirectUdpRule = true;
            break;
        }
    }

    QVERIFY(foundDirectUdpRule);
}

void ClientConfigWriterTests::generateClientConfigsIgnoresRuleUdpRoutingForNativeSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.udpRouting = QStringLiteral("rule");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundDirectUdpRule = false;
    for (const QJsonValue& value : rules) {
        if (isDefaultDirectUdpRule(value.toObject())) {
            foundDirectUdpRule = true;
            break;
        }
    }

    QVERIFY(!foundDirectUdpRule);
}

namespace {

QJsonObject singBoxTunInbound(const QJsonObject& root)
{
    return findObjectByTag(root.value(QStringLiteral("inbounds")).toArray(), QStringLiteral("tun-in"));
}

QStringList jsonStrings(const QJsonValue& value)
{
    QStringList strings;
    for (const QJsonValue& item : value.toArray()) {
        strings.append(item.toString());
    }
    return strings;
}

} // namespace

void ClientConfigWriterTests::generateClientConfigsOmitsTunRouteExcludeAddressByDefault()
{
    // Excluding a subnet also stops its DNS from being hijacked, so nothing is excluded unless the
    // user asked for it -- the same default v2rayN and clash-verge-rev ship.
    Config config = baseConfig();
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject tunInbound = singBoxTunInbound(generated.primary.root);
    QCOMPARE(tunInbound.value(QStringLiteral("type")).toString(), QStringLiteral("tun"));
    QVERIFY(!tunInbound.contains(QStringLiteral("route_exclude_address")));
}

void ClientConfigWriterTests::generateClientConfigsWritesSingBoxTunRouteExcludeAddress()
{
    Config config = baseConfig();
    config.tun().tunModeItem.routeExcludeAddress = QStringList{
        QStringLiteral("192.168.0.0/16"),
        QStringLiteral(" 10.1.2.3/8 "),
        QStringLiteral("not-a-cidr"),
        QStringLiteral("fd00::/8"),
        QStringLiteral("192.168.0.0/16")};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject tunInbound = singBoxTunInbound(generated.primary.root);
    QCOMPARE(jsonStrings(tunInbound.value(QStringLiteral("route_exclude_address"))),
             (QStringList{QStringLiteral("192.168.0.0/16"),
                          QStringLiteral("10.0.0.0/8"),
                          QStringLiteral("fd00::/8")}));
}

void ClientConfigWriterTests::generateClientConfigsWritesTunRouteExcludeAddressInXrayTunSidecar()
{
    // Xray has no TUN of its own; the adapter belongs to the auxiliary sing-box process, so the
    // exclusion has to land there for the three cores to behave the same.
    Config config = tunCompatXrayBaseConfig();
    config.tun().tunModeItem.routeExcludeAddress = QStringList{QStringLiteral("192.168.1.0/24")};
    const VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QCOMPARE(generated.auxiliary.size(), 1);
    const QJsonObject tunInbound = singBoxTunInbound(generated.auxiliary.constFirst().root);
    QCOMPARE(jsonStrings(tunInbound.value(QStringLiteral("route_exclude_address"))),
             QStringList{QStringLiteral("192.168.1.0/24")});
}

void ClientConfigWriterTests::generateClientConfigsWritesMihomoTunRouteExcludeAddress()
{
    Config config = baseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);
    config.tun().tunModeItem.routeExcludeAddress = QStringList{QStringLiteral("172.16.0.0/12")};
    VmessItem server = baseServer();
    server.coreType = CoreType::Mihomo;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject tun = generated.primary.root.value(QStringLiteral("tun")).toObject();
    QCOMPARE(jsonStrings(tun.value(QStringLiteral("route-exclude-address"))),
             QStringList{QStringLiteral("172.16.0.0/12")});
}

void ClientConfigWriterTests::generateClientConfigsSkipsTunRouteExcludeAddressWithoutAutoRoute()
{
    // Without auto route the core does not own the routing table, so there is nothing to exclude
    // from; the saved list is kept but not emitted.
    Config config = baseConfig();
    config.tun().tunModeItem.autoRoute = false;
    config.tun().tunModeItem.routeExcludeAddress = QStringList{QStringLiteral("192.168.0.0/16")};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet singBox = writer.generateClientConfigs(config, server);
    QVERIFY(!singBoxTunInbound(singBox.primary.root).contains(QStringLiteral("route_exclude_address")));

    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);
    server.coreType = CoreType::Mihomo;
    const ClientConfigWriter::GeneratedConfigSet mihomo = writer.generateClientConfigs(config, server);
    QVERIFY(!mihomo.primary.root.value(QStringLiteral("tun")).toObject().contains(
        QStringLiteral("route-exclude-address")));
}

void ClientConfigWriterTests::generateClientConfigsKeepsDirectUdpRuleBeforeUserRoutingRules()
{
    Config config = baseConfig();
    config.tun().tunModeItem.udpRouting = QStringLiteral("direct");
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                {},
                {},
                {},
                QStringLiteral("0-65535"))};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    int defaultUdpRuleIndex = -1;
    int catchAllProxyRuleIndex = -1;
    for (int i = 0; i < rules.size(); ++i) {
        const QJsonObject rule = rules.at(i).toObject();
        if (rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("proxy")
            && jsonArrayContainsString(rule.value(QStringLiteral("port_range")).toArray(), QStringLiteral("0:65535"))) {
            catchAllProxyRuleIndex = i;
        }
        if (isDefaultDirectUdpRule(rule)) {
            defaultUdpRuleIndex = i;
        }
    }

    QVERIFY(defaultUdpRuleIndex >= 0);
    QVERIFY(catchAllProxyRuleIndex >= 0);
    QVERIFY(defaultUdpRuleIndex < catchAllProxyRuleIndex);
}

void ClientConfigWriterTests::generateClientConfigsDefaultsTunInboundToIpv4OnlyWhenIpv6AddressNotEnabled()
{
    const Config config = baseConfig();
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject tunInbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("inbounds")).toArray(),
        QStringLiteral("tun-in"));
    const QJsonArray addresses = tunInbound.value(QStringLiteral("address")).toArray();

    QCOMPARE(addresses.size(), 1);
    QCOMPARE(addresses.at(0).toString(), QStringLiteral("172.18.0.1/30"));
}

void ClientConfigWriterTests::generateClientConfigsUsesServerMuxOverrideToDisableMultiplex()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = true;
    VmessItem server = baseServer();
    server.muxEnabled = false;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    // Disabled mux is omitted entirely: settings.multiplex has no enabled
    // key, and the old top-level mux object is ignored by current Xray.
    QVERIFY(!proxyOutbound.contains(QStringLiteral("mux")));
    const QJsonObject settings = proxyOutbound.value(QStringLiteral("settings")).toObject();
    QVERIFY(!settings.contains(QStringLiteral("multiplex")));
}

void ClientConfigWriterTests::generateClientConfigsUsesServerMuxOverrideToEnableMultiplex()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = false;
    VmessItem server = baseServer();
    server.muxEnabled = true;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    QVERIFY(!proxyOutbound.contains(QStringLiteral("mux")));
    const QJsonObject settings = proxyOutbound.value(QStringLiteral("settings")).toObject();
    const QJsonObject multiplex = settings.value(QStringLiteral("multiplex")).toObject();
    QCOMPARE(multiplex.value(QStringLiteral("concurrency")).toInt(), 8);
}

void ClientConfigWriterTests::generateClientConfigsEmitsFlatXrayOutboundSettings()
{
    // Xray v26.12.22 rejects nested settings.vnext / settings.servers; the
    // flat form (address/port/credentials directly in settings) is the only
    // shape emitted, for every protocol that used to nest.
    const struct {
        ConfigType type;
        const char* protocol;
    } cases[] = {
        {ConfigType::VMess, "vmess"},
        {ConfigType::VLESS, "vless"},
        {ConfigType::Trojan, "trojan"},
        {ConfigType::Shadowsocks, "shadowsocks"},
        {ConfigType::Socks, "socks"},
        {ConfigType::HTTP, "http"},
    };
    for (const auto& testCase : cases) {
        Config config = legacyConfig(testCase.type);
        config.tun().tunModeItem.enableTun = false;
        VmessItem server = baseServer();
        server.configType = testCase.type;
        server.flow = QStringLiteral("xtls-rprx-vision");

        ClientConfigWriter writer;
        const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);
        const QJsonObject proxyOutbound = findObjectByTag(
            generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
            QStringLiteral("proxy"));
        QCOMPARE(proxyOutbound.value(QStringLiteral("protocol")).toString(),
                 QString::fromLatin1(testCase.protocol));
        const QJsonObject settings = proxyOutbound.value(QStringLiteral("settings")).toObject();
        QVERIFY2(!settings.contains(QStringLiteral("vnext")), testCase.protocol);
        QVERIFY2(!settings.contains(QStringLiteral("servers")), testCase.protocol);
        QCOMPARE(settings.value(QStringLiteral("address")).toString(), server.address);
        QCOMPARE(settings.value(QStringLiteral("port")).toInt(), server.port);
        if (testCase.type == ConfigType::VMess || testCase.type == ConfigType::VLESS) {
            QCOMPARE(settings.value(QStringLiteral("id")).toString(), server.id);
            QVERIFY(!settings.contains(QStringLiteral("alterId")));
            QVERIFY(!settings.contains(QStringLiteral("packetEncoding")));
        }
        if (testCase.type == ConfigType::Trojan) {
            QCOMPARE(settings.value(QStringLiteral("password")).toString(), server.id);
            QVERIFY(!settings.contains(QStringLiteral("flow")));
        }
    }
}

void ClientConfigWriterTests::generateClientConfigsUsesConfiguredSingBoxMultiplexProtocol()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = true;
    config.mux4SboxProtocol = QStringLiteral("yamux");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject multiplex = proxyOutbound.value(QStringLiteral("multiplex")).toObject();

    QCOMPARE(multiplex.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(multiplex.value(QStringLiteral("protocol")).toString(), QStringLiteral("yamux"));
    QCOMPARE(multiplex.value(QStringLiteral("max_connections")).toInt(), 8);
}

void ClientConfigWriterTests::generateClientConfigsUsesConfiguredSingBoxMultiplexMaxConnectionsAndPadding()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = true;
    config.mux4SboxProtocol = QStringLiteral("yamux");
    config.mux4SboxMaxConnections = 3;
    config.mux4SboxPadding = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject multiplex = proxyOutbound.value(QStringLiteral("multiplex")).toObject();

    QCOMPARE(multiplex.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(multiplex.value(QStringLiteral("protocol")).toString(), QStringLiteral("yamux"));
    QCOMPARE(multiplex.value(QStringLiteral("max_connections")).toInt(), 3);
    QCOMPARE(multiplex.value(QStringLiteral("padding")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsUsesServerMuxOverrideToDisableSingBoxMultiplex()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = true;
    config.mux4SboxProtocol = QStringLiteral("yamux");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.muxEnabled = false;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    QVERIFY(proxyOutbound.value(QStringLiteral("multiplex")).isUndefined());
}

void ClientConfigWriterTests::generateClientConfigsUsesServerMuxOverrideToEnableSingBoxMultiplex()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = false;
    config.mux4SboxProtocol = QStringLiteral("yamux");
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.muxEnabled = true;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QJsonObject multiplex = proxyOutbound.value(QStringLiteral("multiplex")).toObject();

    QCOMPARE(multiplex.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(multiplex.value(QStringLiteral("protocol")).toString(), QStringLiteral("yamux"));
    QCOMPARE(multiplex.value(QStringLiteral("max_connections")).toInt(), 8);
}

void ClientConfigWriterTests::generateClientConfigsSkipsSingBoxMultiplexWhenConfiguredProtocolEmpty()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.muxEnabled = true;
    config.mux4SboxProtocol.clear();
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));

    QVERIFY(proxyOutbound.value(QStringLiteral("multiplex")).isUndefined());
}

void ClientConfigWriterTests::generateClientConfigsAddsSingBoxCacheFileExperimentalWhenEnabled()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().enableCacheFile4Sbox = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject experimental = generated.primary.root.value(QStringLiteral("experimental")).toObject();
    const QJsonObject cacheFile = experimental.value(QStringLiteral("cache_file")).toObject();

    QCOMPARE(cacheFile.value(QStringLiteral("enabled")).toBool(), true);
    // Regenerable runtime state: under runtimeDirectory(), never beside
    // the executable where a portable install may be read-only or synced.
    QCOMPARE(cacheFile.value(QStringLiteral("path")).toString(),
        QDir(AppPaths::runtimeDirectory()).filePath(QStringLiteral("cache.db")));
}

void ClientConfigWriterTests::generateClientConfigsEmbedsControlEndpointPerCore()
{
    const LoopbackControlEndpoint::Endpoint endpoint{19090, QStringLiteral("test-secret")};
    const auto rootForCore = [&endpoint](CoreType coreType) {
        Config config = baseConfig();
        config.tun().tunModeItem.enableTun = false;
        config.dns().enableCacheFile4Sbox = true;
        // The writer only embeds the endpoint when something polls it (a
        // rendered group, or realtime traffic in fixed mode); without
        // either it deliberately renders no control API at all.
        config.ui().showRealtimeTraffic = true;
        setProtocolCore(config, ConfigType::VMess, coreType);
        VmessItem server = baseServer();
        server.coreType = coreType;
        ClientConfigWriter writer;
        writer.setExistingCoreTypes({coreType});
        return writer.generateClientConfigs(config, server, std::nullopt, endpoint).primary.root;
    };

    const QJsonObject singBox = rootForCore(CoreType::SingBox);
    const QJsonObject experimental = singBox.value(QStringLiteral("experimental")).toObject();
    const QJsonObject clashApi = experimental.value(QStringLiteral("clash_api")).toObject();
    QCOMPARE(clashApi.value(QStringLiteral("external_controller")).toString(),
        QStringLiteral("127.0.0.1:19090"));
    QCOMPARE(clashApi.value(QStringLiteral("secret")).toString(), QStringLiteral("test-secret"));
    // The API joins cache_file under experimental instead of replacing it.
    QCOMPARE(experimental.value(QStringLiteral("cache_file")).toObject()
                 .value(QStringLiteral("enabled")).toBool(),
        true);

    const QJsonObject mihomo = rootForCore(CoreType::Mihomo);
    QCOMPARE(mihomo.value(QStringLiteral("external-controller")).toString(),
        QStringLiteral("127.0.0.1:19090"));
    QCOMPARE(mihomo.value(QStringLiteral("secret")).toString(), QStringLiteral("test-secret"));

    // Xray has no control API: the endpoint is ignored, not approximated
    // with another core's spelling.
    const QJsonObject xray = rootForCore(CoreType::Xray);
    QVERIFY(!xray.contains(QStringLiteral("external-controller")));
    QVERIFY(!xray.contains(QStringLiteral("secret")));
    QVERIFY(!xray.value(QStringLiteral("experimental")).toObject()
                 .contains(QStringLiteral("clash_api")));
}

void ClientConfigWriterTests::generateClientConfigsWithoutControlEndpointIsUnchangedOnEveryCore()
{
    // No endpoint (or an invalid one) must render exactly what the writer
    // rendered before the endpoint existed, on every core; a valid
    // endpoint on xray is likewise a no-op. The comparison is root against
    // root, so any stray key the endpoint path left behind fails here.
    const LoopbackControlEndpoint::Endpoint endpoint{19090, QStringLiteral("test-secret")};
    const LoopbackControlEndpoint::Endpoint invalidEndpoint{0, QString()};
    for (const CoreType coreType : {CoreType::SingBox, CoreType::Mihomo, CoreType::Xray}) {
        Config config = baseConfig();
        config.tun().tunModeItem.enableTun = false;
        setProtocolCore(config, ConfigType::VMess, coreType);
        VmessItem server = baseServer();
        server.coreType = coreType;
        ClientConfigWriter writer;
        writer.setExistingCoreTypes({coreType});

        const QJsonObject withoutEndpoint =
            writer.generateClientConfigs(config, server).primary.root;
        QVERIFY(!withoutEndpoint.isEmpty());
        QCOMPARE(writer.generateClientConfigs(config, server, std::nullopt, std::nullopt)
                     .primary.root,
            withoutEndpoint);
        QCOMPARE(writer.generateClientConfigs(config, server, std::nullopt, invalidEndpoint)
                     .primary.root,
            withoutEndpoint);
        if (coreType == CoreType::Xray) {
            QCOMPARE(writer.generateClientConfigs(config, server, std::nullopt, endpoint)
                         .primary.root,
                withoutEndpoint);
        }
    }
}

void ClientConfigWriterTests::generateClientConfigsBuildsSimpleDnsPackForSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().directDns = QStringLiteral("https://dns.alidns.com/dns-query");
    config.dns().remoteDns = QStringLiteral("https://dns.google/dns-query");
    config.dns().bootstrapDns = QStringLiteral("223.5.5.5");
    config.dns().domainStrategyForFreedom = QStringLiteral("UseIPv4");
    config.dns().domainStrategyForProxy = QStringLiteral("UseIPv6");
    config.dns().dnsHosts = QStringLiteral("example.com 1.2.3.4\nfull:full.example.com 5.6.7.8");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonArray servers = dns.value(QStringLiteral("servers")).toArray();
    const QJsonObject localDns = findObjectByTag(servers, QStringLiteral("local_local"));
    const QJsonObject directDns = findObjectByTag(servers, QStringLiteral("direct_dns"));
    const QJsonObject remoteDns = findObjectByTag(servers, QStringLiteral("remote_dns"));
    const QJsonObject hostsDns = findObjectByTag(servers, QStringLiteral("hosts_dns"));

    QCOMPARE(localDns.value(QStringLiteral("type")).toString(), QStringLiteral("udp"));
    QCOMPARE(localDns.value(QStringLiteral("server")).toString(), QStringLiteral("223.5.5.5"));
    QCOMPARE(directDns.value(QStringLiteral("type")).toString(), QStringLiteral("https"));
    QCOMPARE(directDns.value(QStringLiteral("server")).toString(), QStringLiteral("dns.alidns.com"));
    QCOMPARE(directDns.value(QStringLiteral("path")).toString(), QStringLiteral("/dns-query"));
    QCOMPARE(directDns.value(QStringLiteral("domain_resolver")).toString(), QStringLiteral("hosts_dns"));
    QCOMPARE(remoteDns.value(QStringLiteral("type")).toString(), QStringLiteral("https"));
    QCOMPARE(remoteDns.value(QStringLiteral("server")).toString(), QStringLiteral("dns.google"));
    QCOMPARE(remoteDns.value(QStringLiteral("path")).toString(), QStringLiteral("/dns-query"));
    QCOMPARE(remoteDns.value(QStringLiteral("detour")).toString(), QStringLiteral("proxy"));
    QCOMPARE(remoteDns.value(QStringLiteral("domain_resolver")).toString(), QStringLiteral("hosts_dns"));
    QCOMPARE(hostsDns.value(QStringLiteral("type")).toString(), QStringLiteral("hosts"));
    const QJsonObject predefined = hostsDns.value(QStringLiteral("predefined")).toObject();
    QCOMPARE(predefined.value(QStringLiteral("example.com")).toArray().at(0).toString(), QStringLiteral("1.2.3.4"));
    QCOMPARE(predefined.value(QStringLiteral("full.example.com")).toArray().at(0).toString(), QStringLiteral("5.6.7.8"));

    const QJsonArray dnsRules = dns.value(QStringLiteral("rules")).toArray();
    const QJsonObject hostsRule = findDnsRuleByServer(dnsRules, QStringLiteral("hosts_dns"));
    const QJsonObject directRule = findDnsRuleByServer(dnsRules, QStringLiteral("direct_dns"));
    const QJsonObject remoteRule = findDnsRuleByServer(dnsRules, QStringLiteral("remote_dns"));
    // Letting the hosts table answer is expressed as a plain exact-domain list. Neither of the two
    // version-specific spellings can be used: `ip_accept_any` is a response match field that 1.14
    // rejects outright, and its 1.14 replacement `preferred_by` is an unknown field to 1.13. Every
    // key in a hosts table is a concrete domain, so the `domain` list says the same thing on both.
    QVERIFY(hostsRule.value(QStringLiteral("preferred_by")).isUndefined());
    QVERIFY(hostsRule.value(QStringLiteral("ip_accept_any")).isUndefined());
    QCOMPARE(hostsRule.value(QStringLiteral("server")).toString(), QStringLiteral("hosts_dns"));
    const QJsonArray hostsRuleDomains = hostsRule.value(QStringLiteral("domain")).toArray();
    QVERIFY(jsonArrayContainsString(hostsRuleDomains, QStringLiteral("example.com")));
    QVERIFY(jsonArrayContainsString(hostsRuleDomains, QStringLiteral("full.example.com")));
    QCOMPARE(directRule.value(QStringLiteral("clash_mode")).toString(), QStringLiteral("Direct"));
    QCOMPARE(remoteRule.value(QStringLiteral("clash_mode")).toString(), QStringLiteral("Global"));
    // sing-box 1.14 dropped `strategy` as a DNS rule action option, so the two per-mode strategies
    // collapse into one global default. The proxy strategy wins because `final` uses that path.
    QVERIFY(directRule.value(QStringLiteral("strategy")).isUndefined());
    QVERIFY(remoteRule.value(QStringLiteral("strategy")).isUndefined());
    QCOMPARE(dns.value(QStringLiteral("strategy")).toString(), QStringLiteral("ipv6_only"));
    QVERIFY(dns.value(QStringLiteral("independent_cache")).isUndefined());
    QCOMPARE(dns.value(QStringLiteral("final")).toString(), QStringLiteral("remote_dns"));

    const QJsonObject resolver = generated.primary.root.value(QStringLiteral("route")).toObject()
                                     .value(QStringLiteral("default_domain_resolver"))
                                     .toObject();
    QCOMPARE(resolver.value(QStringLiteral("server")).toString(), QStringLiteral("direct_dns"));
    QCOMPARE(resolver.value(QStringLiteral("strategy")).toString(), QStringLiteral("ipv4_only"));

    const QJsonArray routeRules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();
    bool foundHostsResolveRule = false;
    for (const QJsonValue& value : routeRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("resolve")
            && jsonArrayContainsString(rule.value(QStringLiteral("domain")).toArray(), QStringLiteral("example.com"))
            && jsonArrayContainsString(rule.value(QStringLiteral("domain")).toArray(), QStringLiteral("full.example.com"))) {
            foundHostsResolveRule = true;
            break;
        }
    }

    QVERIFY(foundHostsResolveRule);
}

void ClientConfigWriterTests::generateClientConfigsUsesDirectDnsAsFinalServerForCatchAllDirectRouting()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
        config.collection().routingModeId = QStringLiteral("builtin:direct");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    QCOMPARE(dns.value(QStringLiteral("final")).toString(), QStringLiteral("direct_dns"));
}

void ClientConfigWriterTests::generateClientConfigsAddsSingBoxFakeDnsServerAndCacheStorageWhenEnabled()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().enableCacheFile4Sbox = true;
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonObject fakeDns = findObjectByTag(dns.value(QStringLiteral("servers")).toArray(), QStringLiteral("fake_dns"));
    QCOMPARE(fakeDns.value(QStringLiteral("type")).toString(), QStringLiteral("fakeip"));

    bool foundFakeDnsRule = false;
    for (const QJsonValue& value : dns.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("server")).toString() == QStringLiteral("fake_dns")
            && rule.value(QStringLiteral("query_type")).toArray().size() == 2
            && rule.value(QStringLiteral("rewrite_ttl")).toInt() == 1) {
            foundFakeDnsRule = true;
            break;
        }
    }
    QVERIFY(foundFakeDnsRule);

    const QJsonObject cacheFile = generated.primary.root.value(QStringLiteral("experimental"))
                                      .toObject()
                                      .value(QStringLiteral("cache_file"))
                                      .toObject();
    QCOMPARE(cacheFile.value(QStringLiteral("store_fakeip")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsNamesCustomDnsObjectServerAsDefaultResolver()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().remoteDns = QStringLiteral(
        "{\"servers\":[{\"tag\":\"custom_remote\",\"type\":\"udp\",\"server\":\"8.8.8.8\"}],\"final\":\"custom_remote\"}");
    config.dns().dnsHosts = QStringLiteral("example.com 1.2.3.4");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonArray dnsServers = dns.value(QStringLiteral("servers")).toArray();
    QCOMPARE(findObjectByTag(dnsServers, QStringLiteral("custom_remote"))
                 .value(QStringLiteral("server"))
                 .toString(),
             QStringLiteral("8.8.8.8"));

    // A custom object replaces the whole `dns` section, so the only tags that exist are the ones it
    // declares -- and the default resolver still has to name one of them. Naming none is a hard
    // start failure for sing-box whenever the section carries more than one server.
    const QJsonObject route = generated.primary.root.value(QStringLiteral("route")).toObject();
    const QString resolverTag = route.value(QStringLiteral("default_domain_resolver"))
                                    .toObject()
                                    .value(QStringLiteral("server"))
                                    .toString();
    QCOMPARE(resolverTag, QStringLiteral("custom_remote"));
    QVERIFY(!findObjectByTag(dnsServers, resolverTag).isEmpty());

    bool foundHostsResolveRule = false;
    for (const QJsonValue& value : route.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("resolve")
            && jsonArrayContainsString(rule.value(QStringLiteral("domain")).toArray(), QStringLiteral("example.com"))) {
            foundHostsResolveRule = true;
            break;
        }
    }
    QVERIFY(!foundHostsResolveRule);
}

void ClientConfigWriterTests::generateClientConfigsKeepsDefaultResolverWhenDirectDnsIsCleared()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().directDns.clear();

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray dnsServers = generated.primary.root.value(QStringLiteral("dns"))
                                      .toObject()
                                      .value(QStringLiteral("servers"))
                                      .toArray();
    // Clearing the direct DNS is a state the settings page can reach, and it used to drop the
    // default resolver along with it -- which is exactly what makes sing-box refuse to start.
    QVERIFY(dnsServers.size() > 1);
    QVERIFY(findObjectByTag(dnsServers, QStringLiteral("direct_dns")).isEmpty());

    const QString resolverTag = generated.primary.root.value(QStringLiteral("route"))
                                    .toObject()
                                    .value(QStringLiteral("default_domain_resolver"))
                                    .toObject()
                                    .value(QStringLiteral("server"))
                                    .toString();
    QVERIFY(!resolverTag.isEmpty());
    QVERIFY(!findObjectByTag(dnsServers, resolverTag).isEmpty());
}

void ClientConfigWriterTests::generateClientConfigsAddsProxyServerDnsServerAndResolverToProxyOutbound()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().proxyServerDns = QStringLiteral("https://1.1.1.1/dns-query");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray dnsServers = generated.primary.root.value(QStringLiteral("dns"))
                                      .toObject()
                                      .value(QStringLiteral("servers"))
                                      .toArray();
    const QJsonObject proxyServerDns = findObjectByTag(dnsServers, QStringLiteral("proxy_server_dns"));
    QCOMPARE(proxyServerDns.value(QStringLiteral("type")).toString(), QStringLiteral("https"));
    QCOMPARE(proxyServerDns.value(QStringLiteral("server")).toString(), QStringLiteral("1.1.1.1"));
    QCOMPARE(proxyServerDns.value(QStringLiteral("path")).toString(), QStringLiteral("/dns-query"));

    // The node's own hostname has to be resolved before the node can be dialled, so it can never go
    // through the proxy. The proxy outbound names this server explicitly rather than leaning on the
    // route default, and the tag it names has to be one the `dns` section really carries.
    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    const QString resolverTag = proxyOutbound.value(QStringLiteral("domain_resolver"))
                                    .toObject()
                                    .value(QStringLiteral("server"))
                                    .toString();
    QCOMPARE(resolverTag, QStringLiteral("proxy_server_dns"));
    QVERIFY(!findObjectByTag(dnsServers, resolverTag).isEmpty());
}

void ClientConfigWriterTests::generateClientConfigsKeepsDirectDnsAheadOfNonGlobalFakeDnsFallback()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("full:direct.example")}),
            createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("full:proxy.example")})};

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("rules")).toArray();

    int directRuleIndex = -1;
    int proxyFakeRuleIndex = -1;
    int proxyRemoteRuleIndex = -1;
    int catchAllFakeRuleIndex = -1;
    for (int i = 0; i < rules.size(); ++i) {
        const QJsonObject rule = rules.at(i).toObject();
        const QJsonArray domains = rule.value(QStringLiteral("domain")).toArray();
        if (jsonArrayContainsString(domains, QStringLiteral("direct.example"))
            && rule.value(QStringLiteral("server")).toString() == QStringLiteral("direct_dns")) {
            directRuleIndex = i;
        }
        if (jsonArrayContainsString(domains, QStringLiteral("proxy.example"))
            && rule.value(QStringLiteral("server")).toString() == QStringLiteral("fake_dns")
            && rule.value(QStringLiteral("query_type")).toArray().size() == 2
            && rule.value(QStringLiteral("rewrite_ttl")).toInt() == 1) {
            proxyFakeRuleIndex = i;
        }
        if (jsonArrayContainsString(domains, QStringLiteral("proxy.example"))
            && rule.value(QStringLiteral("server")).toString() == QStringLiteral("remote_dns")) {
            proxyRemoteRuleIndex = i;
        }
        if (!rule.contains(QStringLiteral("domain"))
            && rule.value(QStringLiteral("server")).toString() == QStringLiteral("fake_dns")
            && rule.value(QStringLiteral("query_type")).toArray().size() == 2
            && rule.value(QStringLiteral("rewrite_ttl")).toInt() == 1) {
            catchAllFakeRuleIndex = i;
        }
    }

    QVERIFY(directRuleIndex >= 0);
    QVERIFY(proxyFakeRuleIndex >= 0);
    QVERIFY(proxyRemoteRuleIndex >= 0);
    QVERIFY(catchAllFakeRuleIndex >= 0);
    QVERIFY(proxyFakeRuleIndex < proxyRemoteRuleIndex);
    QVERIFY(directRuleIndex < catchAllFakeRuleIndex);
    QVERIFY(proxyRemoteRuleIndex < catchAllFakeRuleIndex);
}

void ClientConfigWriterTests::generateClientConfigsUsesLogicalFakeIpFilterWhenGlobalFakeIpEnabled()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = true;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundLogicalFakeRule = false;
    bool foundPlainCatchAllFakeRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("server")).toString() == QStringLiteral("fake_dns")
            && rule.value(QStringLiteral("type")).toString() == QStringLiteral("logical")
            && rule.value(QStringLiteral("mode")).toString() == QStringLiteral("and")
            && rule.value(QStringLiteral("rewrite_ttl")).toInt() == 1) {
            const QJsonArray nestedRules = rule.value(QStringLiteral("rules")).toArray();
            QCOMPARE(nestedRules.size(), 2);
            QCOMPARE(nestedRules.at(0).toObject().value(QStringLiteral("query_type")).toArray().size(), 2);
            const QJsonObject filterRule = nestedRules.at(1).toObject();
            QCOMPARE(filterRule.value(QStringLiteral("invert")).toBool(), true);
            QVERIFY(jsonArrayContainsString(filterRule.value(QStringLiteral("domain_suffix")).toArray(), QStringLiteral("localhost")));
            QVERIFY(jsonArrayContainsString(filterRule.value(QStringLiteral("domain_keyword")).toArray(), QStringLiteral("stun")));
            foundLogicalFakeRule = true;
        }
        if (rule.value(QStringLiteral("server")).toString() == QStringLiteral("fake_dns")
            && rule.value(QStringLiteral("query_type")).toArray().size() == 2
            && !rule.contains(QStringLiteral("type"))) {
            foundPlainCatchAllFakeRule = true;
        }
    }

    QVERIFY(foundLogicalFakeRule);
    QVERIFY(!foundPlainCatchAllFakeRule);
}

void ClientConfigWriterTests::generateClientConfigsAddsCommonHostsWithoutRouteResolveRuleForSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().addCommonHosts = true;
    config.dns().blockBindingQuery = true;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonObject hostsDns = findObjectByTag(dns.value(QStringLiteral("servers")).toArray(), QStringLiteral("hosts_dns"));
    const QJsonObject predefined = hostsDns.value(QStringLiteral("predefined")).toObject();
    QVERIFY(predefined.contains(QStringLiteral("dns.google")));

    bool foundBlockBindingRule = false;
    for (const QJsonValue& value : dns.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("predefined")
            && rule.value(QStringLiteral("rcode")).toString() == QStringLiteral("NOERROR")
            && rule.value(QStringLiteral("query_type")).toArray().size() == 2
            && rule.value(QStringLiteral("query_type")).toArray().at(0).toInt() == 64
            && rule.value(QStringLiteral("query_type")).toArray().at(1).toInt() == 65) {
            foundBlockBindingRule = true;
            break;
        }
    }
    QVERIFY(foundBlockBindingRule);

    const QJsonArray routeRules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();
    bool foundPredefinedHostResolveRule = false;
    for (const QJsonValue& value : routeRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("resolve")
            && jsonArrayContainsString(rule.value(QStringLiteral("domain")).toArray(), QStringLiteral("dns.google"))) {
            foundPredefinedHostResolveRule = true;
            break;
        }
    }
    const QByteArray routeJson = QJsonDocument(generated.primary.root.value(QStringLiteral("route")).toObject())
                                     .toJson(QJsonDocument::Compact);
    QVERIFY2(!foundPredefinedHostResolveRule, routeJson.constData());
}

void ClientConfigWriterTests::generateClientConfigsAddsSystemHostsForSingBoxDnsAndResolveRulesWhenEnabled()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString hostsPath = tempDir.filePath(QStringLiteral("hosts"));
    QFile hostsFile(hostsPath);
    QVERIFY(hostsFile.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(hostsFile.write("5.6.7.8 system-host.example\n") >= 0);
    hostsFile.close();

    QVERIFY(qputenv("SONGBIRD_SYSTEM_HOSTS_PATH", hostsPath.toUtf8()));

    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().addCommonHosts = false;
    config.dns().useSystemHosts = true;
    config.dns().dnsHosts.clear();

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    qunsetenv("SONGBIRD_SYSTEM_HOSTS_PATH");

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonObject hostsDns = findObjectByTag(dns.value(QStringLiteral("servers")).toArray(), QStringLiteral("hosts_dns"));
    const QJsonObject predefined = hostsDns.value(QStringLiteral("predefined")).toObject();
    QCOMPARE(predefined.value(QStringLiteral("system-host.example")).toArray().at(0).toString(), QStringLiteral("5.6.7.8"));

    const QJsonArray routeRules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();
    bool foundSystemHostResolveRule = false;
    for (const QJsonValue& value : routeRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("resolve")
            && jsonArrayContainsString(rule.value(QStringLiteral("domain")).toArray(), QStringLiteral("system-host.example"))) {
            foundSystemHostResolveRule = true;
            break;
        }
    }
    QVERIFY(foundSystemHostResolveRule);
}

void ClientConfigWriterTests::generateClientConfigsUsesHostsDnsResolverForSingBoxDnsServerHostnames()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().addCommonHosts = true;
    config.dns().useSystemHosts = false;
    config.dns().bootstrapDns = QStringLiteral("https://bootstrap-host.example/dns-query");
    config.dns().directDns = QStringLiteral("https://direct-host.example/dns-query");
    config.dns().remoteDns = QStringLiteral("https://dns.google/dns-query");
    config.dns().dnsHosts =
        QStringLiteral("bootstrap-host.example 1.1.1.1\n"
                       "direct-host.example 2.2.2.2");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray servers = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("servers")).toArray();
    const QJsonObject localDns = findObjectByTag(servers, QStringLiteral("local_local"));
    const QJsonObject remoteDns = findObjectByTag(servers, QStringLiteral("remote_dns"));
    const QJsonObject directDns = findObjectByTag(servers, QStringLiteral("direct_dns"));

    QCOMPARE(localDns.value(QStringLiteral("domain_resolver")).toString(), QStringLiteral("hosts_dns"));
    QCOMPARE(remoteDns.value(QStringLiteral("domain_resolver")).toString(), QStringLiteral("hosts_dns"));
    QCOMPARE(directDns.value(QStringLiteral("domain_resolver")).toString(), QStringLiteral("hosts_dns"));
}

void ClientConfigWriterTests::generateClientConfigsAddsLegacyDirectExpectedIpsForMatchingDirectGeosite()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().directDns = QStringLiteral("223.5.5.5");
    config.dns().remoteDns = QStringLiteral("8.8.8.8");
    config.dns().directExpectedIps = QStringLiteral("geoip:cn,1.2.3.0/24");
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("geosite:cn")})};

    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray servers = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("servers")).toArray();
    bool foundExpectedIpServer = false;
    for (const QJsonValue& value : servers) {
        const QJsonObject serverObject = value.toObject();
        if (serverObject.value(QStringLiteral("tag")).toString() != QStringLiteral("direct-dns-1")) {
            continue;
        }

        if (!jsonArrayContainsString(serverObject.value(QStringLiteral("domains")).toArray(), QStringLiteral("geosite:cn"))) {
            continue;
        }

        const QJsonArray expectedIps = serverObject.value(QStringLiteral("expectIPs")).toArray();
        QVERIFY(jsonArrayContainsString(expectedIps, QStringLiteral("geoip:cn")));
        QVERIFY(jsonArrayContainsString(expectedIps, QStringLiteral("1.2.3.0/24")));
        foundExpectedIpServer = true;
        break;
    }

    QVERIFY(foundExpectedIpServer);
}

void ClientConfigWriterTests::generateClientConfigsAddsPredefinedAnswerForNonFullHostRule()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().addCommonHosts = false;
    config.dns().blockBindingQuery = false;
    config.dns().dnsHosts = QStringLiteral("domain:example.com 1.2.3.4");

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray dnsRules = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("rules")).toArray();
    bool foundPredefinedAnswer = false;
    for (const QJsonValue& value : dnsRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("predefined")
            && jsonArrayContainsString(rule.value(QStringLiteral("domain_suffix")).toArray(), QStringLiteral("example.com"))
            && jsonArrayContainsString(rule.value(QStringLiteral("answer")).toArray(), QStringLiteral("*. IN A 1.2.3.4"))) {
            foundPredefinedAnswer = true;
            break;
        }
    }
    QVERIFY(foundPredefinedAnswer);
}

void ClientConfigWriterTests::generateClientConfigsAddsSniffAndDnsHijackRulesForNativeSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundSniffRule = false;
    bool foundDnsProtocolHijackRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("sniff")) {
            foundSniffRule = true;
        }
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("hijack-dns")
            && jsonArrayContainsString(rule.value(QStringLiteral("protocol")).toArray(), QStringLiteral("dns"))) {
            foundDnsProtocolHijackRule = true;
        }
    }

    QVERIFY(foundSniffRule);
    QVERIFY(foundDnsProtocolHijackRule);
}

void ClientConfigWriterTests::generateClientConfigsSetsSingBoxSniffOverrideDestinationWhenRouteOnlyFalse()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = true;
    config.routeOnly = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundSniffRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("sniff")) {
            foundSniffRule = true;
            QVERIFY(!rule.contains(QStringLiteral("override_destination")));
        }
    }

    QVERIFY(foundSniffRule);
}

void ClientConfigWriterTests::generateClientConfigsOmitsSingBoxSniffOverrideDestinationWhenRouteOnlyTrue()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = true;
    config.routeOnly = true;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundSniffRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("sniff")) {
            foundSniffRule = true;
            QVERIFY(!rule.contains(QStringLiteral("override_destination")));
        }
    }

    QVERIFY(foundSniffRule);
}

void ClientConfigWriterTests::generateClientConfigsAddsUdpDnsHijackRuleWhenSniffingDisabledForNativeSingBoxCore()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundUdpDnsHijackRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("hijack-dns")
            && rule.value(QStringLiteral("port")).toArray().size() == 1
            && rule.value(QStringLiteral("port")).toArray().at(0).toInt() == 53
            && ruleHasNetwork(rule, QStringLiteral("udp"))) {
            foundUdpDnsHijackRule = true;
            break;
        }
    }

    QVERIFY(foundUdpDnsHijackRule);
}

void ClientConfigWriterTests::generateClientConfigsAddsSingBoxClashModeRouteRules()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("geosite:google")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    int directIndex = -1;
    int globalIndex = -1;
    int userRuleIndex = -1;
    for (int i = 0; i < rules.size(); ++i) {
        const QJsonObject rule = rules.at(i).toObject();
        if (rule.value(QStringLiteral("clash_mode")).toString() == QStringLiteral("Direct")
            && rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("direct")) {
            directIndex = i;
        }
        if (rule.value(QStringLiteral("clash_mode")).toString() == QStringLiteral("Global")
            && rule.value(QStringLiteral("outbound")).toString() == QStringLiteral("proxy")) {
            globalIndex = i;
        }
        if (jsonArrayContainsString(rule.value(QStringLiteral("rule_set")).toArray(), QStringLiteral("geosite-google"))) {
            userRuleIndex = i;
        }
    }

    QVERIFY(directIndex >= 0);
    QVERIFY(globalIndex >= 0);
    QVERIFY(userRuleIndex >= 0);
    QVERIFY(directIndex < userRuleIndex);
    QVERIFY(globalIndex < userRuleIndex);
}

void ClientConfigWriterTests::generateClientConfigsDownloadsSingBoxRemoteRuleSetsThroughProxy()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{QStringLiteral("geosite:google")},
                QStringList{QStringLiteral("geoip:cn")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray ruleSets = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rule_set")).toArray();

    bool foundGeositeRuleSet = false;
    bool foundGeoipRuleSet = false;
    for (const QJsonValue& value : ruleSets) {
        const QJsonObject ruleSet = value.toObject();
        if (ruleSet.value(QStringLiteral("tag")).toString() == QStringLiteral("geosite-google")) {
            QCOMPARE(ruleSet.value(QStringLiteral("download_detour")).toString(), QStringLiteral("proxy"));
            foundGeositeRuleSet = true;
        }
        if (ruleSet.value(QStringLiteral("tag")).toString() == QStringLiteral("geoip-cn")) {
            QCOMPARE(ruleSet.value(QStringLiteral("download_detour")).toString(), QStringLiteral("proxy"));
            foundGeoipRuleSet = true;
        }
    }

    QVERIFY(foundGeositeRuleSet);
    QVERIFY(foundGeoipRuleSet);
}

void ClientConfigWriterTests::generateClientConfigsPrefersLocalSingBoxRuleSetsWhenPresent()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("geosite:google")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    const QString ruleSetDirectoryPath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("rule-set"));
    QVERIFY(QDir().mkpath(ruleSetDirectoryPath));
    const QString localRuleSetPath = QDir(ruleSetDirectoryPath).filePath(QStringLiteral("geosite-google.srs"));
    QFile localRuleSet(localRuleSetPath);
    QVERIFY(localRuleSet.open(QIODevice::WriteOnly));
    QVERIFY(localRuleSet.write("test") > 0);
    localRuleSet.close();
    auto cleanupLocalRuleSet = qScopeGuard([localRuleSetPath]() {
        QFile::remove(localRuleSetPath);
    });

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray ruleSets = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rule_set")).toArray();
    const QJsonObject ruleSet = findObjectByTag(ruleSets, QStringLiteral("geosite-google"));
    QCOMPARE(ruleSet.value(QStringLiteral("type")).toString(), QStringLiteral("local"));
    QCOMPARE(ruleSet.value(QStringLiteral("format")).toString(), QStringLiteral("binary"));
    QCOMPARE(QFileInfo(ruleSet.value(QStringLiteral("path")).toString()).absoluteFilePath(), QFileInfo(localRuleSetPath).absoluteFilePath());
    QVERIFY(ruleSet.value(QStringLiteral("url")).isUndefined());
    QVERIFY(ruleSet.value(QStringLiteral("download_detour")).isUndefined());
}

void ClientConfigWriterTests::generateClientConfigsAddsDedicatedLegacyLocationProbeInboundAndRoute()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::Xray;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray inbounds = generated.primary.root.value(QStringLiteral("inbounds")).toArray();
    const QJsonObject probeInbound = findObjectByTag(inbounds, QStringLiteral("location-probe"));
    QCOMPARE(probeInbound.value(QStringLiteral("protocol")).toString(), QStringLiteral("http"));
    QCOMPARE(probeInbound.value(QStringLiteral("listen")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(probeInbound.value(QStringLiteral("port")).toInt(), config.localPort + 103);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("routing")).toObject().value(QStringLiteral("rules")).toArray();
    QVERIFY(!rules.isEmpty());
    const QJsonObject firstRule = rules.first().toObject();
    QCOMPARE(firstRule.value(QStringLiteral("type")).toString(), QStringLiteral("field"));
    QCOMPARE(firstRule.value(QStringLiteral("outboundTag")).toString(), QStringLiteral("proxy"));
    QVERIFY(jsonArrayContainsString(firstRule.value(QStringLiteral("inboundTag")).toArray(), QStringLiteral("location-probe")));
}

void ClientConfigWriterTests::generateClientConfigsAddsDedicatedSingBoxLocationProbeInboundAndRoute()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray inbounds = generated.primary.root.value(QStringLiteral("inbounds")).toArray();
    const QJsonObject probeInbound = findObjectByTag(inbounds, QStringLiteral("location-probe"));
    QCOMPARE(probeInbound.value(QStringLiteral("type")).toString(), QStringLiteral("http"));
    QCOMPARE(probeInbound.value(QStringLiteral("listen")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(probeInbound.value(QStringLiteral("listen_port")).toInt(), config.localPort + 103);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();
    QVERIFY(!rules.isEmpty());
    const QJsonObject firstRule = rules.first().toObject();
    QCOMPARE(firstRule.value(QStringLiteral("action")).toString(), QStringLiteral("route"));
    QCOMPARE(firstRule.value(QStringLiteral("outbound")).toString(), QStringLiteral("proxy"));
    QVERIFY(jsonArrayContainsString(firstRule.value(QStringLiteral("inbound")).toArray(), QStringLiteral("location-probe")));
}

void ClientConfigWriterTests::generateClientConfigsMapsSingBoxBlockRoutingRuleToRejectAction()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("block"), QStringList{QStringLiteral("geosite:category-ads-all")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundRejectRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("action")).toString() == QStringLiteral("reject")
            && jsonArrayContainsString(rule.value(QStringLiteral("rule_set")).toArray(), QStringLiteral("geosite-category-ads-all"))) {
            QVERIFY(rule.value(QStringLiteral("outbound")).isUndefined());
            foundRejectRule = true;
            break;
        }
    }

    QVERIFY(foundRejectRule);
}

void ClientConfigWriterTests::generateClientConfigsTreatsPlainSingBoxRoutingDomainsAsKeywords()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("example.com")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundKeywordRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (jsonArrayContainsString(rule.value(QStringLiteral("domain_keyword")).toArray(), QStringLiteral("example.com"))) {
            QVERIFY(rule.value(QStringLiteral("domain")).isUndefined());
            foundKeywordRule = true;
            break;
        }
    }

    QVERIFY(foundKeywordRule);
}

void ClientConfigWriterTests::generateClientConfigsSplitsSingBoxRoutingPortsIntoPortAndRangeFields()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("proxy"), {}, {}, {}, QStringLiteral("80,443,1000-2000"))};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundPortRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        const QJsonArray ports = rule.value(QStringLiteral("port")).toArray();
        const QJsonArray portRanges = rule.value(QStringLiteral("port_range")).toArray();
        if (ports.size() == 2
            && ports.at(0).toInt() == 80
            && ports.at(1).toInt() == 443
            && portRanges.size() == 1
            && portRanges.at(0).toString() == QStringLiteral("1000:2000")) {
            foundPortRule = true;
            break;
        }
    }

    QVERIFY(foundPortRule);
}

void ClientConfigWriterTests::generateClientConfigsOmitsDeprecatedFieldsFromSingBoxDnsRules()
{
    // sing-box 1.14 rejects response match fields (`ip_cidr`, `ip_is_private`, `ip_accept_any`) and
    // the `strategy` DNS rule action option unless the rule is rewritten around `evaluate`. This
    // config switches on everything that used to emit one: a hosts table, the block-binding rule,
    // per-mode strategies, and a direct routing rule matched by "Direct Expected IPs".
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
    config.dns().directExpectedIps = QStringLiteral("geoip:cn,1.2.3.0/24");
    config.dns().domainStrategyForFreedom = QStringLiteral("UseIPv4");
    config.dns().domainStrategyForProxy = QStringLiteral("UseIPv6");
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("geosite:cn")})};

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonArray rules = dns.value(QStringLiteral("rules")).toArray();
    QVERIFY(!rules.isEmpty());

    const QStringList rejectedFields{
        QStringLiteral("ip_accept_any"),
        QStringLiteral("ip_cidr"),
        QStringLiteral("ip_is_private"),
        QStringLiteral("match_response"),
        QStringLiteral("strategy")};
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        for (const QString& field : rejectedFields) {
            QVERIFY2(!rule.contains(field), qPrintable(QStringLiteral("DNS rule still carries %1").arg(field)));
        }
    }
    QVERIFY(dns.value(QStringLiteral("independent_cache")).isUndefined());

    // `preferred_by` is not deprecated, it is version specific: sing-box 1.13 rejects it as an
    // unknown field. Emitting it would break the older cores this build still supports, so it needs
    // its own guard rather than a place in the 1.14 rejection list above.
    for (const QJsonValue& value : rules) {
        QVERIFY2(
            !value.toObject().contains(QStringLiteral("preferred_by")),
            "DNS rule carries the sing-box 1.14-only `preferred_by` item");
    }

    bool foundDirectGeositeRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("server")).toString() != QStringLiteral("direct_dns")) {
            continue;
        }
        if (!jsonArrayContainsString(rule.value(QStringLiteral("rule_set")).toArray(), QStringLiteral("geosite-cn"))) {
            continue;
        }
        // A rule set holding only IP entries can never match a query, so it is dropped along with
        // the CIDR list instead of being left in place for the core to reject.
        QVERIFY(!jsonArrayContainsString(rule.value(QStringLiteral("rule_set")).toArray(), QStringLiteral("geoip-cn")));
        foundDirectGeositeRule = true;
        break;
    }

    QVERIFY(foundDirectGeositeRule);
}

void ClientConfigWriterTests::generateClientConfigsCarriesLegacyRoutingNetworkIntoProcessRules()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                {},
                {},
                {},
                {},
                QStringLiteral("tcp,udp"),
                QStringList{QStringLiteral("SongBird.exe")})};
    VmessItem server = baseServer();

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("routing")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundProcessRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (jsonArrayContainsString(rule.value(QStringLiteral("process")).toArray(), QStringLiteral("SongBird.exe"))) {
            QCOMPARE(rule.value(QStringLiteral("network")).toString(), QStringLiteral("tcp,udp"));
            foundProcessRule = true;
            break;
        }
    }

    QVERIFY(foundProcessRule);
}

void ClientConfigWriterTests::generateClientConfigsSplitsSingBoxRoutingProcessNameAndPathRules()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                {},
                {},
                {},
                {},
                QStringLiteral("tcp,udp"),
                QStringList{
                    QStringLiteral("self/"),
                    QStringLiteral("plainproc"),
                    QStringLiteral("C:/Program Files/Test/test.exe")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundProcessNameRule = false;
    bool foundProcessPathRule = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        if (jsonArrayContainsString(rule.value(QStringLiteral("process_name")).toArray(), QStringLiteral("sing-box.exe"))
            && jsonArrayContainsString(rule.value(QStringLiteral("process_name")).toArray(), QStringLiteral("plainproc.exe"))) {
            QVERIFY(ruleHasNetwork(rule, QStringLiteral("tcp")));
            QVERIFY(ruleHasNetwork(rule, QStringLiteral("udp")));
            foundProcessNameRule = true;
        }
        if (jsonArrayContainsString(rule.value(QStringLiteral("process_path")).toArray(), QStringLiteral("C:\\Program Files\\Test\\test.exe"))) {
            QVERIFY(ruleHasNetwork(rule, QStringLiteral("tcp")));
            QVERIFY(ruleHasNetwork(rule, QStringLiteral("udp")));
            foundProcessPathRule = true;
        }
    }

    QVERIFY(foundProcessNameRule);
    QVERIFY(foundProcessPathRule);
}

void ClientConfigWriterTests::generateClientConfigsSplitsMihomoRoutingProcessNameAndPathRules()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                {},
                {},
                {},
                {},
                QStringLiteral("tcp,udp"),
                QStringList{
                    QStringLiteral("self/"),
                    QStringLiteral("plainproc"),
                    QStringLiteral("C:/Program Files/Test/test.exe")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::Mihomo;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    // mihomo rules are flat "TYPE,value,policy" strings, unlike sing-box's rule objects.
    const QJsonArray rules = generated.primary.root.value(QStringLiteral("rules")).toArray();

    bool foundCoreProcessRule = false;
    bool foundProcessNameRule = false;
    bool foundProcessPathRule = false;
    for (const QJsonValue& value : rules) {
        const QString rule = value.toString();
        if (rule == QStringLiteral("PROCESS-NAME,mihomo.exe,proxy")) {
            foundCoreProcessRule = true;
        }
        if (rule == QStringLiteral("PROCESS-NAME,plainproc,proxy")) {
            foundProcessNameRule = true;
        }
        if (rule == QStringLiteral("PROCESS-PATH,C:\\Program Files\\Test\\test.exe,proxy")) {
            foundProcessPathRule = true;
        }
    }

    QVERIFY(foundCoreProcessRule);
    QVERIFY(foundProcessNameRule);
    QVERIFY(foundProcessPathRule);
}

void ClientConfigWriterTests::generateClientConfigsMapsMihomoRoutingDomainPrefixes()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
    setProtocolCore(config, ConfigType::VMess, CoreType::Mihomo);
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{
                    QStringLiteral("domain:suffix.example"),
                    QStringLiteral("full:exact.example"),
                    QStringLiteral(".dotted.example"),
                    QStringLiteral("keyword:tracker"),
                    QStringLiteral("geosite:cn"),
                    QStringLiteral("regexp:^ads\\."),
                    QStringLiteral("nosuchprefix:ignored.example"),
                    QStringLiteral("ext:geosite.dat:cn")}),
            createRoutingRule(
                QStringLiteral("direct"),
                {},
                QStringList{
                    QStringLiteral("geoip:private"),
                    QStringLiteral("10.0.0.0/8"),
                    QStringLiteral("keyword:1.2.3.4"),
                    QStringLiteral("ext:geoip.dat:cn")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::Mihomo;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QStringList rules;
    for (const QJsonValue& value : generated.primary.root.value(QStringLiteral("rules")).toArray()) {
        rules.append(value.toString());
    }

    // "domain:" means "this host and every subdomain of it", so it maps to DOMAIN-SUFFIX. It
    // used to map to DOMAIN, an exact match, while sing-box read the same rule as a suffix
    // match -- one rule with two meanings, depending on which core was selected.
    QVERIFY(rules.contains(QStringLiteral("DOMAIN-SUFFIX,suffix.example,proxy")));
    QVERIFY(!rules.contains(QStringLiteral("DOMAIN,suffix.example,proxy")));

    // "full:" is the exact-match prefix; a leading dot is the same shorthand as "domain:".
    QVERIFY(rules.contains(QStringLiteral("DOMAIN,exact.example,proxy")));
    QVERIFY(rules.contains(QStringLiteral("DOMAIN-SUFFIX,dotted.example,proxy")));

    // "keyword:" has to lose its prefix. Keeping it produced DOMAIN-KEYWORD,keyword:tracker,
    // which only matches a host containing the literal text "keyword:tracker".
    QVERIFY(rules.contains(QStringLiteral("DOMAIN-KEYWORD,tracker,proxy")));
    QVERIFY(!rules.contains(QStringLiteral("DOMAIN-KEYWORD,keyword:tracker,proxy")));

    QVERIFY(rules.contains(QStringLiteral("GEOSITE,cn,proxy")));
    QVERIFY(rules.contains(QStringLiteral("DOMAIN-REGEX,^ads\\.,proxy")));

    QVERIFY(rules.contains(QStringLiteral("GEOIP,PRIVATE,DIRECT")));
    QVERIFY(rules.contains(QStringLiteral("IP-CIDR,10.0.0.0/8,DIRECT,no-resolve")));

    // Neither an unknown prefix nor an "ext:" rule set can be honoured, so neither may reach
    // the generated rules. Both used to become a rule carrying their own prefix text.
    for (const QString& rule : rules) {
        QVERIFY2(!rule.contains(QStringLiteral("nosuchprefix")), qPrintable(rule));
        QVERIFY2(!rule.contains(QStringLiteral("ext:")), qPrintable(rule));
        QVERIFY2(!rule.contains(QStringLiteral("keyword:1.2.3.4")), qPrintable(rule));
    }
}

void ClientConfigWriterTests::generateClientConfigsMapsSingBoxRoutingDomainPrefixes()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
    setProtocolCore(config, ConfigType::VMess, CoreType::SingBox);
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{
                    QStringLiteral("domain:suffix.example"),
                    QStringLiteral("full:exact.example"),
                    QStringLiteral(".dotted.example"),
                    QStringLiteral("keyword:tracker"),
                    QStringLiteral("geosite:cn"),
                    QStringLiteral("regexp:^ads\\."),
                    QStringLiteral("nosuchprefix:ignored.example"),
                    QStringLiteral("ext:geosite.dat:cn")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundSuffix = false;
    bool foundDottedSuffix = false;
    bool foundExact = false;
    bool foundKeyword = false;
    bool foundGeosite = false;
    bool foundRegex = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        foundSuffix = foundSuffix
            || jsonArrayContainsString(rule.value(QStringLiteral("domain_suffix")).toArray(), QStringLiteral("suffix.example"));
        // ".dotted.example" is the same shorthand as "domain:", so it belongs in domain_suffix
        // too. It used to become a keyword, which matched subdomains but not the host itself.
        foundDottedSuffix = foundDottedSuffix
            || jsonArrayContainsString(rule.value(QStringLiteral("domain_suffix")).toArray(), QStringLiteral("dotted.example"));
        foundExact = foundExact
            || jsonArrayContainsString(rule.value(QStringLiteral("domain")).toArray(), QStringLiteral("exact.example"));
        foundKeyword = foundKeyword
            || jsonArrayContainsString(rule.value(QStringLiteral("domain_keyword")).toArray(), QStringLiteral("tracker"));
        // "geosite:" is migrated into a rule_set reference ("geosite-cn") before the config is
        // written, so the final rule carries no "geosite" key.
        foundGeosite = foundGeosite
            || jsonArrayContainsString(rule.value(QStringLiteral("rule_set")).toArray(), QStringLiteral("geosite-cn"));
        foundRegex = foundRegex
            || jsonArrayContainsString(rule.value(QStringLiteral("domain_regex")).toArray(), QStringLiteral("^ads\\."));

        // A value no core can honour must not be retyped into one of the matcher fields.
        for (const QString& key : {QStringLiteral("domain"), QStringLiteral("domain_suffix"), QStringLiteral("domain_keyword"),
                 QStringLiteral("domain_regex"), QStringLiteral("geosite"), QStringLiteral("rule_set")}) {
            for (const QJsonValue& entry : rule.value(key).toArray()) {
                QVERIFY2(!entry.toString().contains(QStringLiteral("nosuchprefix")), qPrintable(entry.toString()));
                QVERIFY2(!entry.toString().contains(QStringLiteral("ext:")), qPrintable(entry.toString()));
            }
        }
    }

    QVERIFY(foundSuffix);
    QVERIFY(foundDottedSuffix);
    QVERIFY(foundExact);
    QVERIFY(foundKeyword);
    QVERIFY(foundGeosite);
    QVERIFY(foundRegex);
}

void ClientConfigWriterTests::generateClientConfigsDropsRulesWhoseOnlyConditionsAreUnpublishedRuleSets()
{
    // "geosite:gfw" has no file upstream, so the migration drops the value. A rule that named
    // nothing else therefore ends up with no condition at all, and a conditionless sing-box rule
    // matches everything -- it would shadow every rule after it. Such a rule must be removed, while
    // a rule that still has a real condition keeps it and simply carries no rule_set.
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.sniffingEnabled = false;
    setProtocolCore(config, ConfigType::VMess, CoreType::SingBox);
        config.collection().routingModeId = QStringLiteral("builtin:global");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("block"), QStringList{QStringLiteral("geosite:gfw")}),
            createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{QStringLiteral("domain:keep.example"), QStringLiteral("geosite:gfw")})};
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonArray rules = generated.primary.root.value(QStringLiteral("route")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundKeptCondition = false;
    for (const QJsonValue& value : rules) {
        const QJsonObject rule = value.toObject();
        // The dropped rule's value must not appear anywhere: it has no file and cannot be fetched.
        QVERIFY(!jsonArrayContainsString(rule.value(QStringLiteral("rule_set")).toArray(), QStringLiteral("geosite-gfw")));
        QVERIFY(!rule.contains(QStringLiteral("geosite")));

        if (jsonArrayContainsString(rule.value(QStringLiteral("domain_suffix")).toArray(), QStringLiteral("keep.example"))) {
            foundKeptCondition = true;
            // The surviving rule keeps its real condition and is not handed an empty rule_set.
            QVERIFY(rule.value(QStringLiteral("rule_set")).toArray().isEmpty());
        }

        // No generated rule may be conditionless: only the action keys are allowed to stand alone.
        bool conditional = false;
        for (auto it = rule.constBegin(); it != rule.constEnd(); ++it) {
            const QString key = it.key();
            if (key != QLatin1String("action") && key != QLatin1String("outbound") && key != QLatin1String("type")) {
                conditional = true;
                break;
            }
        }
        QVERIFY2(conditional, qPrintable(QString::fromUtf8(QJsonDocument(rule).toJson(QJsonDocument::Compact))));
    }
    QVERIFY(foundKeptCondition);
}

void ClientConfigWriterTests::generateClientConfigsMergesCustomRulesBeforeSelectedBaseRoute()
{
    Config config = legacyConfig();
    config.tun().tunModeItem.enableTun = false;
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("domain:openai.com")}),
        createRoutingRule(QStringLiteral("direct"), {}, QStringList{QStringLiteral("geoip:private")}),
        createRoutingRule(QStringLiteral("block"), QStringList{QStringLiteral("geosite:category-ads-all")})};
    config.collection().routingModeId = QStringLiteral("builtin:rule");

    VmessItem server = baseServer();
    server.coreType = CoreType::Xray;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);
    const QJsonArray rules = generated.primary.root.value(QStringLiteral("routing")).toObject().value(QStringLiteral("rules")).toArray();

    QVERIFY(rules.size() >= 5);
    QCOMPARE(rules.at(0).toObject().value(QStringLiteral("outboundTag")).toString(), QStringLiteral("proxy"));
    QVERIFY(jsonArrayContainsString(
        rules.at(0).toObject().value(QStringLiteral("inboundTag")).toArray(),
        QStringLiteral("location-probe")));

    QCOMPARE(rules.at(1).toObject().value(QStringLiteral("outboundTag")).toString(), QStringLiteral("block"));
    QVERIFY(jsonArrayContainsString(
        rules.at(1).toObject().value(QStringLiteral("domain")).toArray(),
        QStringLiteral("geosite:category-ads-all")));

    QCOMPARE(rules.at(2).toObject().value(QStringLiteral("outboundTag")).toString(), QStringLiteral("direct"));
    QVERIFY(jsonArrayContainsString(
        rules.at(2).toObject().value(QStringLiteral("ip")).toArray(),
        QStringLiteral("geoip:private")));

    QCOMPARE(rules.at(3).toObject().value(QStringLiteral("outboundTag")).toString(), QStringLiteral("proxy"));
    QVERIFY(jsonArrayContainsString(
        rules.at(3).toObject().value(QStringLiteral("domain")).toArray(),
        QStringLiteral("domain:openai.com")));

    // Then the Rule mode's own first rule (the ad block) follows.
    QCOMPARE(rules.at(4).toObject().value(QStringLiteral("outboundTag")).toString(), QStringLiteral("block"));
    QVERIFY(jsonArrayContainsString(
        rules.at(4).toObject().value(QStringLiteral("domain")).toArray(),
        QStringLiteral("geosite:category-ads-all")));
}

void ClientConfigWriterTests::generateClientConfigsUsesCustomDirectDomainsForSingBoxDnsRules()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().remoteDns = QStringLiteral("1.1.1.1");
    config.dns().directDns = QStringLiteral("223.5.5.5");
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("domain:ftp.sh")})};

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);
    const QJsonArray dnsRules = generated.primary.root.value(QStringLiteral("dns")).toObject().value(QStringLiteral("rules")).toArray();

    bool foundDirectDnsRule = false;
    for (const QJsonValue& value : dnsRules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(QStringLiteral("server")).toString() != QStringLiteral("direct_dns")) {
            continue;
        }

        if (jsonArrayContainsString(rule.value(QStringLiteral("domain_suffix")).toArray(), QStringLiteral("ftp.sh"))) {
            foundDirectDnsRule = true;
            break;
        }
    }

    QVERIFY(foundDirectDnsRule);
}

void ClientConfigWriterTests::generateClientConfigsDoesNotCreateTunCompatRelayForSingBoxCore()
{
    const Config config = baseConfig();
    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QVERIFY(generated.auxiliary.isEmpty());
}

void ClientConfigWriterTests::generateClientConfigsBuildsSingBoxHysteria2Outbound()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::Hysteria2;
    server.address = QStringLiteral("69.12.75.229");
    server.port = 18962;
    server.id = QStringLiteral("83e96db9-34ec-4d85-ac13-e37e44006aa8");
    server.obfsPassword = QStringLiteral("A60kExOWbVc9FHqS");
    server.headerType = QStringLiteral("salamander");
    server.streamSecurity = QStringLiteral("tls");
    server.sni = QStringLiteral("drus1.ipl.cc.cd");
    server.allowInsecure = QStringLiteral("1");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("hysteria2"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server")).toString(), QStringLiteral("69.12.75.229"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("server_port")).toInt(), 18962);
    QCOMPARE(proxyOutbound.value(QStringLiteral("password")).toString(), QStringLiteral("83e96db9-34ec-4d85-ac13-e37e44006aa8"));

    const QJsonObject obfs = proxyOutbound.value(QStringLiteral("obfs")).toObject();
    QCOMPARE(obfs.value(QStringLiteral("type")).toString(), QStringLiteral("salamander"));
    QCOMPARE(obfs.value(QStringLiteral("password")).toString(), QStringLiteral("A60kExOWbVc9FHqS"));

    const QJsonObject tls = proxyOutbound.value(QStringLiteral("tls")).toObject();
    QCOMPARE(tls.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(tls.value(QStringLiteral("server_name")).toString(), QStringLiteral("drus1.ipl.cc.cd"));
    QCOMPARE(tls.value(QStringLiteral("insecure")).toBool(), true);
}

void ClientConfigWriterTests::generateClientConfigsOmitsSingBoxDnsAndDefaultResolverWhenDnsInputsAreEmpty()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.collection().routingCustomRules.clear();
    config.dns().remoteDns.clear();
    config.dns().directDns.clear();
    config.dns().bootstrapDns.clear();
    config.dns().dnsHosts.clear();
    config.dns().addCommonHosts = false;
    config.dns().useSystemHosts = false;
    config.dns().fakeIp = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QVERIFY(generated.primary.root.value(QStringLiteral("dns")).isUndefined());

    const QJsonObject route = generated.primary.root.value(QStringLiteral("route")).toObject();
    QVERIFY(route.value(QStringLiteral("default_domain_resolver")).isUndefined());
}

void ClientConfigWriterTests::generateClientConfigsDnsRoutingRulesFallBackWhenDirectDnsIsCleared()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().directDns.clear();
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("full:direct.example")}),
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("full:proxy.example")})};

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    QVERIFY(findObjectByTag(dns.value(QStringLiteral("servers")).toArray(), QStringLiteral("direct_dns")).isEmpty());
    QVERIFY(singBoxDnsReferencesResolve(dns));

    // The direct rule falls back to the bootstrap resolver instead of naming
    // the direct_dns server that was never emitted; the proxy rule keeps
    // remote_dns, which still exists.
    bool foundDirectFallback = false;
    bool foundProxyRemote = false;
    for (const QJsonValue& value : dns.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject rule = value.toObject();
        const QJsonArray domains = rule.value(QStringLiteral("domain")).toArray();
        if (jsonArrayContainsString(domains, QStringLiteral("direct.example"))) {
            QCOMPARE(rule.value(QStringLiteral("server")).toString(), QStringLiteral("local_local"));
            foundDirectFallback = true;
        }
        if (jsonArrayContainsString(domains, QStringLiteral("proxy.example"))) {
            QCOMPARE(rule.value(QStringLiteral("server")).toString(), QStringLiteral("remote_dns"));
            foundProxyRemote = true;
        }
    }
    QVERIFY(foundDirectFallback);
    QVERIFY(foundProxyRemote);
}

void ClientConfigWriterTests::generateClientConfigsDnsRoutingRulesFallBackWhenRemoteDnsIsCleared()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().remoteDns.clear();
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("full:direct.example")}),
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("full:proxy.example")})};

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    QVERIFY(findObjectByTag(dns.value(QStringLiteral("servers")).toArray(), QStringLiteral("remote_dns")).isEmpty());
    QVERIFY(singBoxDnsReferencesResolve(dns));

    bool foundDirect = false;
    bool foundProxyFallback = false;
    for (const QJsonValue& value : dns.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject rule = value.toObject();
        const QJsonArray domains = rule.value(QStringLiteral("domain")).toArray();
        if (jsonArrayContainsString(domains, QStringLiteral("direct.example"))) {
            QCOMPARE(rule.value(QStringLiteral("server")).toString(), QStringLiteral("direct_dns"));
            foundDirect = true;
        }
        if (jsonArrayContainsString(domains, QStringLiteral("proxy.example"))) {
            // No remote resolver exists; the direct one is what `final`
            // would have used, so the rule names it instead of remote_dns.
            QCOMPARE(rule.value(QStringLiteral("server")).toString(), QStringLiteral("direct_dns"));
            foundProxyFallback = true;
        }
    }
    QVERIFY(foundDirect);
    QVERIFY(foundProxyFallback);
}

void ClientConfigWriterTests::generateClientConfigsDnsRulesNameNoMissingServerWhenOnlyFakeDnsExists()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().remoteDns.clear();
    config.dns().directDns.clear();
    config.dns().bootstrapDns.clear();
    config.dns().dnsHosts.clear();
    config.dns().addCommonHosts = false;
    config.dns().useSystemHosts = false;
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = false;
    config.collection().routingCustomRules = {
        createRoutingRule(QStringLiteral("direct"), QStringList{QStringLiteral("full:direct.example")}),
        createRoutingRule(QStringLiteral("proxy"), QStringList{QStringLiteral("full:proxy.example")})};

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    QVERIFY(!findObjectByTag(dns.value(QStringLiteral("servers")).toArray(), QStringLiteral("fake_dns")).isEmpty());
    // With every real resolver cleared there is nothing a routing rule may
    // name but fake_dns; direct_dns/remote_dns references here are dangling.
    QVERIFY(singBoxDnsReferencesResolve(dns));
    for (const QJsonValue& value : dns.value(QStringLiteral("rules")).toArray()) {
        const QString serverTag = value.toObject().value(QStringLiteral("server")).toString();
        QVERIFY(serverTag.isEmpty() || serverTag == QStringLiteral("fake_dns"));
    }
}

void ClientConfigWriterTests::generateClientConfigsOmitsBootstrapResolverReferenceWhenBootstrapDnsIsCleared()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    config.dns().bootstrapDns.clear();
    config.dns().directDns = QStringLiteral("https://dns.alidns.com/dns-query");
    config.dns().remoteDns = QStringLiteral("https://dns.google/dns-query");
    config.dns().addCommonHosts = false;
    config.dns().useSystemHosts = false;
    config.dns().dnsHosts.clear();

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject dns = generated.primary.root.value(QStringLiteral("dns")).toObject();
    const QJsonArray servers = dns.value(QStringLiteral("servers")).toArray();
    QVERIFY(findObjectByTag(servers, QStringLiteral("local_local")).isEmpty());
    // Hostname-addressed resolvers used to name local_local as their
    // domain_resolver whether or not the bootstrap server was emitted.
    QVERIFY(findObjectByTag(servers, QStringLiteral("remote_dns"))
                .value(QStringLiteral("domain_resolver")).isUndefined());
    QVERIFY(findObjectByTag(servers, QStringLiteral("direct_dns"))
                .value(QStringLiteral("domain_resolver")).isUndefined());
    QVERIFY(singBoxDnsReferencesResolve(dns));
}

void ClientConfigWriterTests::generateClientConfigsDoesNotCreateTunCompatRelayForProtocolConfiguredSingBoxCore()
{
    Config config = baseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::SingBox);

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    QVERIFY(generated.auxiliary.isEmpty());
}

void ClientConfigWriterTests::generateClientConfigsDoesNotEmitSingBoxNetworkForAnyTls()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::AnyTLS;
    server.address = QStringLiteral("69.12.75.229");
    server.port = 18963;
    server.id = QStringLiteral("83e96db9-34ec-4d85-ac13-e37e44006aa8");
    server.streamSecurity = QStringLiteral("tls");
    server.sni = QStringLiteral("drus1.ipl.cc.cd");
    server.allowInsecure = QStringLiteral("1");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("anytls"));
    QVERIFY(proxyOutbound.value(QStringLiteral("network")).isUndefined());
}

void ClientConfigWriterTests::generateClientConfigsWritesSingBoxAnyTlsIdleSessionSettings()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;

    VmessItem server = baseServer();
    server.coreType = CoreType::SingBox;
    server.configType = ConfigType::AnyTLS;
    server.address = QStringLiteral("82.152.166.143");
    server.port = 18963;
    server.id = QStringLiteral("83e96db9-34ec-4d85-ac13-e37e44006aa8");
    server.streamSecurity = QStringLiteral("tls");
    server.sni = QStringLiteral("hycs3.ipl.cc.cd");
    server.idleSessionCheckInterval = QStringLiteral("30s");
    server.idleSessionTimeout = QStringLiteral("30s");
    server.minIdleSession = QStringLiteral("5");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("anytls"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("idle_session_check_interval")).toString(), QStringLiteral("30s"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("idle_session_timeout")).toString(), QStringLiteral("30s"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("min_idle_session")).toInt(), 5);
}

void ClientConfigWriterTests::generateClientConfigsWritesSingBoxVlessPacketEncoding()
{
    Config config = baseConfig();
    config.tun().tunModeItem.enableTun = false;
    setProtocolCore(config, ConfigType::VLESS, CoreType::SingBox);

    VmessItem server = baseServer();
    server.configType = ConfigType::VLESS;
    server.address = QStringLiteral("82.152.166.143");
    server.port = 18961;
    server.id = QStringLiteral("83e96db9-34ec-4d85-ac13-e37e44006aa8");
    server.streamSecurity = QStringLiteral("reality");
    server.flow = QStringLiteral("xtls-rprx-vision");
    server.sni = QStringLiteral("www.icloud.com");
    server.fingerprint = QStringLiteral("safari");
    server.publicKey = QStringLiteral("JAid5nKTI2w_Xpqszf80hSsYFn4sUkTAorIkd_PDlmw");
    server.shortId = QStringLiteral("9f");
    server.packetEncoding = QStringLiteral("xudp");

    ClientConfigWriter writer;
    const ClientConfigWriter::GeneratedConfigSet generated = writer.generateClientConfigs(config, server);

    const QJsonObject proxyOutbound = findObjectByTag(
        generated.primary.root.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("proxy"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("type")).toString(), QStringLiteral("vless"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("flow")).toString(), QStringLiteral("xtls-rprx-vision"));
    QCOMPARE(proxyOutbound.value(QStringLiteral("packet_encoding")).toString(), QStringLiteral("xudp"));
}

// `xray version` used to run on every start. The answer is now cached per binary identity
// (path, mtime, size): a second start reuses it, a replaced binary is probed again, and a failed
// probe is not remembered.
void ClientConfigWriterTests::coreVersionIsProbedOncePerBinary()
{
    CoreVersionCache::clear();
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString program = tempDir.filePath(QStringLiteral("xray"));
    {
        QFile file(program);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("binary-v1");
    }

    int probes = 0;
    const auto probe = [&probes](const QString& answer) {
        return [&probes, answer]() {
            ++probes;
            return answer;
        };
    };

    QCOMPARE(CoreVersionCache::versionFor(program, probe(QStringLiteral("26.1.23"))), QStringLiteral("26.1.23"));
    QCOMPARE(CoreVersionCache::versionFor(program, probe(QStringLiteral("ignored"))), QStringLiteral("26.1.23"));
    QCOMPARE(probes, 1);

    // A core update replaces the file: a different size is a different key.
    {
        QFile file(program);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("binary-v2-longer");
    }
    QCOMPARE(CoreVersionCache::versionFor(program, probe(QStringLiteral("26.3.27"))), QStringLiteral("26.3.27"));
    QCOMPARE(probes, 2);

    // An empty answer is a failed probe and is asked again next time.
    const QString other = tempDir.filePath(QStringLiteral("xray-other"));
    {
        QFile file(other);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
    }
    QCOMPARE(CoreVersionCache::versionFor(other, probe(QString())), QString());
    QCOMPARE(CoreVersionCache::versionFor(other, probe(QStringLiteral("1.0.0"))), QStringLiteral("1.0.0"));
    QCOMPARE(probes, 4);

    // A program that does not exist cannot be identified and is never cached.
    const QString missing = tempDir.filePath(QStringLiteral("missing"));
    QCOMPARE(CoreVersionCache::versionFor(missing, probe(QStringLiteral("9"))), QStringLiteral("9"));
    QCOMPARE(CoreVersionCache::versionFor(missing, probe(QStringLiteral("9"))), QStringLiteral("9"));
    QCOMPARE(probes, 6);
    CoreVersionCache::clear();
}

QTEST_MAIN(ClientConfigWriterTests)

#include "ClientConfigWriterTests.moc"

