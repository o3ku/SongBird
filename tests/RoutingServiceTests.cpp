#include <QtTest>

#include "domain/models/Config.h"
#include "persistence/IConfigRepository.h"
#include "domain/models/RoutingProfiles.h"
#include "services/RoutingService.h"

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

RoutingItem makeItem(const QString& remarks, const QList<RoutingRule>& rules = {})
{
    RoutingItem item;
    item.remarks = remarks;
    item.enabled = true;
    item.locked = false;
    item.rules = rules;
    return item;
}

RoutingRule makeRule(const QString& outboundTag,
    const QStringList& domain = {},
    const QStringList& ip = {},
    const QStringList& process = {})
{
    RoutingRule rule;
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
    void saveRoutingTrimsRemarksAndRemovesEmptyRules();
    void saveRoutingDeduplicatesValues();
    void saveRoutingRemovesUnmeaningfulRules();
    void saveRoutingLocksSelectedIndex();
    void saveRoutingClampsInvalidSelectedIndex();
    void saveRoutingReturnsFailWhenRepositorySaveFails();
    void setRoutingModeBasicUnlocksAllItems();
    void setRoutingModeAdvancedLocksSelectedIndex();
    void setRoutingModeAdvancedClampsNegativeIndex();
    void selectRoutingLocksOnlySelectedIndex();
    void selectRoutingFailsWithNoItems();
    void normalizeValuesRemovesEmptyAndDuplicates();
    void isMeaningfulRuleRejectsEmptyRule();
    void isMeaningfulRuleAcceptsRuleWithOnlyOutboundTag();
    void legacyBuiltinModesMigrateToRule();
    void builtinModesAreRuleGlobalDirect();
};

void RoutingServiceTests::saveRoutingTrimsRemarksAndRemovesEmptyRules()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("  proxy  ")));
    items[0].rules.append(makeRule(QStringLiteral("proxy"), {QStringLiteral("  google.com  ")}));
    items[0].rules.append(RoutingRule{});

    const OperationResult result = service.saveRouting(config, items, true, 0);
    QVERIFY(result.success);
    QCOMPARE(mock.config_.collection().customRoutingItems[0].remarks, QStringLiteral("proxy"));
    QCOMPARE(mock.config_.collection().customRoutingItems[0].rules.size(), 1);
    QCOMPARE(mock.config_.collection().customRoutingItems[0].rules[0].domain, QStringList{QStringLiteral("google.com")});
}

void RoutingServiceTests::saveRoutingDeduplicatesValues()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("test")));
    items[0].rules.append(makeRule(QStringLiteral("direct"),
        {QStringLiteral("a.com"), QStringLiteral("a.com"), QStringLiteral("b.com")}));

    const OperationResult result = service.saveRouting(config, items, true, 0);
    QVERIFY(result.success);
    const QStringList expected = {QStringLiteral("a.com"), QStringLiteral("b.com")};
    QCOMPARE(mock.config_.collection().customRoutingItems[0].rules[0].domain, expected);
}

void RoutingServiceTests::saveRoutingRemovesUnmeaningfulRules()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("test")));
    RoutingRule emptyRule;
    emptyRule.type = QStringLiteral("  ");
    items[0].rules.append(emptyRule);

    const OperationResult result = service.saveRouting(config, items, true, 0);
    QVERIFY(result.success);
    QVERIFY(mock.config_.collection().customRoutingItems[0].rules.isEmpty());
}

void RoutingServiceTests::saveRoutingLocksSelectedIndex()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("A")));
    items.append(makeItem(QStringLiteral("B")));
    items.append(makeItem(QStringLiteral("C")));

    const OperationResult result = service.saveRouting(config, items, true, 1);
    QVERIFY(result.success);
    QCOMPARE(mock.config_.collection().customRoutingItems[0].locked, false);
    QCOMPARE(mock.config_.collection().customRoutingItems[1].locked, false);
    QCOMPARE(mock.config_.collection().customRoutingItems[2].locked, false);
    QCOMPARE(mock.config_.collection().routingModeId, QStringLiteral("custom:2"));
}

void RoutingServiceTests::saveRoutingClampsInvalidSelectedIndex()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("A")));
    items.append(makeItem(QStringLiteral("B")));

    const OperationResult result = service.saveRouting(config, items, true, 99);
    QVERIFY(result.success);
    QCOMPARE(mock.config_.collection().customRoutingItems[0].locked, false);
    QCOMPARE(mock.config_.collection().customRoutingItems[1].locked, false);
    QCOMPARE(mock.config_.collection().routingModeId, QStringLiteral("custom:1"));
}

void RoutingServiceTests::saveRoutingReturnsFailWhenRepositorySaveFails()
{
    MockConfigRepository mock;
    mock.saveSucceeds_ = false;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("A")));

    const OperationResult result = service.saveRouting(config, items, true, 0);
    QVERIFY(!result.success);
}

