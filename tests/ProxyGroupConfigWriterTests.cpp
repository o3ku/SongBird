#include <QtTest>

#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "domain/models/Config.h"
#include "appcore/LocationCatalog.h"
#include "appcore/LocationGroupLaunch.h"
#include "appcore/ProxyRuntimeInterfaces.h"
#include "domain/models/VmessItem.h"
#include "runtime/ClientConfigWriter.h"
#include "runtime/ProxyGroupTags.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/ICoreBackend.h"

namespace {

Config groupBaseConfig()
{
    Config config;
    config.localPort = 10808;
    config.collection().routingModeId = QStringLiteral("custom:1");
    return config;
}

void setProtocolCore(Config& config, ConfigType configType, CoreType coreType)
{
    config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(configType),
        static_cast<int>(coreType)});
}

VmessItem groupMember(ConfigType configType, const QString& address, const QString& remarks)
{
    VmessItem item;
    item.configType = configType;
    item.address = address;
    item.port = 443;
    item.id = QStringLiteral("11111111-1111-1111-1111-111111111111");
    item.security = QStringLiteral("auto");
    item.streamSecurity = QStringLiteral("tls");
    item.sni = address;
    item.remarks = remarks;
    return item;
}

QJsonObject outboundByTag(const QJsonObject& root, const QString& tag)
{
    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();
    for (const QJsonValue& value : outbounds) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("tag")).toString() == tag) {
            return outbound;
        }
    }
    return {};
}

// Only the group lookup matters to LocationGroupLaunch::plan; the rest answers "nothing".
class FakeGroupResolver final : public IRuntimeProfileResolver
{
public:
    std::optional<VmessItem> resolveActiveServer() const override { return std::nullopt; }
    CoreType resolveLaunchCoreType(const VmessItem&) const override { return CoreType::Unknown; }
    CoreInfo resolveCoreInfo(const VmessItem&) const override { return {}; }
    QString resolveRuntimeConfigPath(const VmessItem&) const override { return {}; }
    QStringList resolveCoreCandidates(CoreType) const override { return {}; }
    QString locateFirstExistingFile(const QStringList&) const override { return {}; }
    QString currentIndexId() const override { return {}; }
    CoreType resolveRuntimeCoreType(CoreType type) const override { return type; }
    QString resolveCoreInstallDirectory(CoreType) const override { return {}; }
    QList<VmessItem> resolveGroupServers(const QString& locationId) const override
    {
        lastLocationId = locationId;
        return members;
    }

    QList<VmessItem> members;
    mutable QString lastLocationId;
};

VmessItem indexedMember(ConfigType configType, const QString& indexId)
{
    VmessItem item = groupMember(configType, indexId + QStringLiteral(".example.com"), indexId);
    item.indexId = indexId;
    return item;
}

} // namespace

class ProxyGroupConfigWriterTests : public QObject {
    Q_OBJECT

private slots:
    void singBoxGroupRootBuildsUrlTestGroupOverMembers();
    void mihomoGroupRootBuildsUrlTestGroupOverMembers();
    void xrayGroupRootIsEmpty();
    void generateClientGroupConfigsDropsForeignCoreAndCustomMembers();
    void generateClientGroupConfigsFailsWhenNoMemberCanRunOnTheLaunchCore();
    void writeClientGroupConfigsWritesPrimaryAndReportsDroppedMembers();
    void writeClientGroupConfigsFlagsGenerationFailuresAsTargetUnusable();
    void generateClientGroupConfigsReAnchorsWhenTheAnchorCoreHasNoGroup();
    void writeClientGroupConfigsLeavesPlumbingFailuresTargetUsable();
    void generateClientGroupConfigsIgnoresThePreviousSessionsRuntimeCore();
    void planGroupLaunchReAnchorsOnTheFirstGroupCapableMember();
    void planGroupLaunchFiltersForeignMembersBeforeTheCap();
    void locationGroupLaunchPlanCapsAndNamesTheAnchorToRecord();
    void locationGroupLaunchRefusesOtherAndNamesGroupsForDisplay();
};

