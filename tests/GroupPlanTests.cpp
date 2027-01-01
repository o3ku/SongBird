#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QTemporaryDir>

#include "runtime/ClientConfigWriter.h"
#include "runtime/GroupPlan.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/ICoreBackend.h"

class GroupPlanTests : public QObject {
    Q_OBJECT

private slots:
    void buildGroupPlanPicksFastestTestedFirstAndCapsAtTen();
    void buildGroupPlanWithoutTestResultsKeepsOriginalOrder();
    void buildGroupPlanDropsNodesWithoutUdpAndDuplicates();
    void buildGroupPlanReturnsEmptyPlanBelowTwoNodes();
    void fixedModeHasNoGroupStructureOnAnyCore();
    void singBoxGroupRendersUrlTestMembersAndRouteFinal();
    void singBoxGroupWithCustomNameRewritesProxyReferences();
    void mihomoGroupRendersUrlTestAndRulesPointAtGroup();
    void xrayGroupRendersBalancerObservatoryAndBalancerTagRules();
    void xrayGroupAppliesFragmentDialerProxyToEveryMember();
    void groupFallsBackToFixedNodeWhenTooFewUsableMembers();
    void clientConfigWriterPassesGroupPlanThroughAndFixedModeIsUnchanged();
    void buildGroupPlanAlwaysContainsCurrentNode();
    void mihomoGroupAvoidsReservedDirectRejectNames();
    void writerReportsRenderedGroupAndEndpointOutcome();
    void writerFallbackReportsNoGroupAndStripsEndpointUnlessRealtime();
    void writerXrayGroupRendersWithoutEndpointAndCustomRendersNeither();
};

namespace {

VmessItem node(const QString& indexId, const QString& testResult = {})
{
    VmessItem item;
    item.indexId = indexId;
    item.configType = ConfigType::VMess;
    item.address = QStringLiteral("example.com");
    item.port = 443;
    item.id = QStringLiteral("11111111-1111-1111-1111-111111111111");
    item.security = QStringLiteral("auto");
    item.network = QStringLiteral("tcp");
    item.remarks = indexId;
    item.testResult = testResult;
    return item;
}

GroupPlan planOf(const QList<VmessItem>& nodes, const QString& groupName = {})
{
    GroupPlan plan;
    plan.nodes = nodes;
    plan.probeUrl = QStringLiteral("https://www.gstatic.com/generate_204");
    if (!groupName.isEmpty()) {
        plan.groupName = groupName;
    }
    return plan;
}

QJsonObject rootFor(CoreType coreType, const Config& config, const VmessItem& server,
    const std::optional<GroupPlan>& plan = std::nullopt)
{
    const ICoreBackend* backend = coreBackend(coreType);
    if (backend == nullptr) {
        return {};
    }
    return plan.has_value() ? backend->buildClientRoot(config, server, plan)
                            : backend->buildClientRoot(config, server);
}

QJsonObject findByKey(const QJsonArray& array, const QString& key, const QString& value)
{
    for (const QJsonValue& entry : array) {
        const QJsonObject object = entry.toObject();
        if (object.value(key).toString() == value) {
            return object;
        }
    }
    return {};
}

QStringList stringValues(const QJsonArray& array)
{
    QStringList values;
    for (const QJsonValue& entry : array) {
        values.append(entry.toString());
    }
    return values;
}

Config configForCore(CoreType coreType)
{
    Config config;
    config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess),
        static_cast<int>(coreType)});
    return config;
}

LoopbackControlEndpoint::Endpoint testEndpoint()
{
    LoopbackControlEndpoint::Endpoint endpoint;
    endpoint.port = 19090;
    endpoint.secret = QStringLiteral("test-secret");
    return endpoint;
}

bool planContains(const GroupPlan& plan, const QString& indexId)
{
    for (const VmessItem& item : plan.nodes) {
        if (item.indexId == indexId) {
            return true;
        }
    }
    return false;
}

} // namespace

