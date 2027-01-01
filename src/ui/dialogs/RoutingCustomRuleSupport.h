#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include "domain/models/RoutingRule.h"

// The routing page edits custom rules as three plain-text lists -- Always
// Proxy / Always Direct / Always Block -- one entry per line: a bare
// domain, an IP or CIDR, or a geosite:/geoip:/process: prefixed value.
// This layer converts between those lines and the stored RoutingRule list.
//
// A stored rule the lists cannot express (port/protocol/network/inbound
// conditions, a disabled rule, a rule combining kinds, an unknown outbound)
// is preserved verbatim with its original position, because route rules
// are evaluated in order and re-emitting it elsewhere would change which
// rule wins.
namespace RoutingCustomRuleSupport {

struct PreservedRule {
    int originalIndex = 0;
    RoutingRule rule;
};

struct PartitionedRules {
    // Lines per outbound tag ("proxy" / "direct" / "block").
    QMap<QString, QStringList> linesByAction;
    QList<PreservedRule> preservedRules;
};

QStringList actionOrder();
PartitionedRules partitionEditableRules(const QList<RoutingRule>& rules);
QList<RoutingRule> collectRules(
    const QList<PreservedRule>& preservedRules,
    const QMap<QString, QStringList>& linesByAction);

} // namespace RoutingCustomRuleSupport
