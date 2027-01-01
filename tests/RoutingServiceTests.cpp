#include <QtTest>

#include "domain/models/Config.h"
#include "domain/models/RoutingProfiles.h"
#include "persistence/IConfigRepository.h"
#include "services/RoutingService.h"
#include "ui/dialogs/RoutingCustomRuleSupport.h"

namespace {

class MockConfigRepository : public IConfigRepository {
public:
    Config load() override { return config_; }
    bool save(const Config& config) override
    {
        config_ = config;
        return saveSucceeds_;
    }
    QString lastLoadError() const override { return lastLoadError_; }
    QString lastSaveError() const override { return {}; }

    Config config_;
    bool saveSucceeds_ = true;
    QString lastLoadError_;
};

RoutingRule makeRule(const QString& outboundTag,
    const QStringList& domain = {},
    const QStringList& ip = {},
    const QStringList& process = {})
{
    RoutingRule rule;
    rule.type = QStringLiteral("field");
    rule.outboundTag = outboundTag;
    rule.domain = domain;
    rule.ip = ip;
    rule.process = process;
    rule.enabled = true;
    return rule;
}

} // namespace

class RoutingServiceTests : public QObject {
    Q_OBJECT

private slots:
    void setRoutingModeSwitchesAndSaves();
    void setRoutingModeRejectsUnknownAndEmpty();
    void setRoutingModeReportsSaveFailure();
    void legacyBuiltinModesMigrateToRule();
    void customModeFallsBackToRuleAndReports();
    void builtinModesAreRuleGlobalDirect();
    void customRuleLinesRoundTripMixedKinds();
    void customRulePreservedRulesKeepPosition();
};

void RoutingServiceTests::setRoutingModeSwitchesAndSaves()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    const OperationResult result = service.setRoutingMode(config, QStringLiteral("builtin:global"));
    QVERIFY(result.success);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:global"));
    QCOMPARE(mock.config_.collection().routingModeId, QStringLiteral("builtin:global"));

    const OperationResult direct = service.selectRouting(config, QStringLiteral("builtin:direct"));
    QVERIFY(direct.success);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:direct"));
}

void RoutingServiceTests::setRoutingModeRejectsUnknownAndEmpty()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QVERIFY(!service.setRoutingMode(config, QStringLiteral("missing")).success);
    QVERIFY(!service.setRoutingMode(config, QString()).success);
    QVERIFY(!service.setRoutingMode(config, QStringLiteral("custom:1")).success);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
}

void RoutingServiceTests::setRoutingModeReportsSaveFailure()
{
    MockConfigRepository mock;
    mock.saveSucceeds_ = false;
    RoutingService service(mock);

    Config config;
    QVERIFY(!service.setRoutingMode(config, QStringLiteral("builtin:global")).success);
}

void RoutingServiceTests::legacyBuiltinModesMigrateToRule()
{
    for (const QString& legacy : {QStringLiteral("builtin:whitelist"), QStringLiteral("builtin:blacklist")}) {
        Config config;
        config.collection().routingModeId = legacy;
        QVERIFY(!RoutingProfiles::normalizeRoutingConfig(config.collection()));
        QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
    }
}

void RoutingServiceTests::customModeFallsBackToRuleAndReports()
{
    Config config;
    config.collection().routingModeId = QStringLiteral("custom:my-profile");
    QVERIFY(RoutingProfiles::normalizeRoutingConfig(config.collection()));
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));

    // Unknown ids fall back too, but only the custom removal is reported.
    config.collection().routingModeId = QStringLiteral("nonsense");
    QVERIFY(!RoutingProfiles::normalizeRoutingConfig(config.collection()));
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
}

void RoutingServiceTests::builtinModesAreRuleGlobalDirect()
{
    const QList<RoutingItem> items = RoutingProfiles::builtinRoutingItems();
    QCOMPARE(items.size(), 3);
    QCOMPARE(items.at(0).id, QStringLiteral("builtin:rule"));
    QCOMPARE(items.at(1).id, QStringLiteral("builtin:global"));
    QCOMPARE(items.at(2).id, QStringLiteral("builtin:direct"));
    // Rule keeps the ad block first and ends in the proxy catch-all; Direct
    // is a single direct catch-all so DNS final follows it.
    QCOMPARE(items.at(0).rules.first().outboundTag, QStringLiteral("block"));
    QCOMPARE(items.at(0).rules.last().outboundTag, QStringLiteral("proxy"));
    QCOMPARE(items.at(2).rules.size(), 1);
    QCOMPARE(items.at(2).rules.first().outboundTag, QStringLiteral("direct"));
}