void GroupPlanTests::buildGroupPlanPicksFastestTestedFirstAndCapsAtTen()
{
    QList<VmessItem> nodes;
    for (int index = 0; index < 12; ++index) {
        // Slowest first in the input, so a pass proves the sort happened.
        nodes.append(node(
            QStringLiteral("node-%1").arg(index),
            QStringLiteral("%1 ms").arg((12 - index) * 10)));
    }

    const GroupPlan plan = buildGroupPlan(nodes, QStringLiteral("https://example.com/generate_204"));

    QVERIFY(plan.isValid());
    QCOMPARE(plan.nodes.size(), 10);
    QCOMPARE(plan.nodes.constFirst().indexId, QStringLiteral("node-11"));
    QCOMPARE(plan.nodes.constLast().indexId, QStringLiteral("node-2"));
    QCOMPARE(plan.intervalSeconds, 180);
    QCOMPARE(plan.toleranceMs, 50);
    QCOMPARE(plan.resolvedGroupName(), QStringLiteral("proxy"));

    // A tested node outranks untested ones, which only fill the subset.
    const GroupPlan mixed = buildGroupPlan(
        {node(QStringLiteral("untested-a")),
         node(QStringLiteral("tested"), QStringLiteral("Accessible 900 ms")),
         node(QStringLiteral("untested-b"))},
        {});
    QCOMPARE(mixed.nodes.size(), 3);
    QCOMPARE(mixed.nodes.at(0).indexId, QStringLiteral("tested"));
    QCOMPARE(mixed.nodes.at(1).indexId, QStringLiteral("untested-a"));
    QCOMPARE(mixed.nodes.at(2).indexId, QStringLiteral("untested-b"));
    QVERIFY(!mixed.resolvedProbeUrl().isEmpty());
}

void GroupPlanTests::buildGroupPlanWithoutTestResultsKeepsOriginalOrder()
{
    QList<VmessItem> nodes;
    for (int index = 0; index < 12; ++index) {
        nodes.append(node(QStringLiteral("node-%1").arg(index)));
    }

    const GroupPlan plan = buildGroupPlan(nodes, {});

    QCOMPARE(plan.nodes.size(), 10);
    QCOMPARE(plan.nodes.constFirst().indexId, QStringLiteral("node-0"));
    QCOMPARE(plan.nodes.constLast().indexId, QStringLiteral("node-9"));
}

void GroupPlanTests::buildGroupPlanDropsNodesWithoutUdpAndDuplicates()
{
    VmessItem noUdp = node(QStringLiteral("no-udp"), QStringLiteral("1 ms"));
    noUdp.udpSupported = false;
    VmessItem udpDeclared = node(QStringLiteral("udp-ok"), QStringLiteral("30 ms"));
    udpDeclared.udpSupported = true;

    const GroupPlan plan = buildGroupPlan(
        {noUdp,
         node(QStringLiteral("fast"), QStringLiteral("10 ms")),
         node(QStringLiteral("fast"), QStringLiteral("5 ms")),
         udpDeclared},
        {});

    QCOMPARE(plan.nodes.size(), 2);
    QCOMPARE(plan.nodes.at(0).indexId, QStringLiteral("fast"));
    QCOMPARE(plan.nodes.at(1).indexId, QStringLiteral("udp-ok"));
}

void GroupPlanTests::buildGroupPlanReturnsEmptyPlanBelowTwoNodes()
{
    QVERIFY(!buildGroupPlan({}, {}).isValid());
    QVERIFY(buildGroupPlan({node(QStringLiteral("only"))}, {}).nodes.isEmpty());

    VmessItem noUdp = node(QStringLiteral("no-udp"));
    noUdp.udpSupported = false;
    QVERIFY(buildGroupPlan({node(QStringLiteral("only")), noUdp}, {}).nodes.isEmpty());
}

void GroupPlanTests::fixedModeHasNoGroupStructureOnAnyCore()
{
    const Config config;
    const VmessItem server = node(QStringLiteral("fixed"));

    const QJsonObject singBox = rootFor(CoreType::SingBox, config, server);
    QVERIFY(findByKey(singBox.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("type"), QStringLiteral("urltest")).isEmpty());
    QCOMPARE(singBox.value(QStringLiteral("route")).toObject()
                 .value(QStringLiteral("final")).toString(),
        QStringLiteral("proxy"));

    const QJsonObject mihomo = rootFor(CoreType::Mihomo, config, server);
    QCOMPARE(mihomo.value(QStringLiteral("proxies")).toArray().size(), 1);
    QVERIFY(findByKey(mihomo.value(QStringLiteral("proxy-groups")).toArray(),
        QStringLiteral("type"), QStringLiteral("url-test")).isEmpty());

    const QJsonObject xray = rootFor(CoreType::Xray, config, server);
    QVERIFY(!xray.contains(QStringLiteral("observatory")));
    QVERIFY(!xray.value(QStringLiteral("routing")).toObject()
                 .contains(QStringLiteral("balancers")));
    QVERIFY(!findByKey(xray.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("tag"), QStringLiteral("proxy")).isEmpty());
}

