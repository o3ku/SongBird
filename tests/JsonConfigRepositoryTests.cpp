#include <QtTest>
#include "platform/SecretStoreFactory.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QTemporaryDir>

#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>

#include "common/AppPaths.h"
#include "common/CorePidFile.h"
#include "common/GeneratedRuntimeConfigCleanup.h"
#include "persistence/JsonConfigRepository.h"
#include "persistence/JsonConfigRootSerialization.h"
#include "persistence/JsonConfigStateSerialization.h"
#include "domain/models/RoutingProfiles.h"
#include "services/SubscriptionService.h"
#include "services/SubscriptionUpdateService.h"

namespace {

QString makeConfigPath(QTemporaryDir& tempDir)
{
    return tempDir.filePath(QStringLiteral("songbird.json"));
}

QString makeStatePath(QTemporaryDir& tempDir)
{
    // The user state file is named after the primary file's base name
    // (JsonConfigRepository::stateConfigPath), so "songbird.json" pairs with
    // "songbird.state.json", and it lives beside the primary: ui preferences,
    // favorite and locationOverride are hand-made data that travel with the
    // portable config. Runtime/machine state (snapshots, testResult) is the
    // part in the local runtime directory (makeRuntimeStateDirectory below).
    //
    // This literal used to read "SongBird.state.json", which only worked because the file systems
    // the suite had ever run on -- NTFS and APFS -- compare names case-insensitively: the helper
    // wrote one spelling and the repository wrote the other, and every read found it anyway. On a
    // case-sensitive file system the two names are different files, so the seeded state was never
    // read and four cases went red for a spelling that was never the product's behaviour.
    return tempDir.filePath(QStringLiteral("songbird.state.json"));
}

// Runtime state (snapshots, testResult) lives in the local runtime
// directory in production; tests inject a directory inside the temporary
// tree so no case reads or writes the real local data.
QString makeRuntimeStateDirectory(QTemporaryDir& tempDir)
{
    return tempDir.filePath(QStringLiteral("runtime"));
}

bool writeJsonFile(const QString& path, const QJsonObject& root)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    return file.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) >= 0;
}

bool writeTextFile(const QString& path, const QString& text)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    return file.write(text.toUtf8()) >= 0;
}

QString makeBackupPath(QTemporaryDir& tempDir, const QString& fileName)
{
    const QString backupDirectory = tempDir.filePath(QStringLiteral("backups"));
    QDir().mkpath(backupDirectory);
    return QDir(backupDirectory).filePath(fileName);
}

QJsonObject readJsonFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.isObject() ? document.object() : QJsonObject();
}

VmessItem makeServer()
{
    VmessItem item;
    item.indexId = QStringLiteral("server-1");
    item.configType = ConfigType::Trojan;
    item.coreType = CoreType::SingBox;
    item.address = QStringLiteral("1.2.3.4");
    item.port = 443;
    item.id = QStringLiteral("11111111-1111-1111-1111-111111111111");
    item.remarks = QStringLiteral("primary");
    item.streamSecurity = QStringLiteral("tls");
    item.packetEncoding = QStringLiteral("xudp");
    item.muxEnabled = false;
    item.finalmask = QStringLiteral("{\"udp\":[{\"type\":\"mkcp-original\"}]}");
    item.cert = QStringLiteral("-----BEGIN CERTIFICATE-----");
    item.certSha = QStringLiteral("sha256/example");
    item.mldsa65Verify = QStringLiteral("mldsa-key");
    item.echConfigList = QStringLiteral("ECHCONFIGBASE64");
    item.echForceQuery = QStringLiteral("half");
    item.idleSessionCheckInterval = QStringLiteral("30s");
    item.idleSessionTimeout = QStringLiteral("30s");
    item.minIdleSession = QStringLiteral("5");
    item.subId = QStringLiteral("sub-1");
    item.alpn = QStringList{QStringLiteral("h2"), QStringLiteral("http/1.1")};
    return item;
}

RoutingRule makeRoutingRule()
{
    RoutingRule item;
    item.type = QStringLiteral("field");
    item.port = QStringLiteral("443");
    item.network = QStringLiteral("tcp,udp");
    item.outboundTag = QStringLiteral("proxy");
    item.inboundTag = QStringList{QStringLiteral("socks"), QStringLiteral("http")};
    item.ip = QStringList{QStringLiteral("geoip:private")};
    item.domain = QStringList{QStringLiteral("geosite:cn")};
    item.protocol = QStringList{QStringLiteral("bittorrent")};
    item.process = QStringList{QStringLiteral("chrome.exe")};
    item.enabled = true;
    return item;
}

RoutingItem makeRoutingItem()
{
    RoutingItem item;
    item.remarks = QStringLiteral("custom-route");
    item.url = QStringLiteral("https://example.test/route.json");
    item.rules = {makeRoutingRule()};
    item.enabled = true;
    item.locked = true;
    item.customIcon = QStringLiteral("route.svg");
    return item;
}

SubItem makeSubscription()
{
    SubItem item;
    item.id = QStringLiteral("sub-1");
    item.remarks = QStringLiteral("feed");
    item.url = QStringLiteral("https://example.test/sub");
    item.enabled = true;
    item.userAgent = QStringLiteral("SongBird/1.0");
    return item;
}

CoreTypeItem makeCoreTypeItem()
{
    return CoreTypeItem{
        static_cast<int>(ConfigType::Trojan),
        static_cast<int>(CoreType::SingBox)};
}

QJsonObject makeCanonicalRoot()
{
    const VmessItem server = makeServer();
    const RoutingItem routingItem = makeRoutingItem();
    const RoutingRule routeRule = routingItem.rules.constFirst();
    const SubItem subscription = makeSubscription();
    const CoreTypeItem coreTypeItem = makeCoreTypeItem();

    QJsonObject defaults;
    defaults.insert(QStringLiteral("speedPingTestUrl"), QStringLiteral("https://probe.example/test"));
    defaults.insert(QStringLiteral("ieProxyExceptions"), QStringLiteral("localhost;127.*"));

    QJsonObject inbound;
    inbound.insert(QStringLiteral("localPort"), 10809);
    inbound.insert(QStringLiteral("udpEnabled"), false);
    inbound.insert(QStringLiteral("sniffingEnabled"), false);
    inbound.insert(QStringLiteral("routeOnly"), true);
    inbound.insert(QStringLiteral("allowLANConn"), true);
    inbound.insert(QStringLiteral("user"), QStringLiteral("tester"));
    inbound.insert(QStringLiteral("pass"), QStringLiteral("secret"));

    QJsonObject mainColumnWidths;
    mainColumnWidths.insert(QStringLiteral("address"), 240);

    QJsonObject ui;
    ui.insert(QStringLiteral("showMainOnStartup"), false);
    ui.insert(QStringLiteral("autoRunEnabled"), true);
    ui.insert(QStringLiteral("languageCode"), QStringLiteral("en-US"));
    ui.insert(QStringLiteral("themeName"), QStringLiteral("Dark"));
    ui.insert(QStringLiteral("mainLocationX"), 10);
    ui.insert(QStringLiteral("mainLocationY"), 20);
    ui.insert(QStringLiteral("mainSizeWidth"), 1280);
    ui.insert(QStringLiteral("mainSizeHeight"), 720);
    ui.insert(QStringLiteral("mainSelectedSubscriptionId"), QStringLiteral("sub-1"));
    ui.insert(QStringLiteral("settingsRoutingRuleTabKey"), QStringLiteral("basic"));
    ui.insert(QStringLiteral("mainServerLogSplitPercent"), 55);
    ui.insert(QStringLiteral("mainServerQrSplitPercent"), 80);
    ui.insert(QStringLiteral("mainQrPreviewVisible"), true);
    ui.insert(QStringLiteral("mainProxyEnabled"), true);
    ui.insert(QStringLiteral("mainColumnWidths"), mainColumnWidths);

    QJsonObject tunModeItem;
    tunModeItem.insert(QStringLiteral("enableTun"), true);
    tunModeItem.insert(QStringLiteral("autoRoute"), false);
    tunModeItem.insert(QStringLiteral("strictRoute"), false);
    tunModeItem.insert(QStringLiteral("stack"), QStringLiteral("mixed"));
    tunModeItem.insert(QStringLiteral("mtu"), 1400);
    tunModeItem.insert(QStringLiteral("enableIPv6Address"), true);
    tunModeItem.insert(QStringLiteral("icmpRouting"), QStringLiteral("direct"));
    tunModeItem.insert(QStringLiteral("enableLegacyProtect"), true);

    QJsonObject serverObject;
    serverObject.insert(QStringLiteral("indexId"), server.indexId);
    serverObject.insert(QStringLiteral("configType"), static_cast<int>(server.configType));
    serverObject.insert(QStringLiteral("coreType"), static_cast<int>(server.coreType));
    serverObject.insert(QStringLiteral("address"), server.address);
    serverObject.insert(QStringLiteral("port"), server.port);
    serverObject.insert(QStringLiteral("id"), server.id);
    serverObject.insert(QStringLiteral("remarks"), server.remarks);
    serverObject.insert(QStringLiteral("streamSecurity"), server.streamSecurity);
    serverObject.insert(QStringLiteral("packetEncoding"), server.packetEncoding);
    serverObject.insert(QStringLiteral("muxEnabled"), server.muxEnabled.value());
    serverObject.insert(QStringLiteral("finalmask"), server.finalmask);
    serverObject.insert(QStringLiteral("cert"), server.cert);
    serverObject.insert(QStringLiteral("certSha"), server.certSha);
    serverObject.insert(QStringLiteral("mldsa65Verify"), server.mldsa65Verify);
    serverObject.insert(QStringLiteral("echConfigList"), server.echConfigList);
    serverObject.insert(QStringLiteral("echForceQuery"), server.echForceQuery);
    serverObject.insert(QStringLiteral("idleSessionCheckInterval"), server.idleSessionCheckInterval);
    serverObject.insert(QStringLiteral("idleSessionTimeout"), server.idleSessionTimeout);
    serverObject.insert(QStringLiteral("minIdleSession"), server.minIdleSession);
    serverObject.insert(QStringLiteral("subscriptionId"), server.subId);
    serverObject.insert(QStringLiteral("alpn"), QJsonArray{server.alpn.at(0), server.alpn.at(1)});

    QJsonObject subscriptionObject;
    subscriptionObject.insert(QStringLiteral("id"), subscription.id);
    subscriptionObject.insert(QStringLiteral("remarks"), subscription.remarks);
    subscriptionObject.insert(QStringLiteral("url"), subscription.url);
    subscriptionObject.insert(QStringLiteral("enabled"), subscription.enabled);
    subscriptionObject.insert(QStringLiteral("userAgent"), subscription.userAgent);

    QJsonObject ruleObject;
    ruleObject.insert(QStringLiteral("type"), routeRule.type);
    ruleObject.insert(QStringLiteral("port"), routeRule.port);
    ruleObject.insert(QStringLiteral("network"), routeRule.network);
    ruleObject.insert(QStringLiteral("outboundTag"), routeRule.outboundTag);
    ruleObject.insert(QStringLiteral("enabled"), routeRule.enabled);
    ruleObject.insert(QStringLiteral("inboundTag"), QJsonArray{routeRule.inboundTag.at(0), routeRule.inboundTag.at(1)});
    ruleObject.insert(QStringLiteral("ip"), QJsonArray{routeRule.ip.at(0)});
    ruleObject.insert(QStringLiteral("domain"), QJsonArray{routeRule.domain.at(0)});
    ruleObject.insert(QStringLiteral("protocol"), QJsonArray{routeRule.protocol.at(0)});
    ruleObject.insert(QStringLiteral("process"), QJsonArray{routeRule.process.at(0)});

    QJsonObject routingObject;
    routingObject.insert(QStringLiteral("remarks"), routingItem.remarks);
    routingObject.insert(QStringLiteral("url"), routingItem.url);
    routingObject.insert(QStringLiteral("enabled"), routingItem.enabled);
    routingObject.insert(QStringLiteral("locked"), routingItem.locked);
    routingObject.insert(QStringLiteral("customIcon"), routingItem.customIcon);
    routingObject.insert(QStringLiteral("rules"), QJsonArray{ruleObject});

    QJsonObject coreTypeObject;
    coreTypeObject.insert(QStringLiteral("configType"), coreTypeItem.configType);
    coreTypeObject.insert(QStringLiteral("coreType"), coreTypeItem.coreType);

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 7);
    root.insert(QStringLiteral("logEnabled"), true);
    root.insert(QStringLiteral("logLevel"), QStringLiteral("warning"));
    root.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    root.insert(QStringLiteral("inbound"), QJsonArray{inbound});
    root.insert(QStringLiteral("defaults"), defaults);
    root.insert(QStringLiteral("muxEnabled"), true);
    root.insert(QStringLiteral("mux4SboxProtocol"), QStringLiteral("smux"));
    root.insert(QStringLiteral("mux4SboxMaxConnections"), 16);
    root.insert(QStringLiteral("mux4SboxPadding"), true);
    root.insert(QStringLiteral("sysProxyType"), 2);
    root.insert(QStringLiteral("enableFragment"), true);
    root.insert(QStringLiteral("enableCacheFile4Sbox"), false);
    root.insert(QStringLiteral("defaultFingerprint"), QStringLiteral("chrome"));
    root.insert(QStringLiteral("defaultUserAgent"), QStringLiteral("Mozilla/5.0"));
    root.insert(QStringLiteral("directDns"), QStringLiteral("223.5.5.5"));
    root.insert(QStringLiteral("remoteDns"), QStringLiteral("8.8.8.8"));
    root.insert(QStringLiteral("bootstrapDns"), QStringLiteral("119.29.29.29"));
    root.insert(QStringLiteral("fakeIp"), true);
    root.insert(QStringLiteral("globalFakeIp"), false);
    root.insert(QStringLiteral("serveStale"), true);
    root.insert(QStringLiteral("parallelQuery"), true);
    root.insert(QStringLiteral("directExpectedIps"), QStringLiteral("geoip:cn"));
    root.insert(QStringLiteral("useSystemHosts"), true);
    root.insert(QStringLiteral("addCommonHosts"), false);
    root.insert(QStringLiteral("blockBindingQuery"), false);
    root.insert(QStringLiteral("domainStrategyForFreedom"), QStringLiteral("UseIPv4"));
    root.insert(QStringLiteral("domainStrategyForProxy"), QStringLiteral("UseIPv6"));
    root.insert(QStringLiteral("dnsHosts"), QStringLiteral("example.com 1.2.3.4"));
    root.insert(QStringLiteral("defaultAllowInsecure"), true);
    root.insert(QStringLiteral("ignoreGeoUpdateCore"), true);
    root.insert(QStringLiteral("systemProxyAdvancedProtocol"), QStringLiteral("http"));
    root.insert(QStringLiteral("checkPreReleaseUpdate"), true);
    root.insert(QStringLiteral("ui"), ui);
    root.insert(QStringLiteral("tunModeItem"), tunModeItem);
    root.insert(QStringLiteral("servers"), QJsonArray{serverObject});
    root.insert(QStringLiteral("subscriptions"), QJsonArray{subscriptionObject});
    root.insert(QStringLiteral("routingModeId"), QStringLiteral("custom:route"));
    root.insert(QStringLiteral("customRoutingItems"), QJsonArray{routingObject});
    root.insert(QStringLiteral("routingCustomRules"), QJsonArray{ruleObject});
    root.insert(QStringLiteral("coreTypeItems"), QJsonArray{coreTypeObject});
    return root;
}