void ProxyGroupConfigWriterTests::singBoxGroupRootBuildsUrlTestGroupOverMembers()
{
    const Config config = groupBaseConfig();
    const ICoreBackend* backend = coreBackend(CoreType::SingBox);
    QVERIFY(backend != nullptr);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
        groupMember(ConfigType::Trojan, QStringLiteral("b.example.com"), QStringLiteral("b")),
    };
    const QJsonObject root = backend->buildClientGroupRoot(config, members);
    QVERIFY(!root.isEmpty());

    // The group takes over the "proxy" tag the route already names.
    const QJsonObject group = outboundByTag(root, QStringLiteral("proxy"));
    QCOMPARE(group.value(QStringLiteral("type")).toString(), QStringLiteral("urltest"));
    const QJsonArray groupMembers = group.value(QStringLiteral("outbounds")).toArray();
    QCOMPARE(groupMembers.size(), 2);
    QCOMPARE(groupMembers.at(0).toString(), proxyGroupMemberTag(1));
    QCOMPARE(groupMembers.at(1).toString(), proxyGroupMemberTag(2));
    // The probe knobs stay unset so the core defaults (generate_204 / 3m / 50ms) apply.
    QVERIFY(!group.contains(QStringLiteral("url")));
    QVERIFY(!group.contains(QStringLiteral("interval")));
    QVERIFY(!group.contains(QStringLiteral("tolerance")));

    QCOMPARE(
        outboundByTag(root, proxyGroupMemberTag(1)).value(QStringLiteral("server")).toString(),
        QStringLiteral("a.example.com"));
    QCOMPARE(
        outboundByTag(root, proxyGroupMemberTag(2)).value(QStringLiteral("server")).toString(),
        QStringLiteral("b.example.com"));
    QVERIFY(!outboundByTag(root, QStringLiteral("direct")).isEmpty());
    QVERIFY(!outboundByTag(root, QStringLiteral("block")).isEmpty());

    QCOMPARE(root.value(QStringLiteral("route")).toObject().value(QStringLiteral("final")).toString(),
             QStringLiteral("proxy"));
}

void ProxyGroupConfigWriterTests::mihomoGroupRootBuildsUrlTestGroupOverMembers()
{
    const Config config = groupBaseConfig();
    const ICoreBackend* backend = coreBackend(CoreType::Mihomo);
    QVERIFY(backend != nullptr);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
        groupMember(ConfigType::VMess, QStringLiteral("b.example.com"), QStringLiteral("b")),
    };
    const QJsonObject root = backend->buildClientGroupRoot(config, members);
    QVERIFY(!root.isEmpty());

    // The url-test group takes over the "proxy" group name the rules already reference.
    const QJsonArray groups = root.value(QStringLiteral("proxy-groups")).toArray();
    QCOMPARE(groups.size(), 1);
    const QJsonObject group = groups.at(0).toObject();
    QCOMPARE(group.value(QStringLiteral("name")).toString(), QStringLiteral("proxy"));
    QCOMPARE(group.value(QStringLiteral("type")).toString(), QStringLiteral("url-test"));
    const QJsonArray groupMembers = group.value(QStringLiteral("proxies")).toArray();
    QCOMPARE(groupMembers.size(), 2);
    QCOMPARE(groupMembers.at(0).toString(), proxyGroupMemberTag(1));
    QCOMPARE(groupMembers.at(1).toString(), proxyGroupMemberTag(2));

    const QJsonArray proxies = root.value(QStringLiteral("proxies")).toArray();
    QCOMPARE(proxies.size(), 2);
    QCOMPARE(
        proxies.at(0).toObject().value(QStringLiteral("name")).toString(),
        proxyGroupMemberTag(1));
    QCOMPARE(
        proxies.at(1).toObject().value(QStringLiteral("server")).toString(),
        QStringLiteral("b.example.com"));
}

