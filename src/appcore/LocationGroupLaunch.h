#pragma once

#include <QCoreApplication>
#include <QList>
#include <QString>

#include "appcore/LocationCatalog.h"
#include "appcore/ProxyRuntimeInterfaces.h"
#include "domain/models/Config.h"
#include "domain/models/VmessItem.h"
#include "runtime/ClientConfigWriter.h"

// The one answer to "which members would this location group run, on which core, anchored where".
// The session's group start and the host's "Connect as Auto-Select Group" availability both go
// through it, so the menu never offers a group the activation would refuse (or the other way
// round), and the host can record the anchor the session is going to use.
namespace LocationGroupLaunch {

// Runtime policy, not membership: a huge subscription must not turn one generated config into
// hundreds of outbounds and a probe storm inside the core.
constexpr int kMaxGroupMembers = 20;

// The resolver orders the members (the current node first when it is one of them); the plan
// re-anchors on the first member a group-capable core can run, filters out members on any other
// core, then caps. existingCoreTypes is the installed-core snapshot of the start request -- never
// a writer's runtime core, which is whatever the previous session ran.
// An id that is no group target (empty, or OTHER in any case -- LocationCatalog::groupTargetId)
// plans nothing, so no caller can turn OTHER into a group by reaching the plan directly.
inline ClientConfigWriter::GroupLaunchPlan plan(
    const IRuntimeProfileResolver& resolver,
    const Config& config,
    const QString& locationId,
    const QList<CoreType>& existingCoreTypes)
{
    const QString target = LocationCatalog::groupTargetId(locationId);
    if (target.isEmpty()) {
        return {};
    }
    return ClientConfigWriter::planGroupLaunch(
        config, resolver.resolveGroupServers(target), existingCoreTypes, kMaxGroupMembers);
}

// OTHER collects every country the catalog has no item for (and UNKNOWN), so an auto-select
// group over it would pick an exit country nobody chose. It stays a browsing tab only.
inline bool canActivateAsGroup(const QString& locationId)
{
    return !LocationCatalog::groupTargetId(locationId).isEmpty();
}

// The node id the config should record for a group session: the plan's anchor. Empty when the
// recorded id already is the anchor or the plan has no member (nothing better to record).
inline QString anchorToRecord(const QString& currentIndexId, const ClientConfigWriter::GroupLaunchPlan& plan)
{
    if (plan.members.isEmpty()) {
        return {};
    }
    const QString anchor = plan.members.constFirst().indexId;
    return anchor == currentIndexId.trimmed() ? QString() : anchor;
}

// The user-facing name of a location group: the catalog's compact label for a country ("HK/TW",
// "UK"), the translated labels for the two specials, the raw id only for an id the catalog does
// not know (a hand-edited state file).
inline QString displayName(const QString& locationId)
{
    const QString trimmed = locationId.trimmed();
    if (trimmed == QLatin1String(LocationCatalog::kFavoriteId)) {
        return QCoreApplication::translate("LocationGroupLaunch", "Favorite");
    }
    if (trimmed == QLatin1String(LocationCatalog::kOtherId)) {
        return QCoreApplication::translate("LocationGroupLaunch", "Other");
    }
    const QString shortName = LocationCatalog::shortName(trimmed);
    return shortName.isEmpty() ? trimmed : shortName;
}

} // namespace LocationGroupLaunch