// A canonical root with the inbound local port swapped, so two backups (or a backup
// and the primary) are distinguishable after a load. "inbound" is an array of one
// object in the file, so the port is swapped inside its first element.
QJsonObject makeRootWithLocalPort(int localPort)
{
    QJsonObject root = makeCanonicalRoot();
    QJsonArray inboundArray = root.value(QStringLiteral("inbound")).toArray();
    QJsonObject inbound = inboundArray.isEmpty() ? QJsonObject() : inboundArray.at(0).toObject();
    inbound.insert(QStringLiteral("localPort"), localPort);
    root.insert(QStringLiteral("inbound"), QJsonArray{inbound});
    return root;
}

} // namespace

class JsonConfigRepositoryTests : public QObject {
    Q_OBJECT

private slots:
    void loadMissingFileBuildsDefaultSongBirdConfig();
    void loadReadsCanonicalSongBirdStructure();
    void loadReadsLegacyConfigWithoutUdpRoutingAsRule();
    void loadKeepsExplicitDirectUdpRouting();
    void loadTreatsMissingServerConfigTypeAsVmess();
    void loadTrojanUsesTlsWhenSecurityIsMissing();
    void loadTrojanUsesTlsWhenSecurityIsEmpty();
    void loadTrojanKeepsExplicitNoneSecurity();
    void loadTrojanKeepsExplicitRealitySecurity();
    void loadVmessKeepsMissingSecurityEmpty();
    void loadVlessKeepsMissingSecurityEmpty();
    void loadAndSavePreservesMihomoServerCoreType();
    void loadMergesStateFileWithoutBlockingOnMissingOrInvalidState();
    void loadIgnoresLegacyOnlyFields();
    void loadDropsPortOverridesThatDisagreeWithTheLocalPort();
    void loadRestoresNewestBackupWhenPrimaryIsCorrupt();
    void loadSkipsCorruptBackupForOlderUsableOne();
    void loadReturnsEmptyWhenPrimaryAndBackupsAreCorrupt();
    void loadPreservesCorruptPrimaryBeforeRestoringBackup();
    void loadDoesNotPreserveCorruptPrimaryWhenNoBackupIsUsable();
    void loadRestoresOldFormatBackupAndRecoversStateKeysLeftInPrimaryUi();
    void loadRestoreKeepsCurrentSnapshotAndSessionOverBackups();
    void loadWarnsAndSaveRefusesWhenSchemaVersionIsNewer();
    void saveStateWritesOnlyTheStateFileAndSurvivesANewerSchema();
    void saveWritesCanonicalSongBirdStructure();
    void saveSkipsRewritingFilesWhoseContentDidNotChange();
    void saveRemovesEmptyStateFile();
    void saveReplacesExistingRootInsteadOfMerging();
    void saveKeepsCredentialItCannotDecode();
    void saveWritesCredentialsInPlainText();
    void saveRewritesDecodedCredentialAsPlainText();
    void textImportFailureNamesTheProtocolsItCouldNotUse();
    void subscriptionFetchFailureNamesTheProtocolsItCouldNotUse();
    void locationStateRoundTripsThroughTheStateFile();
    void groupActivationTargetRoundTripsThroughTheStateFile();
    void loadMigratesLegacyGroupActivationTargets();
    void udpRelayNoticeRoundTripsThroughTheStateFile();
    void subscriptionLastUpdatedRoundTripsAndDefaultsToNever();
    void saveReportsPrimaryConfigWriteFailure();
    void saveReportsStateWriteFailure();
    void saveReportsRuntimeStateWriteFailure();
    void stateSplitsBetweenUserAndRuntimeFiles();
    void legacyStateMergesWithRuntimeFileWinning();
    void concurrentWritersKeepEachOthersChangesAcrossRepeatedSaves();
    void saveFailsInsteadOfWritingWhenTheConfigLockIsHeld();
    void legacySplitKeepsLegacyCopyWhenRuntimeWriteFails();
    void deletingRuntimeStateKeepsUserState();
    void runtimeDirectoryLivesUnderLocalDataDirectory();
    void generatedConfigCleanupKeepsRuntimeRecords();
    void generatedConfigCleanupPreservesCustomSourcePaths();
    void corePidReadsMergeLegacyAndCurrentLocations();
    void corePidFileIsScopedPerInstance();
    void otherInstanceCorePidsExcludeOwnFile();
    void generatedConfigCleanupLeavesLegacyDirectoryToDefaultInstance();
    void legacyLocalStateIsNotReadByNonDefaultInstance();

private:
    void verifyServerSecurityRoundTrip(
        ConfigType configType, const QString& storedSecurity, const QString& expectedSecurity);
};

void JsonConfigRepositoryTests::loadMissingFileBuildsDefaultSongBirdConfig()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QVERIFY(!config.routeOnly);
    QCOMPARE(config.localPort, 10808);
    QCOMPARE(config.dns().directDns, QStringLiteral("https://223.5.5.5/dns-query"));
    QCOMPARE(config.dns().remoteDns, QStringLiteral("https://1.1.1.1/dns-query"));
    QCOMPARE(config.dns().bootstrapDns, QStringLiteral("https://223.5.5.5/dns-query"));
    // The same triple again, but reached through the member initialisers instead of through the
    // loader. They are separate code paths -- for a missing file the loader leaves these fields
    // alone and the defaults below are what the session actually runs on -- and the gate log line
    // that reports the resolvers in effect reports whichever one it was built from.
    //
    // Only spellings the app actually uses are asserted here.
    const Config defaultInit;
    QCOMPARE(defaultInit.dns().directDns, QStringLiteral("https://223.5.5.5/dns-query"));
    QCOMPARE(defaultInit.dns().remoteDns, QStringLiteral("https://1.1.1.1/dns-query"));
    QCOMPARE(defaultInit.dns().bootstrapDns, QStringLiteral("https://223.5.5.5/dns-query"));
    QVERIFY(!defaultInit.dns().defaultAllowInsecure);
    // `Config()` is the spelling the app's fallback paths use, so it has to carry the same default.
    QVERIFY(!Config().dns().defaultAllowInsecure);
    // The braced spellings are asserted too, and not for their own sake. Without the declared
    // constructor on DnsConfigState this toolchain (MSVC 19.29, /std:c++20, /Od /RTC1) puts the
    // three resolver stores one slot early for an empty brace list -- remoteDns took directDns's
    // value and bootstrapDns took remoteDns's -- so these five lines are what stops
    // `DnsConfigState() = default;` in Config.h from being deleted as redundant.
    const Config bracedConfig{};
    QCOMPARE(bracedConfig.dns().directDns, QStringLiteral("https://223.5.5.5/dns-query"));
    QCOMPARE(bracedConfig.dns().remoteDns, QStringLiteral("https://1.1.1.1/dns-query"));
    QCOMPARE(bracedConfig.dns().bootstrapDns, QStringLiteral("https://223.5.5.5/dns-query"));
    const DnsConfigState bracedDns{};
    QCOMPARE(bracedDns.remoteDns, QStringLiteral("https://1.1.1.1/dns-query"));
    QCOMPARE(bracedDns.bootstrapDns, QStringLiteral("https://223.5.5.5/dns-query"));
    QVERIFY(config.dns().enableCacheFile4Sbox);
    // Off by default: TLS verification stays on unless the user opts in. The key is only
    // written when it is turned on.
    QVERIFY(!config.dns().defaultAllowInsecure);
    QVERIFY(!config.ui().mainProxyEnabled);
    QCOMPARE(config.tun().tunModeItem.icmpRouting, QStringLiteral("rule"));
    // "rule", not "direct": TUN mode with UDP pinned to direct leaked the real public address
    // through WebRTC and QUIC, so the compatibility default was the wrong default.
    QCOMPARE(config.tun().tunModeItem.udpRouting, QStringLiteral("rule"));
    QVERIFY(!config.tun().tunModeItem.enableIPv6Address);
    QVERIFY(config.policy().coreTypeItems.size() > 0);
    QVERIFY(RoutingProfiles::routingItems(config.collection()).size() >= 3);
    QVERIFY(config.collection().servers.isEmpty());
    QVERIFY(config.collection().subscriptions.isEmpty());
}

void JsonConfigRepositoryTests::loadReadsCanonicalSongBirdStructure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeJsonFile(configPath, makeCanonicalRoot()));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QVERIFY(config.logEnabled);
    QCOMPARE(config.logLevel, QStringLiteral("warning"));
    QCOMPARE(config.currentIndexId, QStringLiteral("server-1"));
    QCOMPARE(config.localPort, 10809);
    QVERIFY(!config.udpEnabled);
    QVERIFY(!config.sniffingEnabled);
    QVERIFY(config.routeOnly);
    QVERIFY(config.allowLanConnection);
    QCOMPARE(config.inboundUser, QStringLiteral("tester"));
    QCOMPARE(config.inboundPassword, QStringLiteral("secret"));
    QCOMPARE(config.defaults().speedPingTestUrl, QStringLiteral("https://probe.example/test"));
    QCOMPARE(config.defaults().defIeProxyExceptions, QStringLiteral("localhost;127.*"));
    QVERIFY(config.muxEnabled);
    QCOMPARE(config.mux4SboxProtocol, QStringLiteral("smux"));
    QCOMPARE(config.mux4SboxMaxConnections, 16);
    QVERIFY(config.mux4SboxPadding.has_value());
    QVERIFY(config.mux4SboxPadding.value());
    QCOMPARE(config.sysProxyType, 2);
    QVERIFY(config.dns().enableFragment);
    QVERIFY(!config.dns().enableCacheFile4Sbox);
    QCOMPARE(config.dns().defaultFingerprint, QStringLiteral("chrome"));
    QCOMPARE(config.dns().defaultUserAgent, QStringLiteral("Mozilla/5.0"));
    QCOMPARE(config.dns().directDns, QStringLiteral("223.5.5.5"));
    QCOMPARE(config.dns().remoteDns, QStringLiteral("8.8.8.8"));
    QCOMPARE(config.dns().bootstrapDns, QStringLiteral("119.29.29.29"));
    QVERIFY(config.dns().fakeIp);
    QVERIFY(!config.dns().globalFakeIp);
    QVERIFY(config.dns().serveStale);
    QVERIFY(config.dns().parallelQuery);
    QCOMPARE(config.dns().directExpectedIps, QStringLiteral("geoip:cn"));
    QVERIFY(config.dns().useSystemHosts);
    QVERIFY(!config.dns().addCommonHosts);
    QVERIFY(!config.dns().blockBindingQuery);
    QCOMPARE(config.dns().domainStrategyForFreedom, QStringLiteral("UseIPv4"));
    QCOMPARE(config.dns().domainStrategyForProxy, QStringLiteral("UseIPv6"));
    QCOMPARE(config.dns().dnsHosts, QStringLiteral("example.com 1.2.3.4"));
    QVERIFY(config.dns().defaultAllowInsecure);
    QVERIFY(config.ignoreGeoUpdateCore);
    QCOMPARE(config.systemProxyAdvancedProtocol, QStringLiteral("http"));
    QVERIFY(config.checkPreReleaseUpdate);
    QVERIFY(!config.ui().showMainOnStartup);
    QVERIFY(config.ui().autoRunEnabled);
    QCOMPARE(config.ui().languageCode, QStringLiteral("en-US"));
    QCOMPARE(config.ui().themeName, QStringLiteral("Dark"));
    QCOMPARE(config.ui().mainLocationX, 10);
    QCOMPARE(config.ui().mainLocationY, 20);
    QCOMPARE(config.ui().mainSizeWidth, 1280);
    QCOMPARE(config.ui().mainSizeHeight, 720);
    QCOMPARE(config.ui().mainSelectedSubId, QStringLiteral("sub-1"));
    QCOMPARE(config.ui().mainServerLogSplitPercent, 55);
    QCOMPARE(config.ui().mainServerQrSplitPercent, 80);
    QVERIFY(config.ui().mainQrPreviewVisible);
    QVERIFY(config.ui().mainProxyEnabled);
    QCOMPARE(config.ui().mainColumnWidths.value(QStringLiteral("address")), 240);
    QVERIFY(config.tun().tunModeItem.enableTun);
    QVERIFY(!config.tun().tunModeItem.autoRoute);
    QVERIFY(!config.tun().tunModeItem.strictRoute);
    QCOMPARE(config.tun().tunModeItem.stack, QStringLiteral("mixed"));
    QCOMPARE(config.tun().tunModeItem.mtu, 1400);
    QVERIFY(config.tun().tunModeItem.enableIPv6Address);
    QCOMPARE(config.tun().tunModeItem.icmpRouting, QStringLiteral("direct"));
    QCOMPARE(config.tun().tunModeItem.udpRouting, QStringLiteral("rule"));
    QVERIFY(config.tun().tunModeItem.enableLegacyProtect);
    QCOMPARE(config.collection().servers.size(), 1);
    QCOMPARE(config.collection().servers.constFirst().configType, ConfigType::Trojan);
    QCOMPARE(config.collection().servers.constFirst().coreType, CoreType::SingBox);
    QCOMPARE(config.collection().servers.constFirst().subId, QStringLiteral("sub-1"));
    QVERIFY(config.collection().servers.constFirst().muxEnabled.has_value());
    QVERIFY(!config.collection().servers.constFirst().muxEnabled.value());
    QCOMPARE(config.collection().servers.constFirst().finalmask, QStringLiteral("{\"udp\":[{\"type\":\"mkcp-original\"}]}"));
    QCOMPARE(config.collection().servers.constFirst().cert, QStringLiteral("-----BEGIN CERTIFICATE-----"));
    QCOMPARE(config.collection().servers.constFirst().certSha, QStringLiteral("sha256/example"));
    QCOMPARE(config.collection().servers.constFirst().packetEncoding, QStringLiteral("xudp"));
    QCOMPARE(config.collection().servers.constFirst().mldsa65Verify, QStringLiteral("mldsa-key"));
    QCOMPARE(config.collection().servers.constFirst().echConfigList, QStringLiteral("ECHCONFIGBASE64"));
    QCOMPARE(config.collection().servers.constFirst().echForceQuery, QStringLiteral("half"));
    QCOMPARE(config.collection().servers.constFirst().idleSessionCheckInterval, QStringLiteral("30s"));
    QCOMPARE(config.collection().servers.constFirst().idleSessionTimeout, QStringLiteral("30s"));
    QCOMPARE(config.collection().servers.constFirst().minIdleSession, QStringLiteral("5"));
    QCOMPARE(config.collection().subscriptions.size(), 1);
    QCOMPARE(config.collection().subscriptions.constFirst().remarks, QStringLiteral("feed"));
    // The canonical file selects a removed custom routing mode: it falls
    // back to Rule and the load warning says so; custom rules survive.
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
    QVERIFY(repository.lastLoadWarning().contains(QStringLiteral("Custom routing modes were removed")));
    const QStringList expectedRuleProcess{QStringLiteral("chrome.exe")};
    QCOMPARE(config.collection().routingCustomRules.size(), 1);
    QCOMPARE(config.collection().routingCustomRules.constFirst().network, QStringLiteral("tcp,udp"));
    QCOMPARE(config.collection().routingCustomRules.constFirst().process, expectedRuleProcess);
    QCOMPARE(config.policy().coreTypeItems.size(), 1);
    QCOMPARE(config.policy().coreTypeItems.constFirst().configType, static_cast<int>(ConfigType::Trojan));
    QCOMPARE(config.policy().coreTypeItems.constFirst().coreType, static_cast<int>(CoreType::SingBox));
}

