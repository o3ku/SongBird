#include "domain/models/RoutingProfiles.h"

#include <QCoreApplication>

#include <utility>

namespace {

const QString kBuiltinRoutingRuleId = QStringLiteral("builtin:rule");
const QString kBuiltinRoutingGlobalId = QStringLiteral("builtin:global");
const QString kBuiltinRoutingDirectId = QStringLiteral("builtin:direct");
// Pre-2.14 builtin ids, migrated in normalizeRoutingConfig(): the old
// "Bypass CN" whitelist is the direct ancestor of Rule, and Blacklist users
// still need a proxying mode, so both land on Rule rather than Direct.
const QString kLegacyRoutingWhitelistId = QStringLiteral("builtin:whitelist");
const QString kLegacyRoutingBlacklistId = QStringLiteral("builtin:blacklist");

RoutingRule createRoutingRule(
    QString outboundTag,
    QStringList domain = {},
    QStringList ip = {},
    QStringList protocol = {},
    QString port = {})
{
    RoutingRule rule;
    rule.type = QStringLiteral("field");
    rule.port = std::move(port);
    rule.outboundTag = std::move(outboundTag);
    rule.ip = std::move(ip);
    rule.domain = std::move(domain);
    rule.protocol = std::move(protocol);
    rule.enabled = true;
    return rule;
}

RoutingItem createBuiltinRoutingItem(QString id, const char* sourceName, QList<RoutingRule> rules)
{
    RoutingItem item;
    item.id = std::move(id);
    item.remarks = QCoreApplication::translate("RoutingProfiles", sourceName);
    item.rules = std::move(rules);
    item.enabled = true;
    item.locked = false;
    item.builtin = true;
    return item;
}

} // namespace

QString RoutingProfiles::defaultRoutingModeId()
{
    return kBuiltinRoutingRuleId;
}

QList<RoutingItem> RoutingProfiles::builtinRoutingItems()
{
    // The three modes every proxy client offers: Rule (smart split), Global,
    // Direct. Anything finer is a custom routing item. Every geosite category
    // named here must exist in SagerNet/sing-geosite's rule-set branch: the
    // offline bundle derives its .srs list from this file and fails the
    // release on a missing tag (see SingBoxRuleSetAvailability.h).
    QList<RoutingItem> items;
    items.reserve(3);

    items.append(createBuiltinRoutingItem(
        kBuiltinRoutingRuleId,
        QT_TRANSLATE_NOOP("RoutingProfiles", "Rule"),
        QList<RoutingRule>{
            createRoutingRule(
                QStringLiteral("block"),
                QStringList{QStringLiteral("geosite:category-ads-all")}),
            createRoutingRule(
                QStringLiteral("direct"),
                {},
                QStringList{QStringLiteral("geoip:private")}),
            // Services that refuse or degrade on the wrong exit go through
            // the node explicitly, ahead of the cn direct rules below.
            createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{
                    QStringLiteral("geosite:openai"),
                    QStringLiteral("geosite:anthropic"),
                    QStringLiteral("geosite:google-gemini"),
                    QStringLiteral("geosite:category-ai-!cn"),
                    QStringLiteral("geosite:youtube"),
                    QStringLiteral("geosite:netflix"),
                    QStringLiteral("geosite:disney"),
                    QStringLiteral("geosite:tiktok"),
                    QStringLiteral("geosite:telegram"),
                    QStringLiteral("geosite:google")}),
            // GitHub sits inside geosite:microsoft, whose group goes direct
            // below; GitHub itself is not reachable direct from CN.
            createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{QStringLiteral("geosite:github")}),
            // Apple and Microsoft run CN CDNs: direct is faster and avoids
            // proxy-exit risk checks.
            createRoutingRule(
                QStringLiteral("direct"),
                QStringList{
                    QStringLiteral("geosite:apple"),
                    QStringLiteral("geosite:microsoft")}),
            createRoutingRule(
                QStringLiteral("proxy"),
                QStringList{QStringLiteral("geosite:geolocation-!cn")}),
            createRoutingRule(
                QStringLiteral("direct"),
                QStringList{QStringLiteral("geosite:cn")}),
            createRoutingRule(
                QStringLiteral("direct"),
                {},
                QStringList{QStringLiteral("geoip:cn")}),
            createRoutingRule(
                QStringLiteral("proxy"),
                {},
                {},
                {},
                QStringLiteral("0-65535"))}));

    items.append(createBuiltinRoutingItem(
        kBuiltinRoutingGlobalId,
        QT_TRANSLATE_NOOP("RoutingProfiles", "Global"),
        QList<RoutingRule>{
            createRoutingRule(
                QStringLiteral("proxy"),
                {},
                {},
                {},
                QStringLiteral("0-65535"))}));

    items.append(createBuiltinRoutingItem(
        kBuiltinRoutingDirectId,
        QT_TRANSLATE_NOOP("RoutingProfiles", "Direct"),
        QList<RoutingRule>{
            createRoutingRule(
                QStringLiteral("direct"),
                {},
                {},
                {},
                QStringLiteral("0-65535"))}));

    return items;
}

QList<RoutingItem> RoutingProfiles::routingItems(const CollectionConfigState& config)
{
    QList<RoutingItem> items = builtinRoutingItems();

    const QString routingModeId = config.routingModeId.trimmed().isEmpty()
        ? defaultRoutingModeId()
        : config.routingModeId.trimmed();
    int selectedIndex = -1;
    for (int index = 0; index < items.size(); ++index) {
        RoutingItem& item = items[index];
        item.locked = item.id == routingModeId;
        if (item.locked) {
            selectedIndex = index;
        }
    }
    if (selectedIndex < 0 && !items.isEmpty()) {
        items[0].locked = true;
    }

    return items;
}

bool RoutingProfiles::normalizeRoutingConfig(CollectionConfigState& config)
{
    const QString routingModeId = config.routingModeId.trimmed();
    // Custom routing items were removed: there was never a creation UI, only
    // configs carried in from elsewhere. A config still selecting one falls
    // back to Rule, reported so the load path can warn.
    const bool customModeRemoved = routingModeId.startsWith(QStringLiteral("custom:"));
    if (customModeRemoved
        || routingModeId == kLegacyRoutingWhitelistId
        || routingModeId == kLegacyRoutingBlacklistId
        || routingModeId.isEmpty()) {
        config.routingModeId = kBuiltinRoutingRuleId;
        return customModeRemoved;
    }

    for (const RoutingItem& item : routingItems(config)) {
        if (item.id == config.routingModeId) {
            return false;
        }
    }
    config.routingModeId = defaultRoutingModeId();
    return false;
}

int RoutingProfiles::selectedRoutingIndex(const CollectionConfigState& config)
{
    const QList<RoutingItem> items = routingItems(config);
    for (int index = 0; index < items.size(); ++index) {
        if (items.at(index).id == config.routingModeId || items.at(index).locked) {
            return index;
        }
    }
    return items.isEmpty() ? -1 : 0;
}

std::optional<RoutingItem> RoutingProfiles::selectedRouting(const Config& config)
{
    const QList<RoutingItem> items = routingItems(config.collection());
    const int index = selectedRoutingIndex(config.collection());
    if (index < 0 || index >= items.size()) {
        return std::nullopt;
    }
    return items.at(index);
}
