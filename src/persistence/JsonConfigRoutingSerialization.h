#pragma once

#include <QJsonObject>

#include "domain/models/Config.h"

namespace JsonConfigRoutingSerialization {

// Returns true when a removed custom routing mode fell back to Rule.
bool readRouting(const QJsonObject& root, CollectionConfigState& config);
void writeRouting(QJsonObject& root, const CollectionConfigState& config);

} // namespace JsonConfigRoutingSerialization