void ProxyGroupConfigWriterTests::xrayGroupRootIsEmpty()
{
    const Config config = groupBaseConfig();
    const ICoreBackend* backend = coreBackend(CoreType::Xray);
    QVERIFY(backend != nullptr);

    const QList<VmessItem> members{groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a"))};
    // Xray has no native auto-select group; the default reports "unsupported" as an empty root.
    QVERIFY(backend->buildClientGroupRoot(config, members).isEmpty());
}

void ProxyGroupConfigWriterTests::generateClientGroupConfigsDropsForeignCoreAndCustomMembers()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::SingBox);
    setProtocolCore(config, ConfigType::Hysteria2, CoreType::Xray);

    VmessItem customMember = groupMember(ConfigType::Custom, QStringLiteral("custom.json"), QStringLiteral("custom"));
    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
        groupMember(ConfigType::Hysteria2, QStringLiteral("h.example.com"), QStringLiteral("h")),
        customMember,
        groupMember(ConfigType::VMess, QStringLiteral("b.example.com"), QStringLiteral("b")),
    };

    ClientConfigWriter writer;
    const ClientConfigWriter::GroupGeneration generation = writer.generateClientGroupConfigs(config, members);
    QVERIFY(generation.generated.result.success);

    QCOMPARE(generation.embeddedMembers.size(), 2);
    QCOMPARE(generation.embeddedMembers.first().address, QStringLiteral("a.example.com"));
    QCOMPARE(generation.embeddedMembers.last().address, QStringLiteral("b.example.com"));
    const QStringList expectedDropped{QStringLiteral("h"), QStringLiteral("custom")};
    QCOMPARE(generation.droppedMemberNames, expectedDropped);
    QVERIFY(!generation.generated.primary.root.isEmpty());
}

void ProxyGroupConfigWriterTests::generateClientGroupConfigsFailsWhenNoMemberCanRunOnTheLaunchCore()
{
    // Every protocol is pinned to Xray, whose generator has no auto-select group.
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
        groupMember(ConfigType::VMess, QStringLiteral("b.example.com"), QStringLiteral("b")),
    };

    ClientConfigWriter writer;
    const ClientConfigWriter::GroupGeneration generation = writer.generateClientGroupConfigs(config, members);
    QVERIFY(!generation.generated.result.success);
    QVERIFY(generation.generated.primary.root.isEmpty());
    QVERIFY2(generation.generated.result.message.contains(QStringLiteral("Xray")),
             qPrintable(generation.generated.result.message));
}

// A mixed-core group anchored on the core without a native auto-select group (Xray): the first
// member that can run on a group-capable core takes over the launch core instead of failing the
// whole group; the foreign anchor is dropped with the other foreign members.
void ProxyGroupConfigWriterTests::generateClientGroupConfigsReAnchorsWhenTheAnchorCoreHasNoGroup()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);
    setProtocolCore(config, ConfigType::Trojan, CoreType::SingBox);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("xray-anchor.example.com"), QStringLiteral("xray-anchor")),
        groupMember(ConfigType::Trojan, QStringLiteral("t.example.com"), QStringLiteral("t")),
    };

    ClientConfigWriter writer;
    const ClientConfigWriter::GroupGeneration generation = writer.generateClientGroupConfigs(config, members);
    QVERIFY2(generation.generated.result.success, qPrintable(generation.generated.result.message));

    QCOMPARE(generation.embeddedMembers.size(), 1);
    QCOMPARE(generation.embeddedMembers.first().address, QStringLiteral("t.example.com"));
    QCOMPARE(generation.droppedMemberNames, QStringList{QStringLiteral("xray-anchor")});

    const QJsonArray outbounds = generation.generated.primary.root.value(QStringLiteral("outbounds")).toArray();
    bool sawGroup = false;
    for (const QJsonValue& value : outbounds) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("tag")).toString() == QStringLiteral("proxy")) {
            sawGroup = true;
            QCOMPARE(outbound.value(QStringLiteral("type")).toString(), QStringLiteral("urltest"));
            QCOMPARE(outbound.value(QStringLiteral("outbounds")).toArray().size(), 1);
        }
    }
    QVERIFY(sawGroup);
}

