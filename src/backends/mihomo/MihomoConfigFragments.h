#pragma once

#include <optional>

#include <QJsonObject>

#include "domain/models/Config.h"
#include "domain/models/VmessItem.h"
#include "runtime/GroupPlan.h"

namespace MihomoConfigFragments {

QJsonObject buildClientRoot(const Config& config, const VmessItem& server);
// Group mode: one proxy per usable plan node plus a url-test group the
// rules point at. An absent/invalid plan, or fewer than two usable nodes,
// renders exactly the fixed-mode root above.
QJsonObject buildClientRoot(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan);
QJsonObject buildPrimaryProxy(const Config& config, const VmessItem& server, const QString& name);

} // namespace MihomoConfigFragments
