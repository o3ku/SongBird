#pragma once

#include <QString>

#include "common/OperationResult.h"
#include "domain/models/Config.h"
#include "persistence/IConfigRepository.h"

class RoutingService {
public:
    explicit RoutingService(IConfigRepository& repository);

    OperationResult setRoutingMode(Config& config, const QString& routingModeId);
    OperationResult selectRouting(Config& config, const QString& routingModeId);

private:
    IConfigRepository& repository_;
};