void ProxyGroupConfigWriterTests::writeClientGroupConfigsWritesPrimaryAndReportsDroppedMembers()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::SingBox);
    setProtocolCore(config, ConfigType::Hysteria2, CoreType::Xray);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
        groupMember(ConfigType::Hysteria2, QStringLiteral("h.example.com"), QStringLiteral("h")),
    };

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString filePath = directory.filePath(QStringLiteral("config.generated.json"));

    ClientConfigWriter writer;
    QList<VmessItem> embeddedMembers;
    QStringList auxiliaryPaths;
    const OperationResult result = writer.writeClientGroupConfigs(
        config, members, filePath, &auxiliaryPaths, &embeddedMembers);
    QVERIFY2(result.success, qPrintable(result.message));

    QVERIFY(QFile::exists(filePath));
    QCOMPARE(embeddedMembers.size(), 1);
    QCOMPARE(embeddedMembers.first().address, QStringLiteral("a.example.com"));
    QVERIFY2(result.message.contains(QStringLiteral("Skipped 1 member(s)")),
             qPrintable(result.message));
    QVERIFY2(result.message.contains(QStringLiteral("h")), qPrintable(result.message));
}

// The unusable-target flag: a generation failure (the member set itself cannot run as a group)
// marks the target spent so the session can offer leaving group mode; a plumbing failure (path,
// disk) does not, because a single-node write on the same disk would fail identically.
void ProxyGroupConfigWriterTests::writeClientGroupConfigsFlagsGenerationFailuresAsTargetUnusable()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
    };

    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    ClientConfigWriter writer;
    bool targetUnusable = false;
    const OperationResult result = writer.writeClientGroupConfigs(
        config, members, directory.filePath(QStringLiteral("config.generated.json")),
        nullptr, nullptr, &targetUnusable);
    QVERIFY(!result.success);
    QVERIFY(targetUnusable);
}

void ProxyGroupConfigWriterTests::writeClientGroupConfigsLeavesPlumbingFailuresTargetUsable()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::SingBox);

    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
    };

    ClientConfigWriter writer;
    bool targetUnusable = false;
    // An empty runtime path fails before generation is ever consulted.
    const OperationResult result = writer.writeClientGroupConfigs(
        config, members, QString(), nullptr, nullptr, &targetUnusable);
    QVERIFY(!result.success);
    QVERIFY(!targetUnusable);
}


// The shared writer keeps the runtime core of whatever session ran last (an Xray single node,
// say). A group generation must not inherit it: unpinned VMess members would all resolve onto
// Xray, which has no auto-select group, and the group would be refused although sing-box can run
// every one of them.
void ProxyGroupConfigWriterTests::generateClientGroupConfigsIgnoresThePreviousSessionsRuntimeCore()
{
    const Config config = groupBaseConfig();
    const QList<VmessItem> members{
        groupMember(ConfigType::VMess, QStringLiteral("a.example.com"), QStringLiteral("a")),
        groupMember(ConfigType::VMess, QStringLiteral("b.example.com"), QStringLiteral("b")),
    };

    ClientConfigWriter writer;
    CoreInfo previousSessionCore;
    previousSessionCore.type = CoreType::Xray;
    // A version is passed so the writer does not try to run an Xray executable to probe one.
    writer.setRuntimeCoreInfo(previousSessionCore, QStringLiteral("25.1.1"));

    const ClientConfigWriter::GroupGeneration generation = writer.generateClientGroupConfigs(config, members);
    QVERIFY2(generation.generated.result.success, qPrintable(generation.generated.result.message));
    QCOMPARE(generation.embeddedMembers.size(), 2);
    QCOMPARE(outboundByTag(generation.generated.primary.root, QStringLiteral("proxy"))
                 .value(QStringLiteral("type")).toString(),
             QStringLiteral("urltest"));
}