// The UDP routing key is only written when it is not the default, so every file written before
// the default changed has no such key at all. Reading it as "rule" is the deliberate flip that
// closes the WebRTC/QUIC leak; this test is the one that says the flip was intended rather than
// an oversight.
void JsonConfigRepositoryTests::loadReadsLegacyConfigWithoutUdpRoutingAsRule()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QJsonObject root = makeCanonicalRoot();
    QJsonObject tun = root.value(QStringLiteral("tunModeItem")).toObject();
    tun.remove(QStringLiteral("udpRouting"));
    QVERIFY(!tun.contains(QStringLiteral("udpRouting")));
    root.insert(QStringLiteral("tunModeItem"), tun);

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();
    QCOMPARE(config.tun().tunModeItem.udpRouting, QStringLiteral("rule"));
}

void JsonConfigRepositoryTests::loadKeepsExplicitDirectUdpRouting()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QJsonObject root = makeCanonicalRoot();
    QJsonObject tun = root.value(QStringLiteral("tunModeItem")).toObject();
    tun.insert(QStringLiteral("udpRouting"), QStringLiteral("direct"));
    root.insert(QStringLiteral("tunModeItem"), tun);

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();
    QCOMPARE(config.tun().tunModeItem.udpRouting, QStringLiteral("direct"));
}

void JsonConfigRepositoryTests::loadTreatsMissingServerConfigTypeAsVmess()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("vmess-server"));
    server.insert(QStringLiteral("address"), QStringLiteral("159.13.48.30"));
    server.insert(QStringLiteral("port"), 13668);
    server.insert(QStringLiteral("id"), QStringLiteral("7011399b-5745-4395-82c3-cfafe486e863"));

    QJsonObject root;
    root.insert(QStringLiteral("servers"), QJsonArray{server});
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QCOMPARE(config.collection().servers.size(), 1);
    QCOMPARE(config.collection().servers.constFirst().configType, ConfigType::VMess);
}

void JsonConfigRepositoryTests::loadTrojanUsesTlsWhenSecurityIsMissing()
{
    verifyServerSecurityRoundTrip(ConfigType::Trojan, QString(), QStringLiteral("tls"));
}

void JsonConfigRepositoryTests::loadTrojanUsesTlsWhenSecurityIsEmpty()
{
    verifyServerSecurityRoundTrip(ConfigType::Trojan, QStringLiteral(""), QStringLiteral("tls"));
}

void JsonConfigRepositoryTests::loadTrojanKeepsExplicitNoneSecurity()
{
    verifyServerSecurityRoundTrip(ConfigType::Trojan, QStringLiteral("none"), QStringLiteral("none"));
}

void JsonConfigRepositoryTests::loadTrojanKeepsExplicitRealitySecurity()
{
    verifyServerSecurityRoundTrip(ConfigType::Trojan, QStringLiteral("reality"), QStringLiteral("reality"));
}

void JsonConfigRepositoryTests::loadVmessKeepsMissingSecurityEmpty()
{
    verifyServerSecurityRoundTrip(ConfigType::VMess, QString(), QString());
}

void JsonConfigRepositoryTests::loadVlessKeepsMissingSecurityEmpty()
{
    verifyServerSecurityRoundTrip(ConfigType::VLESS, QString(), QString());
}

void JsonConfigRepositoryTests::verifyServerSecurityRoundTrip(
    ConfigType configType, const QString& storedSecurity, const QString& expectedSecurity)
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QJsonObject server{
        {QStringLiteral("indexId"), QStringLiteral("server")},
        {QStringLiteral("configType"), static_cast<int>(configType)},
        {QStringLiteral("address"), QStringLiteral("example.com")},
        {QStringLiteral("port"), 443},
        {QStringLiteral("id"), QStringLiteral("password")},
        {QStringLiteral("sni"), QStringLiteral("tls.example.com")},
        {QStringLiteral("allowInsecure"), QStringLiteral("true")}};
    if (!storedSecurity.isNull()) {
        server.insert(QStringLiteral("streamSecurity"), storedSecurity);
    }
    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeJsonFile(configPath, QJsonObject{{QStringLiteral("servers"), QJsonArray{server}}}));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();
    QCOMPARE(config.collection().servers.size(), 1);
    const VmessItem loaded = config.collection().servers.constFirst();
    QCOMPARE(loaded.streamSecurity, expectedSecurity);
    QCOMPARE(loaded.sni, QStringLiteral("tls.example.com"));
    QCOMPARE(loaded.allowInsecure, QStringLiteral("true"));
    QVERIFY(repository.save(config));
    QCOMPARE(repository.load().collection().servers.constFirst().streamSecurity, expectedSecurity);
}

void JsonConfigRepositoryTests::loadAndSavePreservesMihomoServerCoreType()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("mihomo-server"));
    server.insert(QStringLiteral("configType"), static_cast<int>(ConfigType::VMess));
    server.insert(QStringLiteral("coreType"), static_cast<int>(CoreType::Mihomo));
    server.insert(QStringLiteral("address"), QStringLiteral("example.com"));
    server.insert(QStringLiteral("port"), 443);
    server.insert(QStringLiteral("id"), QStringLiteral("11111111-1111-1111-1111-111111111111"));

    QJsonObject root;
    root.insert(QStringLiteral("servers"), QJsonArray{server});
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config = repository.load();

    QCOMPARE(config.collection().servers.size(), 1);
    QCOMPARE(config.collection().servers.constFirst().coreType, CoreType::Mihomo);

    QVERIFY(repository.save(config));

    const QJsonObject savedRoot = readJsonFile(configPath);
    const QJsonObject savedServer = savedRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QCOMPARE(savedServer.value(QStringLiteral("coreType")).toInt(), static_cast<int>(CoreType::Mihomo));
}

void JsonConfigRepositoryTests::loadMergesStateFileWithoutBlockingOnMissingOrInvalidState()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeJsonFile(configPath, makeCanonicalRoot()));

    QJsonObject stateUi;
    stateUi.insert(QStringLiteral("mainLocationX"), 99);
    stateUi.insert(QStringLiteral("mainSelectedSubscriptionId"), QStringLiteral("override-sub"));
    stateUi.insert(QStringLiteral("settingsRoutingRuleTabKey"), QStringLiteral("override-tab"));
    stateUi.insert(QStringLiteral("mainProxyEnabled"), true);

    QJsonObject serverState;
    serverState.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    serverState.insert(QStringLiteral("testResult"), QStringLiteral("42 ms"));

    QJsonObject stateRoot;
    stateRoot.insert(QStringLiteral("ui"), stateUi);
    stateRoot.insert(QStringLiteral("serverStates"), QJsonArray{serverState});
    QVERIFY(writeJsonFile(makeStatePath(tempDir), stateRoot));

    // The seeded file is the legacy whole-document form: testResult sits in
    // the beside-config file, and with no runtime state file yet it must
    // still be read from there.
    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.ui().mainLocationX, 99);
    QCOMPARE(config.ui().mainSelectedSubId, QStringLiteral("override-sub"));
    QVERIFY(config.ui().mainProxyEnabled);
    QCOMPARE(config.collection().servers.constFirst().testResult, QStringLiteral("42 ms"));

    QFile invalidState(makeStatePath(tempDir));
    QVERIFY(invalidState.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));
    QVERIFY(invalidState.write("{invalid-json") >= 0);
    invalidState.close();

    config = repository.load();
    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.currentIndexId, QStringLiteral("server-1"));
    QVERIFY(config.collection().servers.size() == 1);
    QVERIFY(!repository.lastLoadWarning().isEmpty());
    QVERIFY(repository.save(config));
    const QStringList backups = QDir(tempDir.path()).entryList(
        QStringList{QFileInfo(makeStatePath(tempDir)).fileName() + QStringLiteral(".corrupt-*")}, QDir::Files);
    QCOMPARE(backups.size(), 1);
    QFile backup(QDir(tempDir.path()).filePath(backups.constFirst()));
    QVERIFY(backup.open(QIODevice::ReadOnly));
    QCOMPARE(backup.readAll(), QByteArray("{invalid-json"));
}

void JsonConfigRepositoryTests::loadIgnoresLegacyOnlyFields()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    QJsonObject uiItem;
    uiItem.insert(QStringLiteral("mainProxyEnabled"), true);

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("legacy-server"));
    server.insert(QStringLiteral("configType"), 1);
    server.insert(QStringLiteral("address"), QStringLiteral("9.9.9.9"));
    server.insert(QStringLiteral("port"), 443);
    server.insert(QStringLiteral("subid"), QStringLiteral("legacy-sub"));

    QJsonObject root;
    root.insert(QStringLiteral("defUserAgent"), QStringLiteral("LegacyAgent"));
    root.insert(QStringLiteral("uiItem"), uiItem);
    root.insert(QStringLiteral("vmess"), QJsonArray{server});
    root.insert(QStringLiteral("subItem"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("legacy-sub")}}});
    root.insert(QStringLiteral("routings"), QJsonArray{QJsonObject{{QStringLiteral("remarks"), QStringLiteral("legacy-route")}}});
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QVERIFY(config.dns().defaultUserAgent.isEmpty());
    QVERIFY(!config.ui().mainProxyEnabled);
    QVERIFY(config.collection().servers.isEmpty());
    QVERIFY(config.collection().subscriptions.isEmpty());
    QVERIFY(RoutingProfiles::routingItems(config.collection()).size() >= 3);
}

// `localHttpPort` / `localLocationProbePort` are derived, not stored. The app computes
// `localPort + 1` and `localPort + 103` on every start but never writes
// them: JsonConfigRootSerialization reads and writes only `localPort`, so a value saved into the
// inbound block by anyone else is dropped on load. This case exists to keep that story true in both
// directions -- the keys are ignored on read and absent on write.
//
// The alternative was serialising both keys, which is a real option with a real cost: five other
// cases in this suite compare the state file against an exact object, so their expectations would
// have to grow two keys each. It was not taken, and that is a size decision, not a finding that the
// path does not converge.
//
// What it means for the stale-override defence: `clearStaleOverrides()` still matters, because
// a runtime start and the settings dialog can both leave a stale override in memory for
// the rest of the session. It is not protecting the file -- nothing can write the field there.
void JsonConfigRepositoryTests::loadDropsPortOverridesThatDisagreeWithTheLocalPort()
{
    QTemporaryDir staleDir;
    QVERIFY(staleDir.isValid());

    QJsonObject staleInbound;
    staleInbound.insert(QStringLiteral("localPort"), 20808);
    staleInbound.insert(QStringLiteral("localHttpPort"), 10809);
    staleInbound.insert(QStringLiteral("localLocationProbePort"), 10911);
    QJsonObject staleRoot;
    staleRoot.insert(QStringLiteral("inbound"), QJsonArray{staleInbound});
    QVERIFY(writeJsonFile(makeConfigPath(staleDir), staleRoot));

    JsonConfigRepository staleRepository(makeConfigPath(staleDir));
    const Config reloaded = staleRepository.load();
    QVERIFY(staleRepository.lastLoadError().isEmpty());
    QCOMPARE(reloaded.localPort, 20808);
    // Disagreeing, and agreeing with the base port: both end up 0, because the file is not a source
    // for these two fields at all. 20809 / 20911 below used to be expected here, and reading them
    // back as 0 is what proves the load path never parses the keys.
    QCOMPARE(reloaded.localHttpPort, 0);
    QCOMPARE(reloaded.localLocationProbePort, 0);

    QTemporaryDir matchingDir;
    QVERIFY(matchingDir.isValid());

    QJsonObject matchingInbound;
    matchingInbound.insert(QStringLiteral("localPort"), 20808);
    matchingInbound.insert(QStringLiteral("localHttpPort"), 20809);
    matchingInbound.insert(QStringLiteral("localLocationProbePort"), 20911);
    QJsonObject matchingRoot;
    matchingRoot.insert(QStringLiteral("inbound"), QJsonArray{matchingInbound});
    QVERIFY(writeJsonFile(makeConfigPath(matchingDir), matchingRoot));

    JsonConfigRepository matchingRepository(makeConfigPath(matchingDir));
    const Config kept = matchingRepository.load();
    QVERIFY(matchingRepository.lastLoadError().isEmpty());
    QCOMPARE(kept.localPort, 20808);
    QCOMPARE(kept.localHttpPort, 0);
    QCOMPARE(kept.localLocationProbePort, 0);

    // The same two fields must not come back on save either, or the round trip would disagree with
    // the load half above on the second pass.
    Config roundTrip;
    roundTrip.localPort = 20808;
    roundTrip.localHttpPort = 20809;
    roundTrip.localLocationProbePort = 20911;
    JsonConfigRepository writer(makeConfigPath(matchingDir));
    QVERIFY(writer.save(roundTrip));

    const QJsonObject writtenRoot = readJsonFile(makeConfigPath(matchingDir));
    const QJsonArray writtenInbound = writtenRoot.value(QStringLiteral("inbound")).toArray();
    QCOMPARE(writtenInbound.size(), 1);
    const QJsonObject written = writtenInbound.first().toObject();
    QCOMPARE(written.value(QStringLiteral("localPort")).toInt(), 20808);
    QVERIFY(!written.contains(QStringLiteral("localHttpPort")));
    QVERIFY(!written.contains(QStringLiteral("localLocationProbePort")));
}

void JsonConfigRepositoryTests::loadRestoresNewestBackupWhenPrimaryIsCorrupt()
{
    // A corrupt primary used to load as an empty config, which the next save would persist
    // over the user's data. The newest backup is restored onto the primary path instead,
    // the load reports no error, and the recovery is recorded as a warning.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));
    QVERIFY(writeJsonFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        makeRootWithLocalPort(10811)));
    QVERIFY(writeJsonFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_11_00_00_000.json")),
        makeRootWithLocalPort(10812)));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.localPort, 10812);
    QVERIFY2(!repository.lastLoadWarning().isEmpty(), qPrintable(repository.lastLoadWarning()));
    QVERIFY2(repository.lastLoadWarning().contains(QStringLiteral("songbird_2026_11_18_11_00_00_000.json")),
             qPrintable(repository.lastLoadWarning()));
    // The restore is on disk, not just in memory: a fresh load reads the backup's config.
    JsonConfigRepository reloaded(configPath);
    QCOMPARE(reloaded.load().localPort, 10812);
    QVERIFY(reloaded.lastLoadError().isEmpty());
}

void JsonConfigRepositoryTests::loadSkipsCorruptBackupForOlderUsableOne()
{
    // Backups are tried newest-first and a corrupt one is skipped, not fatal.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));
    QVERIFY(writeJsonFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        makeRootWithLocalPort(10811)));
    QVERIFY(writeTextFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_11_00_00_000.json")),
        QStringLiteral("{ not json either")));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.localPort, 10811);
    QVERIFY(!repository.lastLoadWarning().isEmpty());
}

void JsonConfigRepositoryTests::loadReturnsEmptyWhenPrimaryAndBackupsAreCorrupt()
{
    // No usable backup: the load still fails with the primary's error, not a backup's,
    // and the config stays empty rather than half-restored.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));
    QVERIFY(writeTextFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        QStringLiteral("{ not json either")));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(!repository.lastLoadError().isEmpty());
    QVERIFY(config.collection().servers.isEmpty());
    QVERIFY(repository.lastLoadWarning().isEmpty());
}

