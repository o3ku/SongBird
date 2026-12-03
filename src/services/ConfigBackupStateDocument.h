#pragma once

#include <QJsonObject>
#include <QString>

#include "common/AppPaths.h"
#include "common/OperationResult.h"

namespace ConfigBackupStateDocument {

// The state file keeps the primary config's base name ("songbird.json" pairs with
// "songbird.state.json") but lives in the machine-local data directory, not beside the primary,
// so a synced portable folder never carries session state. `localDataDirectory` is the test seam:
// production callers omit it. An empty directory falls back to the historical companion location
// beside the primary, for platforms that cannot name a local data directory.
QString stateConfigPathFor(const QString& configPath,
                           const QString& localDataDirectory = AppPaths::localDataDirectory());
QJsonObject readJsonObject(const QString& path);

// Writes `root` to `path`. On failure the message names the file, the step that failed and
// whatever the OS reported, so a caller can say which file failed and why -- a bare bool left
// callers reporting "the backup could not be written" with nothing to act on.
OperationResult writeJsonObject(const QString& path, const QJsonObject& root);

void mergeStateIntoPrimary(QJsonObject& primaryRoot, const QJsonObject& stateRoot);
QJsonObject extractStateFromMergedRoot(QJsonObject& primaryRoot);

} // namespace ConfigBackupStateDocument