// The session launches the plan's launch core, so the plan must put the member it re-anchored on
// first: that member is the one whose core is resolved and started.
void ProxyGroupConfigWriterTests::planGroupLaunchReAnchorsOnTheFirstGroupCapableMember()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);
    setProtocolCore(config, ConfigType::Trojan, CoreType::SingBox);

    const QList<VmessItem> members{
        indexedMember(ConfigType::VMess, QStringLiteral("xray-anchor")),
        indexedMember(ConfigType::Trojan, QStringLiteral("trojan-1")),
        indexedMember(ConfigType::Trojan, QStringLiteral("trojan-2")),
    };

    const ClientConfigWriter::GroupLaunchPlan plan =
        ClientConfigWriter::planGroupLaunch(config, members, {CoreType::Xray, CoreType::SingBox});
    QCOMPARE(static_cast<int>(plan.launchCore), static_cast<int>(CoreType::SingBox));
    QCOMPARE(plan.members.size(), 2);
    QCOMPARE(plan.members.first().indexId, QStringLiteral("trojan-1"));
    QCOMPARE(plan.droppedMemberNames, QStringList{QStringLiteral("xray-anchor")});
    QVERIFY(plan.failureMessage.isEmpty());
}

// Filter first, cap second: five foreign members at the head of a 27-member group must not cost
// five compatible members their place under the cap of 20.
void ProxyGroupConfigWriterTests::planGroupLaunchFiltersForeignMembersBeforeTheCap()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);
    setProtocolCore(config, ConfigType::Trojan, CoreType::SingBox);

    QList<VmessItem> members;
    for (int index = 0; index < 5; ++index) {
        members.append(indexedMember(ConfigType::VMess, QStringLiteral("xray-%1").arg(index)));
    }
    for (int index = 0; index < 22; ++index) {
        members.append(indexedMember(ConfigType::Trojan, QStringLiteral("trojan-%1").arg(index)));
    }

    const ClientConfigWriter::GroupLaunchPlan plan = ClientConfigWriter::planGroupLaunch(
        config, members, {CoreType::Xray, CoreType::SingBox}, LocationGroupLaunch::kMaxGroupMembers);
    QCOMPARE(plan.members.size(), 20);
    QCOMPARE(plan.compatibleMemberCount, 22);
    QCOMPARE(plan.droppedMemberNames.size(), 5);
    for (const VmessItem& member : plan.members) {
        QCOMPARE(static_cast<int>(member.configType), static_cast<int>(ConfigType::Trojan));
    }
    QCOMPARE(plan.members.first().indexId, QStringLiteral("trojan-0"));
}

// The host records the plan's anchor as the current node so a whole-group failure has a member
// to fail over from; the plan is the same one the session runs (resolver order, cap included).
void ProxyGroupConfigWriterTests::locationGroupLaunchPlanCapsAndNamesTheAnchorToRecord()
{
    Config config = groupBaseConfig();
    setProtocolCore(config, ConfigType::VMess, CoreType::Xray);
    setProtocolCore(config, ConfigType::Trojan, CoreType::SingBox);

    FakeGroupResolver resolver;
    resolver.members.append(indexedMember(ConfigType::VMess, QStringLiteral("xray-current")));
    for (int index = 0; index < 25; ++index) {
        resolver.members.append(indexedMember(ConfigType::Trojan, QStringLiteral("us-%1").arg(index)));
    }

    const ClientConfigWriter::GroupLaunchPlan plan = LocationGroupLaunch::plan(
        resolver, config, QStringLiteral(" US "), {CoreType::Xray, CoreType::SingBox});
    QCOMPARE(resolver.lastLocationId, QStringLiteral("US"));
    QCOMPARE(plan.members.size(), LocationGroupLaunch::kMaxGroupMembers);
    QCOMPARE(plan.members.first().indexId, QStringLiteral("us-0"));

    // A current node outside the group (or one the plan could not anchor on) is replaced...
    QCOMPARE(LocationGroupLaunch::anchorToRecord(QStringLiteral("jp-1"), plan), QStringLiteral("us-0"));
    QCOMPARE(LocationGroupLaunch::anchorToRecord(QStringLiteral("xray-current"), plan), QStringLiteral("us-0"));
    // ...an anchor already recorded is left alone, and an empty plan records nothing.
    QVERIFY(LocationGroupLaunch::anchorToRecord(QStringLiteral("us-0"), plan).isEmpty());
    QVERIFY(LocationGroupLaunch::anchorToRecord(QStringLiteral("jp-1"), ClientConfigWriter::GroupLaunchPlan{}).isEmpty());
}