void JsonConfigRepositoryTests::loadPreservesCorruptPrimaryBeforeRestoringBackup()
{
    // The automatic restore overwrites the corrupt primary, which until then is the only
    // copy of whatever the user had -- a truncated write, a hand edit, a newer schema.
    // It is copied aside first, with the state file's ".corrupt-<uuid>" naming, and the
    // warning names the copy so the user can find it.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));
    QVERIFY(writeJsonFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        makeRootWithLocalPort(10811)));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.localPort, 10811);

    const QStringList preserved = QDir(tempDir.path()).entryList(
        QStringList{QStringLiteral("songbird.json.corrupt-*")}, QDir::Files);
    QCOMPARE(preserved.size(), 1);
    QFile preservedFile(QDir(tempDir.path()).filePath(preserved.constFirst()));
    QVERIFY(preservedFile.open(QIODevice::ReadOnly));
    QCOMPARE(preservedFile.readAll(), QByteArray("{ not json"));
    QVERIFY2(repository.lastLoadWarning().contains(preserved.constFirst()),
             qPrintable(repository.lastLoadWarning()));
}

void JsonConfigRepositoryTests::loadDoesNotPreserveCorruptPrimaryWhenNoBackupIsUsable()
{
    // With no usable backup nothing overwrites the primary, so nothing is copied aside
    // either: preserving unconditionally would leave a fresh copy on every start for as
    // long as the primary stays corrupt.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));
    QVERIFY(writeTextFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        QStringLiteral("{ not json either")));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(!repository.lastLoadError().isEmpty());
    QVERIFY(config.collection().servers.isEmpty());
    QVERIFY(QDir(tempDir.path())
                .entryList(QStringList{QStringLiteral("songbird.json.corrupt-*")}, QDir::Files)
                .isEmpty());
    QFile primary(configPath);
    QVERIFY(primary.open(QIODevice::ReadOnly));
    QCOMPARE(primary.readAll(), QByteArray("{ not json"));
}

void JsonConfigRepositoryTests::loadRestoresOldFormatBackupAndRecoversStateKeysLeftInPrimaryUi()
{
    // A backup written before favorite/locationOverride were carried and before the
    // portable ui keys were extracted: it still restores, the portable ui keys merged into
    // its primary document are recovered into the state file, and the fields it never
    // carried are simply absent rather than fatal. The session key it merged is stripped,
    // not recovered -- session state does not travel with a restore.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));

    QJsonObject backupRoot = makeRootWithLocalPort(10813);
    QJsonObject ui = backupRoot.value(QStringLiteral("ui")).toObject();
    ui.insert(QStringLiteral("mainGroupByLocation"), true);
    ui.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("US"));
    backupRoot.insert(QStringLiteral("ui"), ui);
    QJsonArray servers = backupRoot.value(QStringLiteral("servers")).toArray();
    QJsonObject server = servers.at(0).toObject();
    server.insert(QStringLiteral("testResult"), QStringLiteral("42ms"));
    servers[0] = server;
    backupRoot.insert(QStringLiteral("servers"), servers);
    QVERIFY(writeJsonFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        backupRoot));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.localPort, 10813);
    QVERIFY(config.ui().mainGroupByLocation);
    QVERIFY(config.ui().activeLocationGroupId.isEmpty());

    const QJsonObject stateRoot = readJsonFile(makeStatePath(tempDir));
    QVERIFY(!stateRoot.value(QStringLiteral("ui")).toObject()
                 .contains(QStringLiteral("activeLocationGroupId")));
    // testResult is a stale measurement, not user data: backups no longer
    // carry it, and restoring an older backup that still merged it does
    // not resurrect it into the runtime state file either.
    QVERIFY(!stateRoot.contains(QStringLiteral("systemProxySnapshot")));
    const QJsonObject runtimeRoot = readJsonFile(repository.runtimeStateConfigPath());
    const QJsonArray runtimeServerStates =
        runtimeRoot.value(QStringLiteral("serverStates")).toArray();
    QVERIFY(runtimeServerStates.isEmpty()
            || !runtimeServerStates.at(0).toObject().contains(QStringLiteral("testResult")));

    const QJsonObject restoredPrimary = readJsonFile(configPath);
    QVERIFY(!restoredPrimary.value(QStringLiteral("ui")).toObject()
                 .contains(QStringLiteral("activeLocationGroupId")));
    QVERIFY(!restoredPrimary.contains(QStringLiteral("systemProxySnapshot")));
}

void JsonConfigRepositoryTests::loadRestoreKeepsCurrentSnapshotAndSessionOverBackups()
{
    // The snapshot and the session keys describe this machine's live session, so a restore
    // neither imports the backup's nor destroys the current ones: the state file is
    // replaced wholesale, and without preservation the captured system proxy settings
    // teardown needs would be lost to an unrelated backup.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeTextFile(configPath, QStringLiteral("{ not json")));

    QJsonObject currentUi;
    currentUi.insert(QStringLiteral("mainProxyEnabled"), true);
    currentUi.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("JP"));
    QJsonObject currentSnapshot;
    currentSnapshot.insert(QStringLiteral("enabled"), true);
    currentSnapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:8080"));
    QJsonObject currentState;
    currentState.insert(QStringLiteral("ui"), currentUi);
    currentState.insert(QStringLiteral("systemProxySnapshot"), currentSnapshot);
    QVERIFY(writeJsonFile(makeStatePath(tempDir), currentState));

    QJsonObject backupRoot = makeRootWithLocalPort(10814);
    QJsonObject backupUi = backupRoot.value(QStringLiteral("ui")).toObject();
    backupUi.insert(QStringLiteral("mainProxyEnabled"), true);
    backupUi.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("US"));
    backupUi.insert(QStringLiteral("mainGroupByLocation"), true);
    backupRoot.insert(QStringLiteral("ui"), backupUi);
    QJsonObject backupSnapshot;
    backupSnapshot.insert(QStringLiteral("enabled"), true);
    backupSnapshot.insert(QStringLiteral("server"), QStringLiteral("10.0.0.9:3128"));
    backupRoot.insert(QStringLiteral("systemProxySnapshot"), backupSnapshot);
    QVERIFY(writeJsonFile(
        makeBackupPath(tempDir, QStringLiteral("songbird_2026_11_18_10_00_00_000.json")),
        backupRoot));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.localPort, 10814);
    // Portable preferences come from the backup; the session stays this machine's.
    QVERIFY(config.ui().mainGroupByLocation);
    QVERIFY(config.ui().mainProxyEnabled);
    QCOMPARE(config.ui().activeLocationGroupId, QStringLiteral("JP"));
    QVERIFY(config.systemProxySnapshot().valid);
    QCOMPARE(config.systemProxySnapshot().server.value_or(QString()),
             QStringLiteral("127.0.0.1:8080"));

    // The preserved snapshot lands in the runtime state file, not the
    // user state file beside the config.
    const QJsonObject stateRoot = readJsonFile(makeStatePath(tempDir));
    QVERIFY(!stateRoot.contains(QStringLiteral("systemProxySnapshot")));
    const QJsonObject runtimeRoot = readJsonFile(repository.runtimeStateConfigPath());
    QCOMPARE(runtimeRoot.value(QStringLiteral("systemProxySnapshot")).toObject(), currentSnapshot);
    const QJsonObject restoredPrimary = readJsonFile(configPath);
    QVERIFY(!restoredPrimary.contains(QStringLiteral("systemProxySnapshot")));
    QVERIFY(!restoredPrimary.value(QStringLiteral("ui")).toObject()
                 .contains(QStringLiteral("mainProxyEnabled")));
}

void JsonConfigRepositoryTests::loadWarnsAndSaveRefusesWhenSchemaVersionIsNewer()
{
    // A config written by a newer build loads -- the known fields still read -- but the
    // warning is recorded and the whole save is refused, so the unknown fields are never
    // silently dropped by an overwrite.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QJsonObject root = makeCanonicalRoot();
    root.insert(QStringLiteral("schemaVersion"), 99);
    QVERIFY(writeJsonFile(configPath, root));

    QFile beforeFile(configPath);
    QVERIFY(beforeFile.open(QIODevice::ReadOnly));
    const QByteArray beforeBytes = beforeFile.readAll();
    beforeFile.close();

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();

    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(config.localPort, 10809);
    QVERIFY2(repository.lastLoadWarning().contains(QStringLiteral("99")),
             qPrintable(repository.lastLoadWarning()));

    QVERIFY(!repository.save(config));
    QVERIFY2(repository.lastSaveError().contains(QStringLiteral("newer"), Qt::CaseInsensitive),
             qPrintable(repository.lastSaveError()));
    QVERIFY2(repository.lastSaveError().contains(QStringLiteral("99")),
             qPrintable(repository.lastSaveError()));

    QFile afterFile(configPath);
    QVERIFY(afterFile.open(QIODevice::ReadOnly));
    QCOMPARE(afterFile.readAll(), beforeBytes);
}

void JsonConfigRepositoryTests::saveStateWritesOnlyTheStateFileAndSurvivesANewerSchema()
{
    // The pending app update marker lives in the state file and must stay
    // writable -- and clearable -- when the primary cannot be saved: recording
    // it is what lets the next start report a failed install, clearing it is
    // what makes that report happen exactly once. A primary written by a
    // newer build refuses save() outright, so saveState() must not be gated
    // on the same refusal, and must not touch the primary bytes.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    QJsonObject root = makeCanonicalRoot();
    root.insert(QStringLiteral("schemaVersion"), 99);
    QVERIFY(writeJsonFile(configPath, root));

    QFile beforeFile(configPath);
    QVERIFY(beforeFile.open(QIODevice::ReadOnly));
    const QByteArray beforeBytes = beforeFile.readAll();
    beforeFile.close();

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config = repository.load();
    QVERIFY(!repository.save(config));

    config.ui().pendingAppUpdateVersion = QStringLiteral("v9.9.9");
    config.ui().pendingAppUpdateStartedAtMs = 1767225600123LL;
    QVERIFY2(repository.saveState(config), qPrintable(repository.lastSaveError()));

    QFile afterFile(configPath);
    QVERIFY(afterFile.open(QIODevice::ReadOnly));
    QCOMPARE(afterFile.readAll(), beforeBytes);

    // A fresh repository reads the marker back, and clearing it through the
    // same path removes it -- the record/clear pair the update flow relies on.
    JsonConfigRepository reread(configPath, makeRuntimeStateDirectory(tempDir));
    Config reloaded = reread.load();
    QCOMPARE(reloaded.ui().pendingAppUpdateVersion, QStringLiteral("v9.9.9"));
    QCOMPARE(reloaded.ui().pendingAppUpdateStartedAtMs, 1767225600123LL);

    reloaded.ui().pendingAppUpdateVersion.clear();
    reloaded.ui().pendingAppUpdateStartedAtMs = 0;
    QVERIFY2(reread.saveState(reloaded), qPrintable(reread.lastSaveError()));

    JsonConfigRepository cleared(configPath, makeRuntimeStateDirectory(tempDir));
    const Config clearedConfig = cleared.load();
    QVERIFY(clearedConfig.ui().pendingAppUpdateVersion.isEmpty());
    QCOMPARE(clearedConfig.ui().pendingAppUpdateStartedAtMs, qint64{0});
}

void JsonConfigRepositoryTests::subscriptionLastUpdatedRoundTripsAndDefaultsToNever()
{
    // The refresh time is what the tab hover text and the subscriptions table report, so it has to
    // survive a save/load cycle -- and a config written before this field existed has to read as
    // "never" rather than as an arbitrary instant (an absent JSON value is 0, which is the
    // sentinel, but only because the reader says so explicitly).
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const qint64 stamped = 1767225600123LL;
    SubItem item = makeSubscription();
    item.lastUpdatedAtMs = stamped;

    Config config;
    config.collection().subscriptions = {item};

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    QVERIFY(repository.save(config));

    const Config reloaded = repository.load();
    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(reloaded.collection().subscriptions.size(), 1);
    QCOMPARE(reloaded.collection().subscriptions.at(0).lastUpdatedAtMs, stamped);

    // A subscription nobody has refreshed writes no key at all, rather than a literal 0.
    Config untouched;
    untouched.collection().subscriptions = {makeSubscription()};
    QVERIFY(repository.save(untouched));
    QFile file(makeConfigPath(tempDir));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray raw = file.readAll();
    file.close();
    QVERIFY2(!raw.contains("lastUpdatedAtMs"), raw.constData());
    QCOMPARE(repository.load().collection().subscriptions.at(0).lastUpdatedAtMs, qint64(0));
}

void JsonConfigRepositoryTests::groupActivationTargetRoundTripsThroughTheStateFile()
{
    // The group activation target is session state like mainProxyEnabled: it lives in the
    // state file so a restart restores the group session, and never leaks into the primary
    // config.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    Config config;
    config.collection().servers = {makeServer()};
    config.ui().mainProxyEnabled = true;
    config.ui().activeLocationGroupId = QStringLiteral("US");

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    QVERIFY(repository.save(config));

    const QJsonObject stateUi = readJsonFile(makeStatePath(tempDir)).value(QStringLiteral("ui")).toObject();
    QCOMPARE(stateUi.value(QStringLiteral("activeLocationGroupId")).toString(), QStringLiteral("US"));
    QVERIFY(!QJsonDocument(readJsonFile(makeConfigPath(tempDir))).toJson().contains("activeLocationGroupId"));

    const Config reloaded = repository.load();
    QCOMPARE(reloaded.ui().activeLocationGroupId, QStringLiteral("US"));

    // Clearing the target (single-node activation) removes the key, so a stale group id can
    // never resurrect group mode after the user switched back to a node.
    Config cleared = reloaded;
    cleared.ui().activeLocationGroupId.clear();
    QVERIFY(repository.save(cleared));
    QVERIFY(!readJsonFile(makeStatePath(tempDir))
                 .value(QStringLiteral("ui"))
                 .toObject()
                 .contains(QStringLiteral("activeLocationGroupId")));
}

void JsonConfigRepositoryTests::loadMigratesLegacyGroupActivationTargets()
{
    // A state file written by an older version may name OTHER as the activation target, in any
    // case. OTHER is never a group, so the load drops the target (the restored session is the
    // current node on its own); a known id in another case is canonicalised so the membership
    // predicate (case-sensitive) finds its members; an empty or unknown id must not crash and
    // leaves nothing that reads as OTHER.
    struct Case {
        QString persisted;
        QString expected;
    };
    const QList<Case> cases{
        {QStringLiteral("OTHER"), QString()},
        {QStringLiteral("other"), QString()},
        {QStringLiteral(" Other "), QString()},
        {QStringLiteral("us"), QStringLiteral("US")},
        {QStringLiteral("favorite"), QStringLiteral("FAVORITE")},
        {QStringLiteral("FAVORITE"), QStringLiteral("FAVORITE")},
        {QString(), QString()},
        {QStringLiteral("XX"), QStringLiteral("XX")},
    };
    for (const Case& testCase : cases) {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        Config config;
        config.collection().servers = {makeServer()};
        config.ui().mainProxyEnabled = true;
        config.ui().activeLocationGroupId = QStringLiteral("US");
        JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
        QVERIFY(repository.save(config));

        QJsonObject state = readJsonFile(makeStatePath(tempDir));
        QJsonObject ui = state.value(QStringLiteral("ui")).toObject();
        ui.insert(QStringLiteral("activeLocationGroupId"), testCase.persisted);
        state.insert(QStringLiteral("ui"), ui);
        QVERIFY(writeJsonFile(makeStatePath(tempDir), state));

        const Config reloaded = repository.load();
        QVERIFY2(reloaded.ui().activeLocationGroupId == testCase.expected,
            qPrintable(QStringLiteral("'%1' loaded as '%2'")
                           .arg(testCase.persisted, reloaded.ui().activeLocationGroupId)));
        QVERIFY(reloaded.ui().mainProxyEnabled);
    }
}