void RoutingServiceTests::customRuleLinesRoundTripMixedKinds()
{
    const QList<RoutingRule> rules = {
        makeRule(QStringLiteral("proxy"),
            {QStringLiteral("example.com"), QStringLiteral("geosite:openai")}),
        makeRule(QStringLiteral("proxy"), {}, {QStringLiteral("203.0.113.0/24")}),
        makeRule(QStringLiteral("direct"), {}, {}, {QStringLiteral("Telegram.exe")}),
        makeRule(QStringLiteral("block"), {QStringLiteral("ads.example.com")}),
    };

    const auto partitioned = RoutingCustomRuleSupport::partitionEditableRules(rules);
    QVERIFY(partitioned.preservedRules.isEmpty());
    QCOMPARE(partitioned.linesByAction.value(QStringLiteral("proxy")),
        QStringList({QStringLiteral("example.com"), QStringLiteral("geosite:openai"),
            QStringLiteral("203.0.113.0/24")}));
    QCOMPARE(partitioned.linesByAction.value(QStringLiteral("direct")),
        QStringList({QStringLiteral("process:Telegram.exe")}));
    QCOMPARE(partitioned.linesByAction.value(QStringLiteral("block")),
        QStringList({QStringLiteral("ads.example.com")}));

    // Editing the lines: a bare IP and a geoip: line join the ip rule, a
    // comment and a blank line are ignored, duplicates collapse.
    QMap<QString, QStringList> lines = partitioned.linesByAction;
    lines[QStringLiteral("direct")] = QStringList{
        QStringLiteral("intranet.local"),
        QStringLiteral("10.0.0.0/8"),
        QStringLiteral("geoip:cn"),
        QStringLiteral("# comment"),
        QString(),
        QStringLiteral("intranet.local"),
        QStringLiteral("process:Telegram.exe"),
    };
    const QList<RoutingRule> collected =
        RoutingCustomRuleSupport::collectRules(partitioned.preservedRules, lines);
    QCOMPARE(collected.size(), 6);
    // Action order proxy, direct, block; within an action domain, ip, process.
    QCOMPARE(collected.at(0).domain,
        QStringList({QStringLiteral("example.com"), QStringLiteral("geosite:openai")}));
    QCOMPARE(collected.at(1).ip, QStringList({QStringLiteral("203.0.113.0/24")}));
    QCOMPARE(collected.at(2).domain, QStringList({QStringLiteral("intranet.local")}));
    QCOMPARE(collected.at(3).ip,
        QStringList({QStringLiteral("10.0.0.0/8"), QStringLiteral("geoip:cn")}));
    QCOMPARE(collected.at(4).process, QStringList({QStringLiteral("Telegram.exe")}));
    QCOMPARE(collected.at(5).outboundTag, QStringLiteral("block"));
}

void RoutingServiceTests::customRulePreservedRulesKeepPosition()
{
    RoutingRule portRule = makeRule(QStringLiteral("direct"));
    portRule.port = QStringLiteral("8000-9000");
    RoutingRule combined = makeRule(QStringLiteral("proxy"),
        {QStringLiteral("example.com")}, {}, {QStringLiteral("Telegram.exe")});
    const QList<RoutingRule> rules = {
        makeRule(QStringLiteral("proxy"), {QStringLiteral("a.example.com")}),
        portRule,
        combined,
        makeRule(QStringLiteral("block"), {QStringLiteral("ads.example.com")}),
    };

    const auto partitioned = RoutingCustomRuleSupport::partitionEditableRules(rules);
    // The port rule and the domain+process rule cannot be expressed as
    // lines; both are preserved verbatim at their original positions.
    QCOMPARE(partitioned.preservedRules.size(), 2);
    QCOMPARE(partitioned.preservedRules.at(0).originalIndex, 1);
    QCOMPARE(partitioned.preservedRules.at(1).originalIndex, 2);

    const QList<RoutingRule> collected = RoutingCustomRuleSupport::collectRules(
        partitioned.preservedRules, partitioned.linesByAction);
    QCOMPARE(collected.size(), 4);
    QCOMPARE(collected.at(0).domain, QStringList({QStringLiteral("a.example.com")}));
    QCOMPARE(collected.at(1).port, QStringLiteral("8000-9000"));
    QCOMPARE(collected.at(2).domain, QStringList({QStringLiteral("example.com")}));
    QCOMPARE(collected.at(2).process, QStringList({QStringLiteral("Telegram.exe")}));
    QCOMPARE(collected.at(3).outboundTag, QStringLiteral("block"));
}

QTEST_MAIN(RoutingServiceTests)
#include "RoutingServiceTests.moc"
