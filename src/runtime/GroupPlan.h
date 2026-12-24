#pragma once

#include <algorithm>
#include <optional>

#include <QList>
#include <QSet>
#include <QString>

#include "common/UrlProbeLatency.h"
#include "domain/models/VmessItem.h"

// A coarse, core-agnostic plan for letting the core itself pick the fastest
// node in a group (sing-box urltest, mihomo url-test, xray balancer) instead
// of the app pinning one fixed node.
//
// The plan lives in runtime/ because that is the layer every consumer can
// see: backends/ may include runtime/, and appcore/ (ProxySession) and the
// composition root pass the plan down through ClientConfigWriter without
// including a backend header. It is a plain value: building one does no I/O
// and rendering one is each backend's job.
//
// The default group name is "proxy" on purpose. Every generated config
// already routes through an outbound/group literally named "proxy" (route
// final, DNS detour, MATCH rule, legacy outboundTag), so a group rendered
// under that name keeps all of those references valid without rewriting
// them. A caller may still name the group something else; the backends
// rewrite their own "proxy" references to the chosen name.
struct GroupPlan {
    // The node subset the core may choose between, best first. Fewer than
    // two nodes is not a group: renderers must fall back to the fixed node.
    QList<VmessItem> nodes;
    // Health-probe URL the core polls through each node.
    QString probeUrl;
    int intervalSeconds = 180;
    int toleranceMs = 50;
    QString groupName = QStringLiteral("proxy");

    bool isValid() const
    {
        return nodes.size() >= 2;
    }

    QString resolvedGroupName() const
    {
        const QString trimmed = groupName.trimmed();
        // DIRECT and REJECT are mihomo's built-in policies: a group rendered
        // under either name would shadow (or be shadowed by) the built-in,
        // and the control API would answer for the built-in instead of the
        // group. Fall back to the default name every config already routes
        // through.
        if (trimmed.isEmpty()
            || trimmed.compare(QStringLiteral("DIRECT"), Qt::CaseInsensitive) == 0
            || trimmed.compare(QStringLiteral("REJECT"), Qt::CaseInsensitive) == 0) {
            return QStringLiteral("proxy");
        }
        return trimmed;
    }

    QString resolvedProbeUrl() const
    {
        const QString trimmed = probeUrl.trimmed();
        return trimmed.isEmpty()
            ? QStringLiteral("https://www.gstatic.com/generate_204")
            : trimmed;
    }

    int resolvedIntervalSeconds() const
    {
        return intervalSeconds > 0 ? intervalSeconds : 180;
    }

    int resolvedToleranceMs() const
    {
        return toleranceMs >= 0 ? toleranceMs : 50;
    }
};

inline constexpr int kGroupPlanMaxNodes = 10;