void JsonConfigRepositoryTests::udpRelayNoticeRoundTripsThroughTheStateFile()
{
    // "The UDP notice has been shown" is history about this machine, not about a node: it belongs
    // in the .state.json beside the other UI state, so a config file copied to another machine
    // starts with the notice unspent.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    Config config;
    config.collection().servers = {makeServer()};
    config.ui().udpRelayNoticeShown = true;
    config.ui().pendingAppUpdateVersion = QStringLiteral("v9.9.9");
    config.ui().pendingAppUpdateStartedAtMs = 1765684800000;

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    QVERIFY(repository.save(config));

    QVERIFY(readJsonFile(makeStatePath(tempDir))
                .value(QStringLiteral("ui"))
                .toObject()
                .value(QStringLiteral("udpRelayNoticeShown"))
                .toBool());
    QVERIFY(!QJsonDocument(readJsonFile(makeConfigPath(tempDir)))
                 .toJson()
                 .contains("udpRelayNoticeShown"));

    const Config reloaded = repository.load();
    QVERIFY(reloaded.ui().udpRelayNoticeShown);
    // The pending-update marker is machine-local state too: it round-trips through the
    // state file and never appears in the primary config.
    QCOMPARE(reloaded.ui().pendingAppUpdateVersion, QStringLiteral("v9.9.9"));
    QCOMPARE(reloaded.ui().pendingAppUpdateStartedAtMs, qint64{1765684800000});
    QVERIFY(!QJsonDocument(readJsonFile(makeConfigPath(tempDir)))
                 .toJson()
                 .contains("pendingAppUpdateVersion"));

    // Unspent writes no key at all, so a profile that never saw the failure keeps a state file
    // without this field and reads back false.
    Config cleared = reloaded;
    cleared.ui().udpRelayNoticeShown = false;
    cleared.ui().pendingAppUpdateVersion.clear();
    cleared.ui().pendingAppUpdateStartedAtMs = 0;
    QVERIFY(repository.save(cleared));
    QVERIFY(!readJsonFile(makeStatePath(tempDir))
                 .value(QStringLiteral("ui"))
                 .toObject()
                 .contains(QStringLiteral("udpRelayNoticeShown")));
    QVERIFY(!repository.load().ui().udpRelayNoticeShown);
    QVERIFY(repository.load().ui().pendingAppUpdateVersion.isEmpty());
    QCOMPARE(repository.load().ui().pendingAppUpdateStartedAtMs, qint64{0});
}

void JsonConfigRepositoryTests::locationStateRoundTripsThroughTheStateFile()
{
    // Location grouping is hand-made state: it belongs in the user state file beside the config
    // (unlike the testResult measurement, which is runtime state), and it must survive a restart
    // without touching the primary config -- subscriptions, subIds and server order are the
    // config file's business, and grouping must not leak into it.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    Config config;
    config.collection().servers = {makeServer()};
    config.collection().servers[0].locationOverride = QStringLiteral("JP");
    config.collection().servers[0].favorite = true;
    config.ui().mainGroupByLocation = true;
    config.ui().mainSelectedLocationId = QStringLiteral("JP");

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    QVERIFY(repository.save(config));

    const QJsonObject stateRoot = readJsonFile(makeStatePath(tempDir));
    const QJsonArray serverStates = stateRoot.value(QStringLiteral("serverStates")).toArray();
    QCOMPARE(serverStates.size(), 1);
    QCOMPARE(serverStates.at(0).toObject().value(QStringLiteral("locationOverride")).toString(), QStringLiteral("JP"));
    QVERIFY(serverStates.at(0).toObject().value(QStringLiteral("favorite")).toBool());
    QVERIFY(stateRoot.value(QStringLiteral("ui")).toObject().value(QStringLiteral("mainGroupByLocation")).toBool());
    QCOMPARE(stateRoot.value(QStringLiteral("ui")).toObject().value(QStringLiteral("mainSelectedLocationId")).toString(), QStringLiteral("JP"));
    // The primary config stays untouched: grouping a node is not configuring it.
    const QByteArray primaryRaw = QJsonDocument(readJsonFile(makeConfigPath(tempDir))).toJson();
    QVERIFY(!primaryRaw.contains("locationOverride"));
    QVERIFY(!primaryRaw.contains("mainGroupByLocation"));

    const Config reloaded = repository.load();
    QCOMPARE(reloaded.collection().servers.size(), 1);
    QCOMPARE(reloaded.collection().servers[0].locationOverride, QStringLiteral("JP"));
    QVERIFY(reloaded.collection().servers[0].favorite);
    QVERIFY(reloaded.ui().mainGroupByLocation);
    QCOMPARE(reloaded.ui().mainSelectedLocationId, QStringLiteral("JP"));

    // An unfavorited, unassigned node writes neither key: the state file a build without the
    // feature wrote should read back byte-identically through this code path.
    Config plain;
    plain.collection().servers = {makeServer()};
    QVERIFY(repository.save(plain));
    const QJsonArray plainStates = readJsonFile(makeStatePath(tempDir))
        .value(QStringLiteral("serverStates")).toArray();
    QVERIFY(!plainStates.at(0).toObject().contains(QStringLiteral("locationOverride")));
    QVERIFY(!plainStates.at(0).toObject().contains(QStringLiteral("favorite")));
}

void JsonConfigRepositoryTests::saveWritesCanonicalSongBirdStructure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));

    Config config;
    config.logEnabled = true;
    config.logLevel = QStringLiteral("debug");
    config.currentIndexId = QStringLiteral("server-1");
    config.localPort = 2080;
    config.udpEnabled = false;
    config.sniffingEnabled = false;
    config.routeOnly = true;
    config.allowLanConnection = true;
    config.inboundUser = QStringLiteral("alice");
    config.inboundPassword = QStringLiteral("pw");
    config.defaults().speedPingTestUrl = QStringLiteral("https://probe.example/test");
    config.defaults().defIeProxyExceptions = QStringLiteral("localhost;127.*");
    config.muxEnabled = true;
    config.mux4SboxProtocol = QStringLiteral("smux");
    config.mux4SboxMaxConnections = 32;
    config.mux4SboxPadding = true;
    config.sysProxyType = 1;
    config.dns().enableFragment = true;
    config.dns().enableCacheFile4Sbox = false;
    config.dns().defaultFingerprint = QStringLiteral("firefox");
    config.dns().defaultUserAgent = QStringLiteral("Agent/2.0");
    config.dns().directDns = QStringLiteral("1.1.1.1");
    config.dns().remoteDns = QStringLiteral("8.8.4.4");
    config.dns().bootstrapDns = QStringLiteral("9.9.9.9");
    config.dns().proxyServerDns = QStringLiteral("https://node-dns.example/dns-query");
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = false;
    config.dns().serveStale = true;
    config.dns().parallelQuery = true;
    config.dns().directExpectedIps = QStringLiteral("geoip:private");
    config.dns().useSystemHosts = true;
    config.dns().addCommonHosts = false;
    config.dns().blockBindingQuery = false;
    config.dns().domainStrategyForFreedom = QStringLiteral("UseIPv4");
    config.dns().domainStrategyForProxy = QStringLiteral("UseIPv6");
    config.dns().dnsHosts = QStringLiteral("example.com 127.0.0.1");
    config.dns().defaultAllowInsecure = true;
    config.ignoreGeoUpdateCore = true;
    config.systemProxyAdvancedProtocol = QStringLiteral("socks");
    config.checkPreReleaseUpdate = true;
    config.ui().showMainOnStartup = false;
    config.ui().autoRunEnabled = true;
    config.ui().languageCode = QStringLiteral("zh-CN");
    config.ui().themeName = QStringLiteral("Dark");
    config.ui().mainLocationX = 100;
    config.ui().mainLocationY = 200;
    config.ui().mainSizeWidth = 1440;
    config.ui().mainSizeHeight = 900;
    config.ui().mainMaximized = true;
    config.ui().mainSelectedSubId = QStringLiteral("sub-1");
    config.ui().mainServerLogSplitPercent = 45;
    config.ui().mainServerQrSplitPercent = 75;
    config.ui().mainQrPreviewVisible = true;
    config.ui().mainProxyEnabled = true;
    config.ui().coreSetupPromptShown = true;
    config.ui().mainColumnWidths.insert(QStringLiteral("address"), 260);
    config.tun().tunModeItem.enableTun = true;
    config.tun().tunModeItem.autoRoute = false;
    config.tun().tunModeItem.strictRoute = false;
    config.tun().tunModeItem.stack = QStringLiteral("gvisor");
    config.tun().tunModeItem.mtu = 1500;
    config.tun().tunModeItem.enableIPv6Address = true;
    config.tun().tunModeItem.icmpRouting = QStringLiteral("direct");
    config.tun().tunModeItem.udpRouting = QStringLiteral("direct");
    config.tun().tunModeItem.enableLegacyProtect = true;
    config.tun().tunModeItem.routeExcludeAddress = QStringList{
        QStringLiteral("192.168.0.0/16"),
        QStringLiteral("not-a-cidr")};
    config.collection().servers = {makeServer()};
    config.collection().servers[0].testResult = QStringLiteral("123 ms");
    config.collection().subscriptions = {makeSubscription()};
    config.collection().routingCustomRules = {makeRoutingRule()};
    config.policy().coreTypeItems = {makeCoreTypeItem()};

    QVERIFY(repository.save(config));

    const QJsonObject savedRoot = readJsonFile(configPath);
    const QJsonObject savedState = readJsonFile(makeStatePath(tempDir));
    QVERIFY(!savedRoot.isEmpty());
    QVERIFY(!savedState.isEmpty());
    QCOMPARE(savedRoot.value(QStringLiteral("schemaVersion")).toInt(), 8);
    QVERIFY(savedRoot.contains(QStringLiteral("defaults")));
    QVERIFY(savedRoot.contains(QStringLiteral("ui")));
    QVERIFY(savedRoot.contains(QStringLiteral("tunModeItem")));
    QVERIFY(savedRoot.contains(QStringLiteral("servers")));
    QVERIFY(savedRoot.contains(QStringLiteral("subscriptions")));
    QVERIFY(!savedRoot.contains(QStringLiteral("customRoutingItems")));
    QVERIFY(savedRoot.contains(QStringLiteral("routingCustomRules")));
    QVERIFY(savedRoot.contains(QStringLiteral("coreTypeItems")));
    QVERIFY(!savedRoot.contains(QStringLiteral("uiItem")));
    QVERIFY(!savedRoot.contains(QStringLiteral("constItem")));
    QVERIFY(!savedRoot.contains(QStringLiteral("vmess")));
    QVERIFY(!savedRoot.contains(QStringLiteral("subItem")));
    QVERIFY(!savedRoot.contains(QStringLiteral("routings")));
    QVERIFY(!savedRoot.contains(QStringLiteral("loglevel")));
    QVERIFY(!savedRoot.contains(QStringLiteral("defUserAgent")));
    QVERIFY(!savedRoot.contains(QStringLiteral("defFingerprint")));
    QVERIFY(!savedRoot.contains(QStringLiteral("directDNS")));
    QVERIFY(!savedRoot.contains(QStringLiteral("remoteDNS")));
    QVERIFY(!savedRoot.contains(QStringLiteral("bootstrapDNS")));
    QCOMPARE(savedRoot.value(QStringLiteral("proxyServerDns")).toString(),
             QStringLiteral("https://node-dns.example/dns-query"));
    QVERIFY(!savedRoot.contains(QStringLiteral("fakeIP")));
    QVERIFY(!savedRoot.contains(QStringLiteral("enableParallelQuery")));
    QVERIFY(!savedRoot.contains(QStringLiteral("directExpectedIPs")));
    QVERIFY(!savedRoot.contains(QStringLiteral("domainStrategy4Freedom")));
    QVERIFY(!savedRoot.contains(QStringLiteral("domainStrategy4Proxy")));
    QVERIFY(!savedRoot.contains(QStringLiteral("hosts")));
    QVERIFY(!savedRoot.contains(QStringLiteral("defAllowInsecure")));
    // The inverse of the default, and the only value that is written at all: turning the setting
    // on is a deliberate act, so it has to survive a round trip, while leaving it off writes
    // nothing and is what an absent key now means. `contains` matters here -- reading a missing
    // key as true would make this pass on a repository that had simply dropped the field.
    QVERIFY(savedRoot.contains(QStringLiteral("defaultAllowInsecure")));
    QCOMPARE(savedRoot.value(QStringLiteral("defaultAllowInsecure")).toBool(), true);
    QVERIFY(!savedRoot.contains(QStringLiteral("domainStrategy4Singbox")));
    QVERIFY(!savedRoot.contains(QStringLiteral("languageCode")));

    const QJsonObject savedUi = savedRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(savedUi.value(QStringLiteral("languageCode")).toString(), QStringLiteral("zh-CN"));
    QCOMPARE(savedUi.value(QStringLiteral("themeName")).toString(), QStringLiteral("Dark"));
    QVERIFY(!savedUi.contains(QStringLiteral("settingsRoutingRuleTabKey")));
    QVERIFY(!savedUi.contains(QStringLiteral("mainSelectedSubscriptionId")));
    QVERIFY(!savedUi.contains(QStringLiteral("mainProxyEnabled")));
    QVERIFY(!savedUi.contains(QStringLiteral("mainColumnWidths")));

    const QJsonObject savedStateUi = savedState.value(QStringLiteral("ui")).toObject();
    QCOMPARE(savedStateUi.value(QStringLiteral("mainSelectedSubscriptionId")).toString(), QStringLiteral("sub-1"));
    QVERIFY(!savedStateUi.contains(QStringLiteral("settingsRoutingRuleTabKey")));
    QCOMPARE(savedStateUi.value(QStringLiteral("mainColumnWidths")).toObject().value(QStringLiteral("address")).toInt(), 260);
    QCOMPARE(savedStateUi.value(QStringLiteral("mainLocationX")).toInt(), 100);
    QCOMPARE(savedStateUi.value(QStringLiteral("mainSizeWidth")).toInt(), 1440);
    QVERIFY(savedStateUi.value(QStringLiteral("mainProxyEnabled")).toBool());
    QVERIFY(savedStateUi.value(QStringLiteral("coreSetupPromptShown")).toBool());
    QVERIFY(!savedStateUi.contains(QStringLiteral("themeName")));

    const QJsonObject savedDefaults = savedRoot.value(QStringLiteral("defaults")).toObject();
    QCOMPARE(savedDefaults.value(QStringLiteral("ieProxyExceptions")).toString(), QStringLiteral("localhost;127.*"));

    const QJsonObject savedTunModeItem = savedRoot.value(QStringLiteral("tunModeItem")).toObject();
    // "direct" is the one value the writer still emits: "rule" is the default and writes no key.
    QCOMPARE(savedTunModeItem.value(QStringLiteral("udpRouting")).toString(), QStringLiteral("direct"));
    // Only valid CIDRs are persisted; an empty list writes no key at all.
    QCOMPARE(savedTunModeItem.value(QStringLiteral("routeExcludeAddress")).toArray(),
             QJsonArray{QStringLiteral("192.168.0.0/16")});

    const QJsonObject savedServer = savedRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QCOMPARE(savedServer.value(QStringLiteral("configType")).toInt(), static_cast<int>(ConfigType::Trojan));
    QVERIFY(!savedServer.contains(QStringLiteral("coreType")));
    QCOMPARE(savedServer.value(QStringLiteral("subscriptionId")).toString(), QStringLiteral("sub-1"));
    QCOMPARE(savedServer.value(QStringLiteral("packetEncoding")).toString(), QStringLiteral("xudp"));
    QCOMPARE(savedServer.value(QStringLiteral("idleSessionCheckInterval")).toString(), QStringLiteral("30s"));
    QCOMPARE(savedServer.value(QStringLiteral("idleSessionTimeout")).toString(), QStringLiteral("30s"));
    QCOMPARE(savedServer.value(QStringLiteral("minIdleSession")).toString(), QStringLiteral("5"));
    QVERIFY(!savedServer.contains(QStringLiteral("sort")));
    QVERIFY(!savedServer.contains(QStringLiteral("testResult")));

    // testResult is runtime state: it lands in the runtime state file, not
    // in the beside-config user state file (which carries only ui here).
    QVERIFY(!savedState.contains(QStringLiteral("serverStates")));
    const QJsonObject savedRuntimeState = readJsonFile(repository.runtimeStateConfigPath());
    const QJsonObject savedServerState = savedRuntimeState.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    QCOMPARE(savedServerState.value(QStringLiteral("indexId")).toString(), QStringLiteral("server-1"));
    QCOMPARE(savedServerState.value(QStringLiteral("testResult")).toString(), QStringLiteral("123 ms"));

    const QJsonObject savedRule = savedRoot.value(QStringLiteral("routingCustomRules")).toArray().at(0).toObject();
    QCOMPARE(savedRule.value(QStringLiteral("network")).toString(), QStringLiteral("tcp,udp"));
    QCOMPARE(savedRule.value(QStringLiteral("process")).toArray().at(0).toString(), QStringLiteral("chrome.exe"));

    const Config reloaded = repository.load();
    QVERIFY(reloaded.routeOnly);
    QCOMPARE(reloaded.ui().mainSelectedSubId, QStringLiteral("sub-1"));
    QCOMPARE(reloaded.tun().tunModeItem.routeExcludeAddress, QStringList{QStringLiteral("192.168.0.0/16")});
    QVERIFY(reloaded.ui().coreSetupPromptShown);
    QCOMPARE(reloaded.collection().servers.size(), 1);
    QCOMPARE(reloaded.collection().servers.constFirst().subId, QStringLiteral("sub-1"));
}


