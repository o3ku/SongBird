#pragma once

#include <QJsonArray>
#include <QMap>
#include <QSet>
#include <QStringList>

#include "domain/models/Config.h"
#include "domain/models/RoutingItem.h"

namespace SingBoxDnsRuleConfig {

void appendModeRules(
    QJsonArray& rules,
    const QStringList& predefinedHostDomains,
    bool hasRemoteDnsServer,
    bool hasDirectDnsServer);
void appendHostRules(QJsonArray& rules, const QMap<QString, QStringList>& hostsMap);
void appendBlockBindingRule(QJsonArray& rules);
void appendGlobalFakeIpRule(QJsonArray& rules);
// `availableServerTags` is the set of DNS server tags the generated config
// actually carries. A routing rule may only name one of them: direct_dns and
// remote_dns exist only when the user left those settings non-empty, and a
// rule naming a server that was never emitted is a config the core rejects.
void appendRoutingRules(
    QJsonArray& rules,
    const Config& config,
    const RoutingItem* selectedRouting,
    const QSet<QString>& availableServerTags);
void appendScopedFakeIpFallbackRule(QJsonArray& rules);

} // namespace SingBoxDnsRuleConfig
