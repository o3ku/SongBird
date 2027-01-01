#include "services/RoutingService.h"

#include <QCoreApplication>

#include "domain/models/RoutingProfiles.h"

namespace {

bool containsRoutingModeId(const CollectionConfigState& config, const QString& routingModeId)
{
    for (const RoutingItem& item : RoutingProfiles::routingItems(config)) {
        if (item.id == routingModeId) {
            return true;
        }
    }
    return false;
}

} // namespace

RoutingService::RoutingService(IConfigRepository& repository)
    : repository_(repository)
{
}

OperationResult RoutingService::setRoutingMode(Config& config, const QString& routingModeId)
{
    const QString normalizedId = routingModeId.trimmed();
    if (normalizedId.isEmpty()
        || !containsRoutingModeId(config.collection(), normalizedId)) {
        return OperationResult::fail(QCoreApplication::translate("RoutingService", "No routing entry is available."));
    }
    config.collection().routingModeId = normalizedId;
    RoutingProfiles::normalizeRoutingConfig(config.collection());

    if (!repository_.save(config)) {
        return repository_.saveFailureResult(QCoreApplication::translate("RoutingService", "Failed to save the selected routing mode."));
    }

    return OperationResult::ok(QCoreApplication::translate("RoutingService", "Routing mode switched."));
}

OperationResult RoutingService::selectRouting(Config& config, const QString& routingModeId)
{
    return setRoutingMode(config, routingModeId);
}