void JsonConfigRepositoryTests::saveSkipsRewritingFilesWhoseContentDidNotChange()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    const QString statePath = makeStatePath(tempDir);
    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));

    Config config;
    config.collection().servers = {makeServer()};
    QVERIFY(repository.save(config));

    const QDateTime primaryBefore = QFileInfo(configPath).lastModified();
    const QDateTime stateBefore = QFileInfo(statePath).lastModified();

    // Saving an unchanged config must not touch either file: the replace inside
    // writeFileAtomically gives the file a new identity, which a cloud-synced directory
    // (a portable install kept in OneDrive) reads as a modification to copy -- and two
    // machines copying at each other is exactly how "-DESKTOP-XXX" conflict copies appear.
    // Identical modification times are the observable: NTFS and ext4 both timestamp far
    // finer than the microseconds a skipped save takes, so an actual rewrite would differ.
    QVERIFY(repository.save(config));
    QCOMPARE(QFileInfo(configPath).lastModified(), primaryBefore);
    QCOMPARE(QFileInfo(statePath).lastModified(), stateBefore);

    // A real change still reaches the disk. The observable is content, not a newer
    // modification time: Qt reports file times to the millisecond, and a fast machine
    // (this case runs again as part of the suite check, with everything still in the
    // file cache) can finish the whole sequence inside one millisecond, which made the
    // time comparison flaky on the release runner while never failing locally.
    config.collection().servers[0].remarks = QStringLiteral("renamed");
    QVERIFY(repository.save(config));
    const QJsonArray servers = readJsonFile(configPath).value(QStringLiteral("servers")).toArray();
    QCOMPARE(servers.at(0).toObject().value(QStringLiteral("remarks")).toString(), QStringLiteral("renamed"));
}
void JsonConfigRepositoryTests::saveRemovesEmptyStateFile()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    QJsonObject staleState;
    staleState.insert(QStringLiteral("serverStates"), QJsonArray{
        QJsonObject{
            {QStringLiteral("indexId"), QStringLiteral("server-1")},
            {QStringLiteral("testResult"), QStringLiteral("999 ms")}
        }
    });
    QVERIFY(writeJsonFile(makeStatePath(tempDir), staleState));
    QVERIFY(QFileInfo::exists(makeStatePath(tempDir)));

    Config config;
    config.collection().servers = {makeServer()};
    config.collection().servers[0].testResult.clear();

    QVERIFY(repository.save(config));
    QVERIFY(!QFileInfo::exists(makeStatePath(tempDir)));
}

void JsonConfigRepositoryTests::saveReplacesExistingRootInsteadOfMerging()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    QJsonObject legacyRoot;
    legacyRoot.insert(QStringLiteral("customPreservedField"), QStringLiteral("keep-me"));
    legacyRoot.insert(QStringLiteral("uiItem"), QJsonObject{{QStringLiteral("mainProxyEnabled"), true}});
    QVERIFY(writeJsonFile(configPath, legacyRoot));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config;
    config.ui().languageCode = QStringLiteral("en-US");
    config.ui().mainProxyEnabled = true;
    QVERIFY(repository.save(config));

    const QJsonObject savedRoot = readJsonFile(configPath);
    QVERIFY(!savedRoot.isEmpty());
    QVERIFY(!savedRoot.contains(QStringLiteral("customPreservedField")));
    QVERIFY(!savedRoot.contains(QStringLiteral("uiItem")));
    QCOMPARE(savedRoot.value(QStringLiteral("ui")).toObject().value(QStringLiteral("languageCode")).toString(), QStringLiteral("en-US"));
    QVERIFY(!savedRoot.value(QStringLiteral("ui")).toObject().contains(QStringLiteral("mainProxyEnabled")));

    const QJsonObject savedState = readJsonFile(makeStatePath(tempDir));
    QCOMPARE(savedState.value(QStringLiteral("ui")).toObject().value(QStringLiteral("mainProxyEnabled")).toBool(), true);
}

// A credential a former build protected for another machine or user cannot be decoded here.
// Load hands it on as the stored form, and save must write that back: writing the empty
// in-memory value over it is what destroyed the credential for good.
void JsonConfigRepositoryTests::saveKeepsCredentialItCannotDecode()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    // Not a payload any platform store can decode, so the case behaves the same everywhere.
    const QString foreignSecret = QStringLiteral("enc:v1:AQAAANCMnd8BFdERjHoAwE/Cl+sBAAAA");

    QJsonObject server = QJsonObject{
        {QStringLiteral("indexId"), QStringLiteral("server-1")},
        {QStringLiteral("remarks"), QStringLiteral("foreign")},
        {QStringLiteral("address"), QStringLiteral("1.2.3.4")},
        {QStringLiteral("port"), 443},
        {QStringLiteral("configType"), static_cast<int>(ConfigType::Trojan)},
        {QStringLiteral("id"), foreignSecret},
        {QStringLiteral("security"), QStringLiteral("tls")},
        {QStringLiteral("network"), QStringLiteral("tcp")},
        {QStringLiteral("headerType"), QStringLiteral("none")},
    };
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), JsonConfigRootSerialization::kSongBirdJsonConfigSchemaVersion);
    root.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    root.insert(QStringLiteral("servers"), QJsonArray{server});
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config = repository.load();
    QCOMPARE(config.collection().servers.size(), 1);
    QCOMPARE(config.collection().servers.first().id, foreignSecret);

    config.ui().languageCode = QStringLiteral("en-US");
    QVERIFY(repository.save(config));

    const QJsonObject savedRoot = readJsonFile(configPath);
    const QJsonArray savedServers = savedRoot.value(QStringLiteral("servers")).toArray();
    QCOMPARE(savedServers.size(), 1);
    QCOMPARE(savedServers.first().toObject().value(QStringLiteral("id")).toString(), foreignSecret);
}

// Credentials are stored in plain text: the config travels with a synced folder across
// machines, and a machine-bound protection made every credential unreadable on the next one.
void JsonConfigRepositoryTests::saveWritesCredentialsInPlainText()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config;
    config.collection().servers.append(makeServer());
    QVERIFY(repository.save(config));

    const QJsonObject savedRoot = readJsonFile(configPath);
    const QJsonArray savedServers = savedRoot.value(QStringLiteral("servers")).toArray();
    QCOMPARE(savedServers.size(), 1);
    QCOMPARE(savedServers.first().toObject().value(QStringLiteral("id")).toString(), makeServer().id);
}

// A file a former build protected is rewritten as plaintext on the first save, even when
// nothing else changed: otherwise the unchanged-save skip keeps the protected form on disk
// for as long as the user changes nothing.
void JsonConfigRepositoryTests::saveRewritesDecodedCredentialAsPlainText()
{
    const std::unique_ptr<ISecretStore> store = createSecretStore();
    if (!store->available()) {
        QSKIP("No platform secret store on this platform");
    }
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    const QString plainSecret = QStringLiteral("22222222-2222-2222-2222-222222222222");
    const QString protectedSecret = store->protect(plainSecret);
    QVERIFY(protectedSecret.startsWith(QStringLiteral("enc:v1:")));

    QJsonObject server = QJsonObject{
        {QStringLiteral("indexId"), QStringLiteral("server-1")},
        {QStringLiteral("remarks"), QStringLiteral("legacy")},
        {QStringLiteral("address"), QStringLiteral("1.2.3.4")},
        {QStringLiteral("port"), 443},
        {QStringLiteral("configType"), static_cast<int>(ConfigType::Trojan)},
        {QStringLiteral("id"), protectedSecret},
        {QStringLiteral("security"), QStringLiteral("tls")},
        {QStringLiteral("network"), QStringLiteral("tcp")},
        {QStringLiteral("headerType"), QStringLiteral("none")},
    };
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), JsonConfigRootSerialization::kSongBirdJsonConfigSchemaVersion);
    root.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    root.insert(QStringLiteral("servers"), QJsonArray{server});
    QVERIFY(writeJsonFile(configPath, root));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();
    QCOMPARE(config.collection().servers.first().id, plainSecret);

    // Unchanged config: the skip would normally apply, but the file is not in this build's form.
    QVERIFY(repository.save(config));

    const QJsonArray savedServers = readJsonFile(configPath).value(QStringLiteral("servers")).toArray();
    QCOMPARE(savedServers.first().toObject().value(QStringLiteral("id")).toString(), plainSecret);
}

void JsonConfigRepositoryTests::saveReportsPrimaryConfigWriteFailure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    // A directory where the config file belongs makes QSaveFile::open fail, the
    // same failure a read-only or locked target produces.
    QVERIFY(QDir().mkpath(configPath));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config;
    config.ui().languageCode = QStringLiteral("en-US");

    QVERIFY(!repository.save(config));

    // The caller can tell which of the two files failed, which the merged
    // boolean alone could not express.
    QVERIFY(repository.lastSaveError().contains(QStringLiteral("configuration file")));
    QVERIFY(!repository.lastSaveError().contains(QStringLiteral("configuration state file")));

    // The step is named too, and each step is its own translatable sentence rather than a shared
    // "Failed to %1 %2: %3" template -- a translator cannot reorder the parts of a template.
    QVERIFY(repository.lastSaveError().contains(QStringLiteral("Failed to open configuration file:")));
}

void JsonConfigRepositoryTests::saveReportsStateWriteFailure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);

    // Block only the companion user state file; the primary config and the
    // runtime state writes must still succeed and be reported as such.
    QVERIFY(QDir().mkpath(makeStatePath(tempDir)));

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config;
    config.collection().servers = {makeServer()};
    config.collection().servers[0].favorite = true;
    config.collection().servers[0].testResult = QStringLiteral("123 ms");

    QVERIFY(!repository.save(config));
    QVERIFY(repository.lastSaveError().contains(QStringLiteral("configuration state file")));
    QVERIFY(!repository.lastSaveError().contains(QStringLiteral("runtime state file")));

    // The primary config really did land, so a state-file failure is not
    // reported as losing the user's servers.
    QVERIFY(QFileInfo::exists(configPath));
    QVERIFY(!QFileInfo(configPath).isDir());
}

void JsonConfigRepositoryTests::saveReportsRuntimeStateWriteFailure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString configPath = makeConfigPath(tempDir);
    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));

    // Block only the runtime state file with a directory of the same name.
    QFile::remove(repository.runtimeStateConfigPath());
    QVERIFY(QDir().mkpath(repository.runtimeStateConfigPath()));

    Config config;
    config.collection().servers = {makeServer()};
    config.collection().servers[0].favorite = true;
    config.collection().servers[0].testResult = QStringLiteral("123 ms");

    QVERIFY(!repository.save(config));
    QVERIFY(repository.lastSaveError().contains(QStringLiteral("runtime state file")));
    QVERIFY(!repository.lastSaveError().contains(QStringLiteral("configuration state file")));
    QVERIFY(QFileInfo::exists(configPath));
    QVERIFY(QFileInfo::exists(makeStatePath(tempDir)));
}

void JsonConfigRepositoryTests::stateSplitsBetweenUserAndRuntimeFiles()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));

    Config config;
    config.collection().servers = {makeServer()};
    config.collection().servers[0].favorite = true;
    config.collection().servers[0].locationOverride = QStringLiteral("JP");
    config.collection().servers[0].testResult = QStringLiteral("42 ms");
    config.ui().mainGroupByLocation = true;
    config.ui().terminalProxyEnabled = true;
    config.systemProxySnapshot().valid = true;
    config.systemProxySnapshot().enabled = true;
    config.systemProxySnapshot().server = QStringLiteral("127.0.0.1:9999");
    config.terminalProxySnapshot().valid = true;
    config.terminalProxySnapshot().httpProxy = QStringLiteral("http://127.0.0.1:8888");

    QVERIFY(repository.save(config));

    const QJsonObject userState = readJsonFile(makeStatePath(tempDir));
    QVERIFY(userState.contains(QStringLiteral("ui")));
    QVERIFY(!userState.contains(QStringLiteral("systemProxySnapshot")));
    QVERIFY(!userState.contains(QStringLiteral("terminalProxySnapshot")));
    const QJsonObject userServerState =
        userState.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    QVERIFY(userServerState.value(QStringLiteral("favorite")).toBool());
    QCOMPARE(userServerState.value(QStringLiteral("locationOverride")).toString(), QStringLiteral("JP"));
    QVERIFY(!userServerState.contains(QStringLiteral("testResult")));

    const QJsonObject runtimeState = readJsonFile(repository.runtimeStateConfigPath());
    QVERIFY(!runtimeState.contains(QStringLiteral("ui")));
    QCOMPARE(
        runtimeState.value(QStringLiteral("systemProxySnapshot")).toObject()
            .value(QStringLiteral("server")).toString(),
        QStringLiteral("127.0.0.1:9999"));
    QVERIFY(runtimeState.contains(QStringLiteral("terminalProxySnapshot")));
    const QJsonObject runtimeServerState =
        runtimeState.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    QCOMPARE(runtimeServerState.value(QStringLiteral("testResult")).toString(), QStringLiteral("42 ms"));
    QVERIFY(!runtimeServerState.contains(QStringLiteral("favorite")));
    QVERIFY(!runtimeServerState.contains(QStringLiteral("locationOverride")));

    const Config reloaded = repository.load();
    QCOMPARE(reloaded.collection().servers.size(), 1);
    QVERIFY(reloaded.collection().servers[0].favorite);
    QCOMPARE(reloaded.collection().servers[0].locationOverride, QStringLiteral("JP"));
    QCOMPARE(reloaded.collection().servers[0].testResult, QStringLiteral("42 ms"));
    QVERIFY(reloaded.ui().mainGroupByLocation);
    QVERIFY(reloaded.ui().terminalProxyEnabled);
    QVERIFY(reloaded.systemProxySnapshot().valid);
    QCOMPARE(reloaded.systemProxySnapshot().server.value_or(QString()), QStringLiteral("127.0.0.1:9999"));
    QVERIFY(reloaded.terminalProxySnapshot().valid);
    QCOMPARE(
        reloaded.terminalProxySnapshot().httpProxy.value_or(QString()),
        QStringLiteral("http://127.0.0.1:8888"));
}