// Builds a plan from the nodes of one group.
//
// Coarse filter only -- the core re-probes every node in the subset, so this
// just keeps the subset small and plausible:
//   * nodes that declare they cannot carry UDP (udpSupported == false) are
//     dropped, because a group pick must be able to carry the whole session;
//   * duplicate indexIds keep their first occurrence, because the indexId
//     becomes the outbound tag / proxy name and tags must be unique;
//   * nodes with a parseable speed-test result (VmessItem::testResult, via
//     UrlProbeLatency) come first, fastest first; untested nodes follow in
//     their original order and only fill the subset up to the cap;
//   * the subset is capped at kGroupPlanMaxNodes;
//   * the current node (`currentIndexId`, when given and present in
//     `groupNodes`) is always in the subset, even when it ranks past the
//     cap, is untested, or declares no UDP: it is the fixed-mode fallback
//     the rest of the app reasons about, so a group that cannot pick it
//     would silently move the session off the node the user selected. It
//     displaces the lowest-ranked other member rather than growing the
//     subset past the cap.
//
// Returns an empty plan when fewer than two nodes survive, so callers can
// treat "no plan" and "group too small" identically: fixed-node mode.
inline GroupPlan buildGroupPlan(
    const QList<VmessItem>& groupNodes,
    const QString& probeUrl,
    const QString& groupName = {},
    const QString& currentIndexId = {})
{
    struct Candidate {
        VmessItem node;
        std::optional<double> latencyMs;
        int originalIndex = 0;
    };

    const QString currentId = currentIndexId.trimmed();
    QList<Candidate> candidates;
    QSet<QString> seenIndexIds;
    for (int index = 0; index < groupNodes.size(); ++index) {
        const VmessItem& node = groupNodes.at(index);
        const bool isCurrent = !currentId.isEmpty()
            && node.indexId.trimmed() == currentId;
        if (node.udpSupported == false && !isCurrent) {
            continue;
        }
        const QString indexId = node.indexId.trimmed();
        if (!indexId.isEmpty()) {
            if (seenIndexIds.contains(indexId)) {
                continue;
            }
            seenIndexIds.insert(indexId);
        }
        Candidate candidate;
        candidate.node = node;
        candidate.originalIndex = index;
        double latencyMs = 0;
        if (UrlProbeLatency::tryParseLatencyMs(node.testResult, latencyMs)
            && latencyMs >= 0) {
            candidate.latencyMs = latencyMs;
        }
        candidates.append(candidate);
    }

    std::stable_sort(candidates.begin(), candidates.end(),
        [](const Candidate& left, const Candidate& right) {
            if (left.latencyMs.has_value() != right.latencyMs.has_value()) {
                return left.latencyMs.has_value();
            }
            if (left.latencyMs.has_value() && right.latencyMs.has_value()
                && left.latencyMs.value() != right.latencyMs.value()) {
                return left.latencyMs.value() < right.latencyMs.value();
            }
            return left.originalIndex < right.originalIndex;
        });

    GroupPlan plan;
    plan.probeUrl = probeUrl;
    if (!groupName.trimmed().isEmpty()) {
        plan.groupName = groupName.trimmed();
    }
    for (const Candidate& candidate : candidates) {
        if (plan.nodes.size() >= kGroupPlanMaxNodes) {
            break;
        }
        plan.nodes.append(candidate.node);
    }
    if (!currentId.isEmpty() && plan.nodes.size() >= 2) {
        const bool currentIncluded = std::any_of(
            plan.nodes.cbegin(), plan.nodes.cend(),
            [&currentId](const VmessItem& node) {
                return node.indexId.trimmed() == currentId;
            });
        if (!currentIncluded) {
            const auto current = std::find_if(
                candidates.cbegin(), candidates.cend(),
                [&currentId](const Candidate& candidate) {
                    return candidate.node.indexId.trimmed() == currentId;
                });
            if (current != candidates.cend()) {
                // Ranked past the cap: swap it in for the lowest-ranked
                // member so the subset stays capped and ordered.
                plan.nodes.last() = current->node;
            }
        }
    }

    if (!plan.isValid()) {
        return {};
    }
    return plan;
}

// The outbound tag / proxy name for one plan node: its indexId, made unique
// against `usedNames` (which the caller seeds with the reserved names of its
// config, e.g. the group name itself, "direct" and "block"). Nodes without
// an indexId fall back to their remarks, then to a positional name, so a
// rendered config never carries an empty or duplicated tag. The chosen name
// is inserted into `usedNames`.
inline QString groupPlanUniqueNodeName(
    const VmessItem& node,
    QSet<QString>& usedNames,
    int position)
{
    QString base = node.indexId.trimmed();
    if (base.isEmpty()) {
        base = node.remarks.trimmed();
    }
    if (base.isEmpty()) {
        base = QStringLiteral("node-%1").arg(position);
    }
    QString name = base;
    for (int suffix = 2; usedNames.contains(name); ++suffix) {
        name = QStringLiteral("%1-%2").arg(base).arg(suffix);
    }
    usedNames.insert(name);
    return name;
}
