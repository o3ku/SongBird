#pragma once

#include <QList>
#include <QString>

#include <optional>

#include "domain/models/Config.h"
#include "domain/models/RoutingItem.h"

namespace RoutingProfiles {

QString defaultRoutingModeId();
QList<RoutingItem> builtinRoutingItems();
QList<RoutingItem> routingItems(const CollectionConfigState& config);
// Returns true when a removed custom routing mode (custom:*) had to fall
// back to Rule, so the load path can warn instead of switching silently.
bool normalizeRoutingConfig(CollectionConfigState& config);
int selectedRoutingIndex(const CollectionConfigState& config);
std::optional<RoutingItem> selectedRouting(const Config& config);

} // namespace RoutingProfiles