void JsonConfigRepositoryTests::legacyStateMergesWithRuntimeFileWinning()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QVERIFY(writeJsonFile(makeConfigPath(tempDir), makeCanonicalRoot()));

    // Legacy beside-config document: both classes in one file, as an older
    // build wrote it.
    QJsonObject legacyServerState;
    legacyServerState.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    legacyServerState.insert(QStringLiteral("testResult"), QStringLiteral("999 ms"));
    legacyServerState.insert(QStringLiteral("favorite"), true);
    QJsonObject legacySnapshot;
    legacySnapshot.insert(QStringLiteral("enabled"), true);
    legacySnapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:1111"));
    QJsonObject legacyRoot;
    legacyRoot.insert(QStringLiteral("serverStates"), QJsonArray{legacyServerState});
    legacyRoot.insert(QStringLiteral("systemProxySnapshot"), legacySnapshot);
    QVERIFY(writeJsonFile(makeStatePath(tempDir), legacyRoot));

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));

    // Newer runtime document with different runtime values.
    QJsonObject runtimeServerState;
    runtimeServerState.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    runtimeServerState.insert(QStringLiteral("testResult"), QStringLiteral("42 ms"));
    QJsonObject runtimeSnapshot;
    runtimeSnapshot.insert(QStringLiteral("enabled"), false);
    runtimeSnapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:2222"));
    QJsonObject runtimeRoot;
    runtimeRoot.insert(QStringLiteral("serverStates"), QJsonArray{runtimeServerState});
    runtimeRoot.insert(QStringLiteral("systemProxySnapshot"), runtimeSnapshot);
    QVERIFY(QDir().mkpath(makeRuntimeStateDirectory(tempDir)));
    QVERIFY(writeJsonFile(repository.runtimeStateConfigPath(), runtimeRoot));

    const Config config = repository.load();
    QCOMPARE(config.collection().servers.size(), 1);
    // Runtime document wins for runtime fields; the hand-made favorite
    // still comes from the legacy document.
    QCOMPARE(config.collection().servers[0].testResult, QStringLiteral("42 ms"));
    QVERIFY(config.collection().servers[0].favorite);
    QVERIFY(config.systemProxySnapshot().valid);
    QVERIFY(!config.systemProxySnapshot().enabled);
    QCOMPARE(config.systemProxySnapshot().server.value_or(QString()), QStringLiteral("127.0.0.1:2222"));

    // The first save after the upgrade splits the files: the legacy runtime
    // fields leave the beside-config document.
    QVERIFY(repository.save(config));
    const QJsonObject userState = readJsonFile(makeStatePath(tempDir));
    QVERIFY(!userState.contains(QStringLiteral("systemProxySnapshot")));
    const QJsonObject userServerState =
        userState.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    QVERIFY(userServerState.value(QStringLiteral("favorite")).toBool());
    QVERIFY(!userServerState.contains(QStringLiteral("testResult")));
}

void JsonConfigRepositoryTests::concurrentWritersKeepEachOthersChangesAcrossRepeatedSaves()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString configPath = makeConfigPath(tempDir);
    const QString runtimeDirectory = makeRuntimeStateDirectory(tempDir);

    JsonConfigRepository seedRepository(configPath, runtimeDirectory);
    Config seed;
    seed.collection().servers = {makeServer()};
    QVERIFY(seedRepository.save(seed));

    // Two writers load the same snapshot, as the UI thread and a
    // background subscription worker do. Neither reloads between saves,
    // so each in-memory Config keeps its pre-merge values throughout:
    // preservation has to survive not just the first merged save but
    // every save after it. Recording the merged document as the merge
    // base used to make the second save read the stale in-memory values
    // as a deliberate revert and drop the other writer's changes.
    JsonConfigRepository writerA(configPath, runtimeDirectory);
    JsonConfigRepository writerB(configPath, runtimeDirectory);
    Config configA = writerA.load();
    Config configB = writerB.load();
    QCOMPARE(configA.collection().servers.size(), 1);
    QCOMPARE(configB.collection().servers.size(), 1);

    configB.collection().servers[0].remarks = QStringLiteral("from-b");
    configB.collection().servers[0].favorite = true;
    configB.collection().servers[0].testResult = QStringLiteral("42 ms");
    configB.ui().mainGroupByLocation = true;
    QVERIFY(writerB.save(configB));

    configA.localPort = 10810;
    QVERIFY(writerA.save(configA));
    configA.localPort = 10811;
    QVERIFY(writerA.save(configA));

    // And back the other way: B saving again from its stale snapshot
    // must not revert A's port, twice over.
    QVERIFY(writerB.save(configB));
    QVERIFY(writerB.save(configB));
    configA.localPort = 10812;
    QVERIFY(writerA.save(configA));
    QVERIFY(writerA.save(configA));

    JsonConfigRepository verifyRepository(configPath, runtimeDirectory);
    const Config reloaded = verifyRepository.load();
    QCOMPARE(reloaded.collection().servers.size(), 1);
    QCOMPARE(reloaded.collection().servers[0].remarks, QStringLiteral("from-b"));
    QVERIFY(reloaded.collection().servers[0].favorite);
    QCOMPARE(reloaded.collection().servers[0].testResult, QStringLiteral("42 ms"));
    QVERIFY(reloaded.ui().mainGroupByLocation);
    QCOMPARE(reloaded.localPort, 10812);
}

void JsonConfigRepositoryTests::saveFailsInsteadOfWritingWhenTheConfigLockIsHeld()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString configPath = makeConfigPath(tempDir);

    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    Config config;
    config.collection().servers = {makeServer()};
    QVERIFY(repository.save(config));
    const QJsonObject savedRoot = readJsonFile(configPath);

    // Another holder on the config lock (another process, in production):
    // the save must retry and then fail loudly rather than writing
    // unlocked, where its read-merge-write could interleave with the
    // holder's and silently drop one side.
    QLockFile heldLock(configPath + QStringLiteral(".lock"));
    QVERIFY(heldLock.tryLock(1000));
    config.localPort = 10810;
    QVERIFY(!repository.save(config));
    QVERIFY(repository.lastSaveError().contains(QStringLiteral("lock")));
    QCOMPARE(readJsonFile(configPath), savedRoot);

    heldLock.unlock();
    QVERIFY(repository.save(config));
    QCOMPARE(repository.load().localPort, 10810);
}

void JsonConfigRepositoryTests::legacySplitKeepsLegacyCopyWhenRuntimeWriteFails()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString configPath = makeConfigPath(tempDir);
    QVERIFY(writeJsonFile(configPath, makeCanonicalRoot()));

    // Legacy beside-config document carrying both state classes, as an
    // older build wrote it: until the first split save lands, this file
    // is the only copy of the snapshot and the test result.
    QJsonObject legacyServerState;
    legacyServerState.insert(QStringLiteral("indexId"), QStringLiteral("server-1"));
    legacyServerState.insert(QStringLiteral("testResult"), QStringLiteral("999 ms"));
    legacyServerState.insert(QStringLiteral("favorite"), true);
    QJsonObject legacySnapshot;
    legacySnapshot.insert(QStringLiteral("enabled"), true);
    legacySnapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:1111"));
    QJsonObject legacyRoot;
    legacyRoot.insert(QStringLiteral("serverStates"), QJsonArray{legacyServerState});
    legacyRoot.insert(QStringLiteral("systemProxySnapshot"), legacySnapshot);
    QVERIFY(writeJsonFile(makeStatePath(tempDir), legacyRoot));

    // load() performs no save any more (no credential migration), so the
    // explicit save below is the first split attempt on every platform.
    JsonConfigRepository repository(configPath, makeRuntimeStateDirectory(tempDir));
    const Config config = repository.load();
    QCOMPARE(config.collection().servers[0].testResult, QStringLiteral("999 ms"));
    QVERIFY(config.systemProxySnapshot().valid);
    // The split has not happened yet: no runtime file, legacy copy intact.
    QVERIFY(!QFileInfo::exists(repository.runtimeStateConfigPath()));

    // Block the runtime state file so the split cannot commit it. The
    // user document must then be held back: committing it would drop
    // the legacy runtime fields from the beside-config file while the
    // runtime file never received them, losing both for good.
    QVERIFY(QDir().mkpath(repository.runtimeStateConfigPath()));
    QVERIFY(!repository.save(config));
    QVERIFY(repository.lastSaveError().contains(QStringLiteral("runtime state file")));
    const QJsonObject heldUserState = readJsonFile(makeStatePath(tempDir));
    QVERIFY(heldUserState.contains(QStringLiteral("systemProxySnapshot")));
    QCOMPARE(
        heldUserState.value(QStringLiteral("serverStates")).toArray().at(0).toObject()
            .value(QStringLiteral("testResult")).toString(),
        QStringLiteral("999 ms"));

    // Unblocked, the retry completes the split: runtime fields land in
    // the runtime file and leave the beside-config document.
    QVERIFY(QDir(repository.runtimeStateConfigPath()).removeRecursively());
    QVERIFY(repository.save(config));
    const QJsonObject runtimeState = readJsonFile(repository.runtimeStateConfigPath());
    QCOMPARE(
        runtimeState.value(QStringLiteral("systemProxySnapshot")).toObject()
            .value(QStringLiteral("server")).toString(),
        QStringLiteral("127.0.0.1:1111"));
    QCOMPARE(
        runtimeState.value(QStringLiteral("serverStates")).toArray().at(0).toObject()
            .value(QStringLiteral("testResult")).toString(),
        QStringLiteral("999 ms"));
    const QJsonObject splitUserState = readJsonFile(makeStatePath(tempDir));
    QVERIFY(!splitUserState.contains(QStringLiteral("systemProxySnapshot")));
    QVERIFY(splitUserState.value(QStringLiteral("serverStates")).toArray().at(0).toObject()
                .value(QStringLiteral("favorite")).toBool());
}

void JsonConfigRepositoryTests::deletingRuntimeStateKeepsUserState()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));

    Config config;
    config.collection().servers = {makeServer()};
    config.collection().servers[0].favorite = true;
    config.collection().servers[0].locationOverride = QStringLiteral("JP");
    config.collection().servers[0].testResult = QStringLiteral("42 ms");
    config.ui().mainGroupByLocation = true;
    config.systemProxySnapshot().valid = true;
    config.systemProxySnapshot().enabled = true;
    QVERIFY(repository.save(config));
    QVERIFY(QFileInfo::exists(repository.runtimeStateConfigPath()));

    // Deleting the local runtime state must not affect normal use: user
    // data survives, runtime facts are simply gone.
    QVERIFY(QFile::remove(repository.runtimeStateConfigPath()));
    const Config reloaded = repository.load();
    QVERIFY(repository.lastLoadError().isEmpty());
    QCOMPARE(reloaded.collection().servers.size(), 1);
    QVERIFY(reloaded.collection().servers[0].favorite);
    QCOMPARE(reloaded.collection().servers[0].locationOverride, QStringLiteral("JP"));
    QVERIFY(reloaded.ui().mainGroupByLocation);
    QVERIFY(reloaded.collection().servers[0].testResult.isEmpty());
    QVERIFY(!reloaded.systemProxySnapshot().valid);
}

void JsonConfigRepositoryTests::runtimeDirectoryLivesUnderLocalDataDirectory()
{
    const QString local = AppPaths::localDataDirectory();
    if (local.trimmed().isEmpty()) {
        QVERIFY(AppPaths::runtimeDirectory().isEmpty());
        return;
    }
    QCOMPARE(
        AppPaths::runtimeDirectory(),
        QDir(local).filePath(QStringLiteral("runtime")));
    QVERIFY(AppPaths::runtimeDirectory() != AppPaths::legacyRuntimeDirectory());
}

void JsonConfigRepositoryTests::generatedConfigCleanupKeepsRuntimeRecords()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const auto writeFile = [&tempDir](const QString& name) {
        QFile file(tempDir.filePath(name));
        return file.open(QIODevice::WriteOnly | QIODevice::Text)
            && file.write("{}") == 2;
    };
    QVERIFY(writeFile(QStringLiteral("config.generated.json")));
    QVERIFY(writeFile(QStringLiteral("config.generated.yaml")));
    QVERIFY(writeFile(QStringLiteral("tun-singbox-compat.json")));
    QVERIFY(writeFile(QStringLiteral("core.pid")));
    QVERIFY(writeFile(QStringLiteral("songbird.0123456789ab.runtime-state.json")));
    QVERIFY(writeFile(QStringLiteral("cache.db")));

    const QStringList removed =
        GeneratedRuntimeConfigCleanup::removeGeneratedConfigsIn(tempDir.path());
    QCOMPARE(removed.size(), 3);
    QVERIFY(!QFileInfo::exists(tempDir.filePath(QStringLiteral("config.generated.json"))));
    QVERIFY(!QFileInfo::exists(tempDir.filePath(QStringLiteral("config.generated.yaml"))));
    QVERIFY(!QFileInfo::exists(tempDir.filePath(QStringLiteral("tun-singbox-compat.json"))));
    // The orphan-cleanup record and the runtime state survive exit cleanup.
    QVERIFY(QFileInfo::exists(tempDir.filePath(QStringLiteral("core.pid"))));
    QVERIFY(QFileInfo::exists(
        tempDir.filePath(QStringLiteral("songbird.0123456789ab.runtime-state.json"))));
    QVERIFY(QFileInfo::exists(tempDir.filePath(QStringLiteral("cache.db"))));
}