void RoutingServiceTests::setRoutingModeBasicUnlocksAllItems()
{
    MockConfigRepository mock;
    mock.config_.collection().customRoutingItems = {makeItem(QStringLiteral("A")), makeItem(QStringLiteral("B"))};
    mock.config_.collection().customRoutingItems[0].locked = true;
    RoutingService service(mock);

    Config config = mock.config_;
    const OperationResult result = service.setRoutingMode(config, QStringLiteral("builtin:rule"));
    QVERIFY(result.success);
    QVERIFY(!config.collection().customRoutingItems[0].locked);
    QVERIFY(!config.collection().customRoutingItems[1].locked);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
}

void RoutingServiceTests::setRoutingModeAdvancedLocksSelectedIndex()
{
    MockConfigRepository mock;
    mock.config_.collection().customRoutingItems = {makeItem(QStringLiteral("A")), makeItem(QStringLiteral("B"))};
    RoutingService service(mock);

    Config config = mock.config_;
    const OperationResult result = service.setRoutingMode(config, QStringLiteral("builtin:direct"));
    QVERIFY(result.success);
    QVERIFY(!config.collection().customRoutingItems[0].locked);
    QVERIFY(!config.collection().customRoutingItems[1].locked);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:direct"));
}

void RoutingServiceTests::setRoutingModeAdvancedClampsNegativeIndex()
{
    MockConfigRepository mock;
    mock.config_.collection().customRoutingItems = {makeItem(QStringLiteral("A"))};
    RoutingService service(mock);

    Config config = mock.config_;
    const OperationResult result = service.setRoutingMode(config, QStringLiteral("builtin:rule"));
    QVERIFY(result.success);
    QVERIFY(!config.collection().customRoutingItems[0].locked);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
}

void RoutingServiceTests::selectRoutingLocksOnlySelectedIndex()
{
    MockConfigRepository mock;
    mock.config_.collection().customRoutingItems = {makeItem(QStringLiteral("A")), makeItem(QStringLiteral("B")), makeItem(QStringLiteral("C"))};
    mock.config_.collection().customRoutingItems[0].locked = true;
    RoutingService service(mock);

    Config config = mock.config_;
    const OperationResult result = service.selectRouting(config, QStringLiteral("custom:3"));
    QVERIFY(result.success);
    QVERIFY(!config.collection().customRoutingItems[0].locked);
    QVERIFY(!config.collection().customRoutingItems[1].locked);
    QVERIFY(!config.collection().customRoutingItems[2].locked);
    QCOMPARE(config.collection().routingModeId, QStringLiteral("custom:3"));
}

void RoutingServiceTests::selectRoutingFailsWithNoItems()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    const OperationResult result = service.selectRouting(config, QStringLiteral("missing"));
    QVERIFY(!result.success);
}

void RoutingServiceTests::normalizeValuesRemovesEmptyAndDuplicates()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("test")));
    items[0].rules.append(makeRule(QStringLiteral("tag"),
        {QStringLiteral(""), QStringLiteral("  "), QStringLiteral("a.com"), QStringLiteral("a.com")}));

    service.saveRouting(config, items, true, 0);
    QCOMPARE(mock.config_.collection().customRoutingItems[0].rules[0].domain, QStringList{QStringLiteral("a.com")});
}

void RoutingServiceTests::isMeaningfulRuleRejectsEmptyRule()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("test")));
    RoutingRule rule;
    rule.enabled = true;
    items[0].rules.append(rule);

    service.saveRouting(config, items, true, 0);
    QVERIFY(mock.config_.collection().customRoutingItems[0].rules.isEmpty());
}

void RoutingServiceTests::isMeaningfulRuleAcceptsRuleWithOnlyOutboundTag()
{
    MockConfigRepository mock;
    RoutingService service(mock);

    Config config;
    QList<RoutingItem> items;
    items.append(makeItem(QStringLiteral("test")));
    RoutingRule rule;
    rule.outboundTag = QStringLiteral("direct");
    rule.enabled = true;
    items[0].rules.append(rule);

    service.saveRouting(config, items, true, 0);
    QCOMPARE(mock.config_.collection().customRoutingItems[0].rules.size(), 1);
}

void RoutingServiceTests::legacyBuiltinModesMigrateToRule()
{
    for (const QString& legacy : {QStringLiteral("builtin:whitelist"), QStringLiteral("builtin:blacklist")}) {
        Config config;
        config.collection().routingModeId = legacy;
        RoutingProfiles::normalizeRoutingConfig(config.collection());
        QCOMPARE(config.collection().routingModeId, QStringLiteral("builtin:rule"));
    }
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

QTEST_MAIN(RoutingServiceTests)
#include "RoutingServiceTests.moc"
