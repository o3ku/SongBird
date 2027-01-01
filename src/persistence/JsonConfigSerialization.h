#pragma once

#include <QJsonObject>

#include "domain/models/Config.h"

namespace JsonConfigSerialization {

// customRoutingModeRemoved (optional out) reports that the config selected
// a removed custom routing mode and fell back to Rule.
Config parseConfig(const QJsonObject& root, bool* customRoutingModeRemoved = nullptr);
void applyConfig(QJsonObject& root, const Config& config);

} // namespace JsonConfigSerialization