void JsonConfigRepositoryTests::generatedConfigCleanupPreservesCustomSourcePaths()
{
    // A custom server source sitting at a generated-looking path is user
    // data: cleanup preserves it (any spelling of the path) while still
    // removing the generated files around it.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const auto writeFile = [&tempDir](const QString& name) {
        QFile file(tempDir.filePath(name));
        return file.open(QIODevice::WriteOnly | QIODevice::Text)
            && file.write("{}") == 2;
    };
    QVERIFY(writeFile(QStringLiteral("config.generated.json")));
    QVERIFY(writeFile(QStringLiteral("config.generated.yaml")));
    QVERIFY(writeFile(QStringLiteral("tun-singbox-compat.json")));

    const QString customSource =
        QDir(tempDir.path()).filePath(QStringLiteral("./config.generated.json"));
    const QStringList removed = GeneratedRuntimeConfigCleanup::removeGeneratedConfigsIn(
        tempDir.path(), {customSource, QString()});
    QCOMPARE(removed.size(), 2);
    QVERIFY(QFileInfo::exists(tempDir.filePath(QStringLiteral("config.generated.json"))));
    QVERIFY(!QFileInfo::exists(tempDir.filePath(QStringLiteral("config.generated.yaml"))));
    QVERIFY(!QFileInfo::exists(tempDir.filePath(QStringLiteral("tun-singbox-compat.json"))));
}

void JsonConfigRepositoryTests::corePidReadsMergeLegacyAndCurrentLocations()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString currentPath = corePidFilePathIn(tempDir.filePath(QStringLiteral("runtime")));
    const QString legacyPath = corePidFilePathIn(tempDir.filePath(QStringLiteral("legacy")));
    writeCorePidsToPath(currentPath, {1001});
    writeCorePidsToPath(legacyPath, {1002, 1001});

    const QSet<qint64> pids = readCorePidsFromPaths({currentPath, legacyPath});
    QCOMPARE(pids, QSet<qint64>({1001, 1002}));
}

// Two --config instances share one runtime directory. With a single
// core.pid, the second instance's startup orphan cleanup terminated the
// first instance's live core. The pid file is scoped by the same instance
// key as the single-instance guard; the default instance keeps core.pid
// (and with it the legacy file an older build may have left).
void JsonConfigRepositoryTests::corePidFileIsScopedPerInstance()
{
    QCOMPARE(corePidFileNameForInstanceKey(QString()), QStringLiteral("core.pid"));
    QCOMPARE(corePidFileNameForInstanceKey(QStringLiteral("abc123")),
             QStringLiteral("core-abc123.pid"));

    const QString keyA = instanceKeyForConfigPath(QStringLiteral("/tmp/a/songbird.json"));
    const QString keyB = instanceKeyForConfigPath(QStringLiteral("/tmp/b/songbird.json"));
    QVERIFY(!keyA.isEmpty());
    QVERIFY(keyA != keyB);
    // Same file, spelled differently, is the same instance.
    QCOMPARE(instanceKeyForConfigPath(QStringLiteral("/tmp/a/./songbird.json")), keyA);
    QVERIFY(instanceKeyForConfigPath(QString()).isEmpty());

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scopedPath = corePidFilePathIn(tempDir.path(), keyA);
    QVERIFY(scopedPath.endsWith(corePidFileNameForInstanceKey(keyA)));
    QVERIFY(scopedPath != corePidFilePathIn(tempDir.path()));

    // The scoped file lives in the instance's own runtime subdirectory;
    // the default instance's file is the historical runtime/core.pid.
    // Paths only -- nothing is written to the real runtime directory.
    if (AppPaths::runtimeRootDirectory().trimmed().isEmpty()) {
        return;
    }
    const QString savedPath = AppPaths::resolvedConfigPath();
    const bool savedIsDefault = AppPaths::resolvedConfigIsDefault();
    AppPaths::setResolvedConfigPath(QStringLiteral("/tmp/a/songbird.json"));
    AppPaths::setResolvedConfigIsDefault(false);
    const QString scopedRuntime = AppPaths::runtimeDirectory();
    const QString scopedPidPath = corePidFilePath();
    AppPaths::setResolvedConfigPath(QStringLiteral("/tmp/a/songbird.json"));
    AppPaths::setResolvedConfigIsDefault(true);
    const QString defaultPidPath = corePidFilePath();
    AppPaths::setResolvedConfigPath(savedPath);
    AppPaths::setResolvedConfigIsDefault(savedIsDefault);

    QCOMPARE(scopedRuntime,
             QDir(AppPaths::runtimeRootDirectory()).filePath(keyA));
    QCOMPARE(scopedPidPath,
             QDir(scopedRuntime).filePath(corePidFileNameForInstanceKey(keyA)));
    QCOMPARE(defaultPidPath,
             QDir(AppPaths::runtimeRootDirectory())
                 .filePath(QStringLiteral("core.pid")));
}

// Port-based cleanup must not terminate a sibling instance's core: the
// other instances' recorded pids are exactly the set it subtracts, and
// this instance's own file is never in it. Since the runtime directory
// went per-instance, the siblings' files sit one level down in
// runtime/<key>/ -- the scan starts at the runtime root and looks into
// each subdirectory, or a scoped instance would be blind to every sibling
// and port cleanup would reap a live core again. Scoped files a
// pre-isolation build left in the root are still seen.
void JsonConfigRepositoryTests::otherInstanceCorePidsExcludeOwnFile()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString root = tempDir.path();
    writeCorePidsToPath(corePidFilePathIn(root), {1001});
    // Pre-isolation scoped files in the root.
    writeCorePidsToPath(corePidFilePathIn(root, QStringLiteral("aaaa")), {1005});
    // Current per-instance locations.
    writeCorePidsToPath(
        corePidFilePathIn(QDir(root).filePath(QStringLiteral("aaaa")),
                          QStringLiteral("aaaa")),
        {1002});
    writeCorePidsToPath(
        corePidFilePathIn(QDir(root).filePath(QStringLiteral("bbbb")),
                          QStringLiteral("bbbb")),
        {1003});
    writeCorePidsToPath(
        corePidFilePathIn(QDir(root).filePath(QStringLiteral("cccc")),
                          QStringLiteral("cccc")),
        {1006});

    // A scoped instance sees the default instance's and the other scoped
    // instances' records as foreign -- across the subdirectories -- and
    // never its own, in either its current or its pre-isolation location.
    QCOMPARE(readOtherInstanceCorePidsIn(root, QStringLiteral("aaaa")),
             QSet<qint64>({1001, 1003, 1006}));
    QCOMPARE(readOtherInstanceCorePidsIn(root, QStringLiteral("bbbb")),
             QSet<qint64>({1001, 1002, 1005, 1006}));
    // The default instance sees every scoped file as foreign.
    QCOMPARE(readOtherInstanceCorePidsIn(root, QString()),
             QSet<qint64>({1002, 1003, 1005, 1006}));
    QVERIFY(readOtherInstanceCorePidsIn(QString(), QStringLiteral("aaaa")).isEmpty());
}

// The legacy runtime directory beside the executable is the default
// instance's history. A --config instance sweeping it on exit would delete
// the default instance's generated config (credentials and all) out from
// under a running session; it cleans only its own runtime subdirectory.
void JsonConfigRepositoryTests::
    generatedConfigCleanupLeavesLegacyDirectoryToDefaultInstance()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString ownDirectory = tempDir.filePath(QStringLiteral("own"));
    const QString legacyDirectory = tempDir.filePath(QStringLiteral("legacy"));
    QVERIFY(QDir().mkpath(ownDirectory));
    QVERIFY(QDir().mkpath(legacyDirectory));
    const auto writeGenerated = [](const QString& directory) {
        QFile file(QDir(directory).filePath(QStringLiteral("config.generated.json")));
        return file.open(QIODevice::WriteOnly | QIODevice::Text)
            && file.write("{}") == 2;
    };
    QVERIFY(writeGenerated(ownDirectory));
    QVERIFY(writeGenerated(legacyDirectory));

    const QStringList removedScoped =
        GeneratedRuntimeConfigCleanup::removeGeneratedConfigsForInstance(
            ownDirectory, legacyDirectory, false);
    QCOMPARE(removedScoped.size(), 1);
    QVERIFY(!QFileInfo::exists(
        QDir(ownDirectory).filePath(QStringLiteral("config.generated.json"))));
    QVERIFY(QFileInfo::exists(
        QDir(legacyDirectory).filePath(QStringLiteral("config.generated.json"))));

    // The default instance still sweeps both, as it always has.
    QVERIFY(writeGenerated(ownDirectory));
    const QStringList removedDefault =
        GeneratedRuntimeConfigCleanup::removeGeneratedConfigsForInstance(
            ownDirectory, legacyDirectory, true);
    QCOMPARE(removedDefault.size(), 2);
    QVERIFY(!QFileInfo::exists(
        QDir(legacyDirectory).filePath(QStringLiteral("config.generated.json"))));
}

// The whole-document legacy state file is the default instance's history:
// for a --config instance the parent-directory candidate sits inside the
// default instance's runtime directory, so it must not be read. An
// injected runtime directory is the caller's own tree and keeps the
// candidate logic, instance key or not.
void JsonConfigRepositoryTests::legacyLocalStateIsNotReadByNonDefaultInstance()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString configPath =
        QDir(tempDir.path()).filePath(QStringLiteral("instance/songbird.json"));
    const QString runtimeDirectory =
        QDir(tempDir.path()).filePath(QStringLiteral("runtime"));
    QVERIFY(QDir().mkpath(QFileInfo(configPath).absolutePath()));
    QVERIFY(QDir().mkpath(runtimeDirectory));
    // The legacy candidate: the runtime directory's parent companion.
    const QString legacyPath =
        QDir(tempDir.path()).filePath(QStringLiteral("songbird.state.json"));
    QVERIFY(writeJsonFile(legacyPath, QJsonObject()));

    using JsonConfigStateSerialization::legacyLocalStatePathFor;
    // Default instance, real runtime directory: the candidate is read.
    QCOMPARE(legacyLocalStatePathFor(configPath, runtimeDirectory, false, QString()),
             legacyPath);
    // Non-default instance, real runtime directory: no candidate, even
    // though the file is right there.
    QVERIFY(legacyLocalStatePathFor(
                configPath, runtimeDirectory, false, QStringLiteral("aaaa"))
                .isEmpty());
    // Injected directory: unchanged, whatever the instance key.
    QCOMPARE(legacyLocalStatePathFor(
                 configPath, runtimeDirectory, true, QStringLiteral("aaaa")),
             legacyPath);
}

void JsonConfigRepositoryTests::textImportFailureNamesTheProtocolsItCouldNotUse()
{
    // End of the path the reported log line came from: nothing in the payload is
    // supported, so the import fails. The message is what the empty server panel
    // shows, and "no supported share URL or subscription payload was detected"
    // describes a document with no nodes in it -- these payloads have nodes, they
    // are just protocols this build cannot run. The types have to be named.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    SubscriptionService subscriptionService(repository);
    QNetworkAccessManager networkAccessManager;
    SubscriptionUpdateService updateService(repository, subscriptionService, networkAccessManager);
    Config config;

    const OperationResult clashResult = updateService.importFromText(
        config,
        QStringLiteral("proxies:\n"
                       "  - name: h1\n"
                       "    type: hysteria\n"
                       "    server: 1.2.3.4\n"
                       "    port: 443\n"
                       "  - name: m1\n"
                       "    type: ssh\n"
                       "    server: 5.6.7.8\n"
                       "    port: 22\n"));
    QVERIFY(!clashResult.success);
    QVERIFY(config.collection().servers.isEmpty());
    const QString firstLine = clashResult.message.section(QChar('\n'), 0, 0);
    QVERIFY2(firstLine.startsWith(QStringLiteral("No supported share URL")),
             qPrintable(clashResult.message));
    QVERIFY2(firstLine.contains(QStringLiteral("skipped 2 node(s)")), qPrintable(clashResult.message));
    QVERIFY2(firstLine.contains(QStringLiteral("hysteria")), qPrintable(clashResult.message));
    QVERIFY2(firstLine.contains(QStringLiteral("ssh")), qPrintable(clashResult.message));

    // A share-link list of unsupported protocols takes the other parser and has to
    // fail the same way -- it reports no skipped types, but it still must not claim
    // the reason is a missing payload, and it must still lead with its own sentence.
    const OperationResult textResult = updateService.importFromText(config, QStringLiteral("not a subscription at all"));
    QVERIFY(!textResult.success);
    QVERIFY(textResult.message.startsWith(QStringLiteral("No supported share URL")));
}


void JsonConfigRepositoryTests::subscriptionFetchFailureNamesTheProtocolsItCouldNotUse()
{
    // The reported log line came from this path: a subscription URL that downloaded
    // fine and parsed to nothing. An unparseable payload is retried before the fail
    // streak moves, so this case waits out one back-off rather than pinning the
    // ordering to an implementation detail -- what it asserts is the message, which
    // is the same on every attempt.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const int listenPort = server.serverPort();
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server]() {
        while (QTcpSocket* socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
                socket->readAll();
                const QByteArray body = QByteArrayLiteral(
                    "proxies:\n"
                    "  - name: h1\n"
                    "    type: hysteria\n"
                    "    server: 1.2.3.4\n"
                    "    port: 443\n"
                    "  - name: s1\n"
                    "    type: snell\n"
                    "    server: 5.6.7.8\n"
                    "    port: 443\n");
                QByteArray response = QByteArrayLiteral("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n");
                response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
                response += "Connection: close\r\n\r\n";
                response += body;
                socket->write(response);
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
        }
    });

    JsonConfigRepository repository(makeConfigPath(tempDir), makeRuntimeStateDirectory(tempDir));
    SubscriptionService subscriptionService(repository);
    QNetworkAccessManager networkAccessManager;
    SubscriptionUpdateService updateService(repository, subscriptionService, networkAccessManager);

    Config config;
    SubItem feed = makeSubscription();
    feed.remarks = QStringLiteral("feed");
    feed.url = QStringLiteral("http://127.0.0.1:%1/sub.yaml").arg(listenPort);
    config.collection().subscriptions = {feed};
    QVERIFY(repository.save(config));

    const OperationResult result = updateService.updateAll(config);
    QVERIFY2(!result.success, qPrintable(result.message));
    QVERIFY(config.collection().servers.isEmpty());

    // The reason, first. One subscription, nothing imported, so the batch totals
    // carry nothing the reason does not, and the empty server panel shows the first
    // line only -- leading with "Updated 0 of 1 subscription(s), imported 0
    // server(s)." put a restatement of "there are no servers" where the protocols
    // this build cannot run belonged. Each skipped node is named, not just typed:
    // "hysteria" tells the user their node is unsupported, 'hysteria "h1"' tells
    // them which one it is.
    const QString failLine = result.message.section(QChar('\n'), 0, 0);
    // The count is the node count and the list beside it is the types, not the
    // nodes: two nodes were skipped and they are one "hysteria" and one "snell". A
    // summary that named each node separately would repeat a type per node, which on
    // a real airport is forty identical lines.
    QVERIFY2(failLine.startsWith(QStringLiteral("[FAIL] feed returned no supported servers. "
                                                "skipped 2 node(s): hysteria, snell")),
             qPrintable(result.message));

    // The per-pass trail stays behind it: the diagnostic is read in the log panel,
    // which has room for all of it.
    QVERIFY2(result.message.section(QChar('\n'), 1, 1).contains(QStringLiteral("Subscription parse: pass 0 clash count=0")),
             qPrintable(result.message));

    // The totals still land -- behind the reason rather than in front of it.
    QVERIFY2(result.message.section(QChar('\n'), 2, 2).contains(
                 QStringLiteral("Updated 0 of 1 subscription(s), imported 0 server(s).")),
             qPrintable(result.message));
}

QTEST_MAIN(JsonConfigRepositoryTests)

#include "JsonConfigRepositoryTests.moc"
