#include "ui/dialogs/RoutingCustomRuleSupport.h"

#include <QHostAddress>

namespace {

bool containsNonEmptyValue(const QStringList& values)
{
    for (const QString& value : values) {
        if (!value.trimmed().isEmpty()) {
            return true;
        }
    }
    return false;
}

// The lists hold one kind per line, so a rule combining kinds (domain AND
// process) cannot round-trip: splitting it would widen what gets routed.
// Such rules, and any rule carrying a condition the lists have no syntax
// for, are preserved verbatim.
bool isEditableCustomRoutingRule(const RoutingRule& rule)
{
    if (!rule.enabled) {
        return false;
    }
    const QString type = rule.type.trimmed();
    if (!type.isEmpty() && type.compare(QStringLiteral("field"), Qt::CaseInsensitive) != 0) {
        return false;
    }
    if (!RoutingCustomRuleSupport::actionOrder().contains(rule.outboundTag.trimmed())) {
        return false;
    }
    if (!rule.protocol.isEmpty() || !rule.port.trimmed().isEmpty()
        || !rule.network.trimmed().isEmpty() || containsNonEmptyValue(rule.inboundTag)) {
        return false;
    }
    int kinds = 0;
    if (containsNonEmptyValue(rule.domain)) {
        ++kinds;
    }
    if (containsNonEmptyValue(rule.ip)) {
        ++kinds;
    }
    if (containsNonEmptyValue(rule.process)) {
        ++kinds;
    }
    return kinds == 1;
}

void appendUnique(QStringList& target, const QString& value)
{
    const QString trimmed = value.trimmed();
    if (!trimmed.isEmpty() && !target.contains(trimmed)) {
        target.append(trimmed);
    }
}

RoutingRule makeRule(const QString& action)
{
    RoutingRule rule;
    rule.type = QStringLiteral("field");
    rule.enabled = true;
    rule.outboundTag = action;
    return rule;
}

bool looksLikeIp(const QString& value)
{
    QString address = value;
    const int slash = address.indexOf(QChar('/'));
    if (slash >= 0) {
        bool ok = false;
        const int prefix = address.mid(slash + 1).toInt(&ok);
        if (!ok || prefix < 0 || prefix > 128) {
            return false;
        }
        address = address.left(slash);
    }
    return !QHostAddress(address).isNull();
}

} // namespace

QStringList RoutingCustomRuleSupport::actionOrder()
{
    return {
        QStringLiteral("proxy"),
        QStringLiteral("direct"),
        QStringLiteral("block")};
}

RoutingCustomRuleSupport::PartitionedRules RoutingCustomRuleSupport::partitionEditableRules(
    const QList<RoutingRule>& rules)
{
    PartitionedRules partitioned;
    for (int index = 0; index < rules.size(); ++index) {
        const RoutingRule& rule = rules.at(index);
        if (!isEditableCustomRoutingRule(rule)) {
            partitioned.preservedRules.append({index, rule});
            continue;
        }
        QStringList& lines = partitioned.linesByAction[rule.outboundTag.trimmed()];
        for (const QString& value : rule.domain) {
            appendUnique(lines, value);
        }
        for (const QString& value : rule.ip) {
            appendUnique(lines, value);
        }
        for (const QString& value : rule.process) {
            const QString trimmed = value.trimmed();
            if (!trimmed.isEmpty()) {
                appendUnique(lines, QStringLiteral("process:") + trimmed);
            }
        }
    }
    return partitioned;
}

QList<RoutingRule> RoutingCustomRuleSupport::collectRules(
    const QList<PreservedRule>& preservedRules,
    const QMap<QString, QStringList>& linesByAction)
{
    QList<RoutingRule> editable;
    for (const QString& action : actionOrder()) {
        QStringList domains;
        QStringList ips;
        QStringList processes;
        for (const QString& rawLine : linesByAction.value(action)) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty() || line.startsWith(QChar('#'))) {
                continue;
            }
            if (line.startsWith(QStringLiteral("process:"), Qt::CaseInsensitive)) {
                appendUnique(processes, line.mid(8));
            } else if (line.startsWith(QStringLiteral("geoip:"), Qt::CaseInsensitive)
                || looksLikeIp(line)) {
                appendUnique(ips, line);
            } else {
                // Bare domains and geosite: values both belong to the
                // domain list; the generators already speak geosite:.
                appendUnique(domains, line);
            }
        }
        if (!domains.isEmpty()) {
            RoutingRule rule = makeRule(action);
            rule.domain = domains;
            editable.append(rule);
        }
        if (!ips.isEmpty()) {
            RoutingRule rule = makeRule(action);
            rule.ip = ips;
            editable.append(rule);
        }
        if (!processes.isEmpty()) {
            RoutingRule rule = makeRule(action);
            rule.process = processes;
            editable.append(rule);
        }
    }

    // Preserved rules go back at their original positions; editable rules
    // fill the remaining slots in action order.
    QList<RoutingRule> rules;
    rules.reserve(preservedRules.size() + editable.size());
    int editableIndex = 0;
    int preservedIndex = 0;
    const int total = preservedRules.size() + editable.size();
    for (int index = 0; index < total; ++index) {
        if (preservedIndex < preservedRules.size()
            && preservedRules.at(preservedIndex).originalIndex == index) {
            rules.append(preservedRules.at(preservedIndex).rule);
            ++preservedIndex;
        } else if (editableIndex < editable.size()) {
            rules.append(editable.at(editableIndex));
            ++editableIndex;
        } else if (preservedIndex < preservedRules.size()) {
            rules.append(preservedRules.at(preservedIndex).rule);
            ++preservedIndex;
        }
    }
    return rules;
}