void GroupPlanTests::singBoxGroupRendersUrlTestMembersAndRouteFinal()
{
    const Config config;
    const GroupPlan plan = planOf(
        {node(QStringLiteral("a")), node(QStringLiteral("b")), node(QStringLiteral("c"))});

    const QJsonObject root = rootFor(CoreType::SingBox, config, plan.nodes.constFirst(), plan);
    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();

    const QJsonObject urlTest = findByKey(
        outbounds, QStringLiteral("type"), QStringLiteral("urltest"));
    QVERIFY(!urlTest.isEmpty());
    QCOMPARE(urlTest.value(QStringLiteral("tag")).toString(), QStringLiteral("proxy"));
    QCOMPARE(stringValues(urlTest.value(QStringLiteral("outbounds")).toArray()),
        QStringList({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
    QCOMPARE(urlTest.value(QStringLiteral("url")).toString(), plan.probeUrl);
    QCOMPARE(urlTest.value(QStringLiteral("interval")).toString(), QStringLiteral("180s"));
    QCOMPARE(urlTest.value(QStringLiteral("tolerance")).toInt(), 50);
    QCOMPARE(urlTest.value(QStringLiteral("interrupt_exist_connections")).toBool(), false);
    for (const QString& tag : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
             QStringLiteral("direct"), QStringLiteral("block")}) {
        QVERIFY2(!findByKey(outbounds, QStringLiteral("tag"), tag).isEmpty(), qPrintable(tag));
    }
    QCOMPARE(root.value(QStringLiteral("route")).toObject()
                 .value(QStringLiteral("final")).toString(),
        QStringLiteral("proxy"));
}

void GroupPlanTests::singBoxGroupWithCustomNameRewritesProxyReferences()
{
    const Config config;
    const GroupPlan plan = planOf(
        {node(QStringLiteral("a")), node(QStringLiteral("b"))}, QStringLiteral("auto"));

    const QJsonObject root = rootFor(CoreType::SingBox, config, plan.nodes.constFirst(), plan);

    QCOMPARE(root.value(QStringLiteral("route")).toObject()
                 .value(QStringLiteral("final")).toString(),
        QStringLiteral("auto"));
    const QJsonArray rules = root.value(QStringLiteral("route")).toObject()
                                 .value(QStringLiteral("rules")).toArray();
    bool sawAutoRule = false;
    for (const QJsonValue& entry : rules) {
        const QString outbound = entry.toObject().value(QStringLiteral("outbound")).toString();
        QVERIFY(outbound != QStringLiteral("proxy"));
        sawAutoRule = sawAutoRule || outbound == QStringLiteral("auto");
    }
    QVERIFY(sawAutoRule);
    const QJsonArray dnsServers = root.value(QStringLiteral("dns")).toObject()
                                      .value(QStringLiteral("servers")).toArray();
    bool sawAutoDetour = false;
    for (const QJsonValue& entry : dnsServers) {
        const QString detour = entry.toObject().value(QStringLiteral("detour")).toString();
        QVERIFY(detour != QStringLiteral("proxy"));
        sawAutoDetour = sawAutoDetour || detour == QStringLiteral("auto");
    }
    QVERIFY(sawAutoDetour);
}

void GroupPlanTests::mihomoGroupRendersUrlTestAndRulesPointAtGroup()
{
    const Config config;
    const GroupPlan plan = planOf(
        {node(QStringLiteral("a")), node(QStringLiteral("b")), node(QStringLiteral("c"))});

    const QJsonObject root = rootFor(CoreType::Mihomo, config, plan.nodes.constFirst(), plan);

    const QJsonArray proxies = root.value(QStringLiteral("proxies")).toArray();
    QCOMPARE(proxies.size(), 3);
    for (const QString& name : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}) {
        QVERIFY2(!findByKey(proxies, QStringLiteral("name"), name).isEmpty(), qPrintable(name));
    }
    const QJsonObject group = findByKey(root.value(QStringLiteral("proxy-groups")).toArray(),
        QStringLiteral("type"), QStringLiteral("url-test"));
    QVERIFY(!group.isEmpty());
    QCOMPARE(group.value(QStringLiteral("name")).toString(), QStringLiteral("proxy"));
    QCOMPARE(stringValues(group.value(QStringLiteral("proxies")).toArray()),
        QStringList({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
    QCOMPARE(group.value(QStringLiteral("url")).toString(), plan.probeUrl);
    QCOMPARE(group.value(QStringLiteral("interval")).toInt(), 180);
    QCOMPARE(group.value(QStringLiteral("tolerance")).toInt(), 50);
    QCOMPARE(group.value(QStringLiteral("lazy")).toBool(), true);
    QVERIFY(stringValues(root.value(QStringLiteral("rules")).toArray())
                .contains(QStringLiteral("MATCH,proxy")));
}

void GroupPlanTests::xrayGroupRendersBalancerObservatoryAndBalancerTagRules()
{
    const Config config;
    const GroupPlan plan = planOf(
        {node(QStringLiteral("a")), node(QStringLiteral("b")), node(QStringLiteral("c"))});

    const QJsonObject root = rootFor(CoreType::Xray, config, plan.nodes.constFirst(), plan);
    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();
    for (const QString& tag : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
             QStringLiteral("direct"), QStringLiteral("block")}) {
        QVERIFY2(!findByKey(outbounds, QStringLiteral("tag"), tag).isEmpty(), qPrintable(tag));
    }
    QVERIFY(findByKey(outbounds, QStringLiteral("tag"), QStringLiteral("proxy")).isEmpty());

    const QJsonObject routing = root.value(QStringLiteral("routing")).toObject();
    const QJsonArray balancers = routing.value(QStringLiteral("balancers")).toArray();
    QCOMPARE(balancers.size(), 1);
    const QJsonObject balancer = balancers.at(0).toObject();
    QCOMPARE(balancer.value(QStringLiteral("tag")).toString(), QStringLiteral("proxy"));
    QCOMPARE(stringValues(balancer.value(QStringLiteral("selector")).toArray()),
        QStringList({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
    QCOMPARE(balancer.value(QStringLiteral("strategy")).toObject()
                 .value(QStringLiteral("type")).toString(),
        QStringLiteral("leastPing"));

    bool sawBalancerRule = false;
    for (const QJsonValue& entry : routing.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject rule = entry.toObject();
        QVERIFY(rule.value(QStringLiteral("outboundTag")).toString()
            != QStringLiteral("proxy"));
        if (rule.value(QStringLiteral("balancerTag")).toString() == QStringLiteral("proxy")) {
            sawBalancerRule = true;
            QVERIFY(!rule.contains(QStringLiteral("outboundTag")));
        }
    }
    QVERIFY(sawBalancerRule);

    const QJsonObject observatory = root.value(QStringLiteral("observatory")).toObject();
    QCOMPARE(stringValues(observatory.value(QStringLiteral("subjectSelector")).toArray()),
        QStringList({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
    QCOMPARE(observatory.value(QStringLiteral("probeUrl")).toString(), plan.probeUrl);
    QCOMPARE(observatory.value(QStringLiteral("probeInterval")).toString(),
        QStringLiteral("180s"));
}

void GroupPlanTests::xrayGroupAppliesFragmentDialerProxyToEveryMember()
{
    Config config;
    config.dns().enableFragment = true;
    VmessItem first = node(QStringLiteral("a"));
    first.streamSecurity = QStringLiteral("tls");
    VmessItem second = node(QStringLiteral("b"));
    second.streamSecurity = QStringLiteral("tls");
    const GroupPlan plan = planOf({first, second});

    const QJsonObject root = rootFor(CoreType::Xray, config, first, plan);
    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();

    int fragmentOutbounds = 0;
    for (const QJsonValue& entry : outbounds) {
        const QJsonObject outbound = entry.toObject();
        const QString tag = outbound.value(QStringLiteral("tag")).toString();
        if (tag == QStringLiteral("frag-proxy")) {
            ++fragmentOutbounds;
            continue;
        }
        if (tag == QStringLiteral("a") || tag == QStringLiteral("b")) {
            const QString dialerProxy = outbound.value(QStringLiteral("streamSettings"))
                                            .toObject().value(QStringLiteral("sockopt"))
                                            .toObject().value(QStringLiteral("dialerProxy"))
                                            .toString();
            QCOMPARE(dialerProxy, QStringLiteral("frag-proxy"));
        }
    }
    QCOMPARE(fragmentOutbounds, 1);
}

void GroupPlanTests::groupFallsBackToFixedNodeWhenTooFewUsableMembers()
{
    const Config config;
    const VmessItem server = node(QStringLiteral("fixed"));

    // TUIC renders on sing-box but not on mihomo/xray, so a TUIC-only plan
    // must degrade to the fixed node there instead of an empty group.
    VmessItem tuicA = node(QStringLiteral("tuic-a"));
    tuicA.configType = ConfigType::TUIC;
    VmessItem tuicB = node(QStringLiteral("tuic-b"));
    tuicB.configType = ConfigType::TUIC;
    const GroupPlan plan = planOf({tuicA, tuicB});

    const QJsonObject mihomo = rootFor(CoreType::Mihomo, config, server, plan);
    QCOMPARE(mihomo.value(QStringLiteral("proxies")).toArray().size(), 1);
    QVERIFY(findByKey(mihomo.value(QStringLiteral("proxy-groups")).toArray(),
        QStringLiteral("type"), QStringLiteral("url-test")).isEmpty());

    const QJsonObject xray = rootFor(CoreType::Xray, config, server, plan);
    QVERIFY(!xray.contains(QStringLiteral("observatory")));
    QVERIFY(!findByKey(xray.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("tag"), QStringLiteral("proxy")).isEmpty());
}

void GroupPlanTests::clientConfigWriterPassesGroupPlanThroughAndFixedModeIsUnchanged()
{
    Config config;
    config.policy().coreTypeItems.append(CoreTypeItem{
        static_cast<int>(ConfigType::VMess),
        static_cast<int>(CoreType::SingBox)});
    const VmessItem server = node(QStringLiteral("a"));
    const GroupPlan plan = planOf({server, node(QStringLiteral("b"))});

    ClientConfigWriter writer;
    writer.setExistingCoreTypes({CoreType::SingBox});

    const QJsonObject fixed = writer.generateClientConfigs(config, server).primary.root;
    const QJsonObject invalidPlan = writer.generateClientConfigs(
        config, server, GroupPlan{}).primary.root;
    QCOMPARE(invalidPlan, fixed);
    QVERIFY(findByKey(fixed.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("type"), QStringLiteral("urltest")).isEmpty());

    const QJsonObject grouped = writer.generateClientConfigs(config, server, plan).primary.root;
    QVERIFY(!findByKey(grouped.value(QStringLiteral("outbounds")).toArray(),
        QStringLiteral("type"), QStringLiteral("urltest")).isEmpty());
}

void GroupPlanTests::buildGroupPlanAlwaysContainsCurrentNode()
{
    QList<VmessItem> nodes;
    for (int index = 0; index < 12; ++index) {
        nodes.append(node(
            QStringLiteral("node-%1").arg(index),
            QStringLiteral("%1 ms").arg((index + 1) * 10)));
    }
    // The slowest node is the current one: ranked past the cap, it still
    // gets a slot, displacing the lowest-ranked other member.
    const GroupPlan plan = buildGroupPlan(nodes, {}, {}, QStringLiteral("node-11"));
    QCOMPARE(plan.nodes.size(), 10);
    QVERIFY(planContains(plan, QStringLiteral("node-11")));
    QVERIFY(!planContains(plan, QStringLiteral("node-9")));
    QCOMPARE(plan.nodes.constFirst().indexId, QStringLiteral("node-0"));

    // Untested current node among tested ones.
    QList<VmessItem> mixed;
    for (int index = 0; index < 11; ++index) {
        mixed.append(node(
            QStringLiteral("tested-%1").arg(index),
            QStringLiteral("%1 ms").arg((index + 1) * 10)));
    }
    mixed.append(node(QStringLiteral("current")));
    const GroupPlan mixedPlan = buildGroupPlan(mixed, {}, {}, QStringLiteral("current"));
    QCOMPARE(mixedPlan.nodes.size(), 10);
    QVERIFY(planContains(mixedPlan, QStringLiteral("current")));

    // A current node that declares no UDP is kept; other no-UDP nodes
    // are still dropped.
    VmessItem currentNoUdp = node(QStringLiteral("current"), QStringLiteral("5 ms"));
    currentNoUdp.udpSupported = false;
    VmessItem otherNoUdp = node(QStringLiteral("other"), QStringLiteral("1 ms"));
    otherNoUdp.udpSupported = false;
    const GroupPlan udpPlan = buildGroupPlan(
        {otherNoUdp, currentNoUdp, node(QStringLiteral("peer"), QStringLiteral("9 ms"))},
        {}, {}, QStringLiteral("current"));
    QCOMPARE(udpPlan.nodes.size(), 2);
    QVERIFY(planContains(udpPlan, QStringLiteral("current")));
    QVERIFY(!planContains(udpPlan, QStringLiteral("other")));
}

void GroupPlanTests::mihomoGroupAvoidsReservedDirectRejectNames()
{
    const Config config;
    const GroupPlan plan = planOf(
        {node(QStringLiteral("DIRECT")),
         node(QStringLiteral("REJECT")),
         node(QStringLiteral("peer"))});

    const QJsonObject root = rootFor(CoreType::Mihomo, config, plan.nodes.constFirst(), plan);
    const QJsonArray proxies = root.value(QStringLiteral("proxies")).toArray();
    QCOMPARE(proxies.size(), 3);
    // No member proxy may shadow mihomo's built-in policies.
    QVERIFY(findByKey(proxies, QStringLiteral("name"), QStringLiteral("DIRECT")).isEmpty());
    QVERIFY(findByKey(proxies, QStringLiteral("name"), QStringLiteral("REJECT")).isEmpty());
    QVERIFY(!findByKey(proxies, QStringLiteral("name"), QStringLiteral("DIRECT-2")).isEmpty());
    QVERIFY(!findByKey(proxies, QStringLiteral("name"), QStringLiteral("REJECT-2")).isEmpty());
    const QJsonObject group = findByKey(root.value(QStringLiteral("proxy-groups")).toArray(),
        QStringLiteral("type"), QStringLiteral("url-test"));
    QCOMPARE(stringValues(group.value(QStringLiteral("proxies")).toArray()),
        QStringList({QStringLiteral("DIRECT-2"),
                     QStringLiteral("REJECT-2"),
                     QStringLiteral("peer")}));

    // A group named after a built-in resolves to the default name.
    GroupPlan reservedName = plan;
    reservedName.groupName = QStringLiteral("DIRECT");
    QCOMPARE(reservedName.resolvedGroupName(), QStringLiteral("proxy"));
}

void GroupPlanTests::writerReportsRenderedGroupAndEndpointOutcome()
{
    const Config config = configForCore(CoreType::SingBox);
    const VmessItem server = node(QStringLiteral("a"));
    const GroupPlan plan = planOf({server, node(QStringLiteral("b"))});

    ClientConfigWriter writer;
    writer.setExistingCoreTypes({CoreType::SingBox});
    const ClientConfigWriter::GeneratedConfigSet generated =
        writer.generateClientConfigs(config, server, plan, testEndpoint());
    QVERIFY(generated.outcome.groupRendered);
    QVERIFY(generated.outcome.controlEndpointRendered);
    const QJsonObject clashApi = generated.primary.root
                                     .value(QStringLiteral("experimental")).toObject()
                                     .value(QStringLiteral("clash_api")).toObject();
    QCOMPARE(clashApi.value(QStringLiteral("external_controller")).toString(),
        QStringLiteral("127.0.0.1:19090"));

    // Fixed mode: the endpoint is still embedded -- the connections
    // panel polls it whether or not the traffic readout is on.
    const ClientConfigWriter::GeneratedConfigSet fixed =
        writer.generateClientConfigs(config, server, std::nullopt, testEndpoint());
    QVERIFY(!fixed.outcome.groupRendered);
    QVERIFY(fixed.outcome.controlEndpointRendered);
    QVERIFY(fixed.primary.root.value(QStringLiteral("experimental")).toObject()
                .contains(QStringLiteral("clash_api")));
}

void GroupPlanTests::writerFallbackReportsNoGroupAndStripsEndpointUnlessRealtime()
{
    Config config = configForCore(CoreType::Mihomo);
    const VmessItem server = node(QStringLiteral("fixed"));
    // TUIC members are unusable on mihomo: the plan falls back to the
    // fixed node even though it was valid when handed in.
    VmessItem tuicA = node(QStringLiteral("tuic-a"));
    tuicA.configType = ConfigType::TUIC;
    VmessItem tuicB = node(QStringLiteral("tuic-b"));
    tuicB.configType = ConfigType::TUIC;
    const GroupPlan plan = planOf({tuicA, tuicB});

    ClientConfigWriter writer;
    writer.setExistingCoreTypes({CoreType::Mihomo});
    const ClientConfigWriter::GeneratedConfigSet fallback =
        writer.generateClientConfigs(config, server, plan, testEndpoint());
    QVERIFY(!fallback.outcome.groupRendered);
    // The endpoint stays embedded for the connections panel even when
    // the group fell back to the fixed node.
    QVERIFY(fallback.outcome.controlEndpointRendered);
    QVERIFY(fallback.primary.root.contains(QStringLiteral("external-controller")));
    QCOMPARE(fallback.primary.root.value(QStringLiteral("proxies")).toArray().size(), 1);

    // With realtime traffic on, the fixed-mode endpoint is embedded for
    // traffic polling -- but the group still did not render.
    config.ui().showRealtimeTraffic = true;
    const ClientConfigWriter::GeneratedConfigSet realtime =
        writer.generateClientConfigs(config, server, plan, testEndpoint());
    QVERIFY(!realtime.outcome.groupRendered);
    QVERIFY(realtime.outcome.controlEndpointRendered);
    QCOMPARE(realtime.primary.root.value(QStringLiteral("external-controller")).toString(),
        QStringLiteral("127.0.0.1:19090"));
}

void GroupPlanTests::writerXrayGroupRendersWithoutEndpointAndCustomRendersNeither()
{
    const Config config = configForCore(CoreType::Xray);
    const VmessItem server = node(QStringLiteral("a"));
    const GroupPlan plan = planOf({server, node(QStringLiteral("b"))});

    ClientConfigWriter writer;
    writer.setExistingCoreTypes({CoreType::Xray});
    const ClientConfigWriter::GeneratedConfigSet generated =
        writer.generateClientConfigs(config, server, plan, testEndpoint());
    QVERIFY(generated.outcome.groupRendered);
    QVERIFY(!generated.outcome.controlEndpointRendered);
    QVERIFY(!generated.primary.root.contains(QStringLiteral("external-controller")));
    QVERIFY(!generated.primary.root.value(QStringLiteral("experimental")).toObject()
                 .contains(QStringLiteral("clash_api")));

    // A Custom config is copied verbatim: plan and endpoint both ignored,
    // and the outcome says so.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString customPath = directory.filePath(QStringLiteral("custom.json"));
    QFile customFile(customPath);
    QVERIFY(customFile.open(QIODevice::WriteOnly));
    customFile.write("{\"outbounds\":[]}");
    customFile.close();
    VmessItem custom = node(QStringLiteral("custom"));
    custom.configType = ConfigType::Custom;
    custom.address = customPath;
    ClientConfigWriter::RenderOutcome outcome;
    outcome.groupRendered = true;
    outcome.controlEndpointRendered = true;
    const OperationResult written = writer.writeClientConfig(
        config, custom, directory.filePath(QStringLiteral("runtime.json")),
        plan, testEndpoint(), &outcome);
    QVERIFY2(written.success, qPrintable(written.message));
    QVERIFY(!outcome.groupRendered);
    QVERIFY(!outcome.controlEndpointRendered);
}

QTEST_MAIN(GroupPlanTests)
#include "GroupPlanTests.moc"