void ProxyGroupConfigWriterTests::locationGroupLaunchRefusesOtherAndNamesGroupsForDisplay()
{
    QVERIFY(LocationGroupLaunch::canActivateAsGroup(QStringLiteral("US")));
    QVERIFY(LocationGroupLaunch::canActivateAsGroup(QStringLiteral("FAVORITE")));
    QVERIFY(!LocationGroupLaunch::canActivateAsGroup(QStringLiteral("OTHER")));
    QVERIFY(!LocationGroupLaunch::canActivateAsGroup(QString()));
    // Older versions persisted OTHER; the gate compares case-insensitively.
    QVERIFY(!LocationGroupLaunch::canActivateAsGroup(QStringLiteral("other")));
    QVERIFY(!LocationGroupLaunch::canActivateAsGroup(QStringLiteral(" Other ")));
    QVERIFY(LocationGroupLaunch::canActivateAsGroup(QStringLiteral("us")));
    QCOMPARE(LocationCatalog::groupTargetId(QStringLiteral(" jp ")), QStringLiteral("JP"));
    QCOMPARE(LocationCatalog::groupTargetId(QStringLiteral("favorite")), QStringLiteral("FAVORITE"));
    QVERIFY(LocationCatalog::groupTargetId(QStringLiteral("oThEr")).isEmpty());
    QCOMPARE(LocationCatalog::groupTargetId(QStringLiteral("XX")), QStringLiteral("XX"));

    // The plan is the same gate: OTHER plans nothing, never asking the resolver for members.
    FakeGroupResolver resolver;
    resolver.members.append(indexedMember(ConfigType::Trojan, QStringLiteral("fr-1")));
    resolver.members.append(indexedMember(ConfigType::Trojan, QStringLiteral("ca-1")));
    const ClientConfigWriter::GroupLaunchPlan otherPlan = LocationGroupLaunch::plan(
        resolver, groupBaseConfig(), QStringLiteral("other"), {CoreType::SingBox});
    QVERIFY(otherPlan.members.isEmpty());
    QVERIFY(resolver.lastLocationId.isEmpty());

    QCOMPARE(LocationGroupLaunch::displayName(QStringLiteral("TW")), QStringLiteral("HK/TW"));
    QCOMPARE(LocationGroupLaunch::displayName(QStringLiteral("GB")), QStringLiteral("UK"));
    QCOMPARE(LocationGroupLaunch::displayName(QStringLiteral("US")), QStringLiteral("US"));
    QCOMPARE(LocationGroupLaunch::displayName(QStringLiteral("FAVORITE")), QStringLiteral("Favorite"));
    QCOMPARE(LocationGroupLaunch::displayName(QStringLiteral("OTHER")), QStringLiteral("Other"));
    // An id the catalog does not know (hand-edited state) is shown as it is rather than hidden.
    QCOMPARE(LocationGroupLaunch::displayName(QStringLiteral("XX")), QStringLiteral("XX"));
}

QTEST_MAIN(ProxyGroupConfigWriterTests)
#include "ProxyGroupConfigWriterTests.moc"
