#pragma once

#include <QJsonObject>
#include <QString>

#include "common/OperationResult.h"

namespace ConfigBackupStateDocument {

QString stateConfigPathFor(const QString& configPath);
// `runtimeDirectory` empty resolves to AppPaths::runtimeDirectory(); the
// backup fallback path passes its own directory so its temporary runtime
// state file stays beside the temporary backup instead of the real one.
QString runtimeStateConfigPathFor(const QString& configPath, const QString& runtimeDirectory = {});
QJsonObject readJsonObject(const QString& path);

// The whole state a backup must carry, reassembled from the split files:
// user state beside the config plus runtime state in the runtime
// directory, merged with the runtime document winning over any legacy
// runtime fields still in the beside-config file. A backup is one
// document, so the split is undone here and redone by the repository on
// restore.
QJsonObject mergedStateDocumentFor(const QString& configPath, const QString& runtimeDirectory = {});

// Writes `root` to `path`. On failure the message names the file, the step that failed and
// whatever the OS reported, so a caller can say which file failed and why -- a bare bool left
// callers reporting "the backup could not be written" with nothing to act on.
OperationResult writeJsonObject(const QString& path, const QJsonObject& root);

void mergeStateIntoPrimary(QJsonObject& primaryRoot, const QJsonObject& stateRoot);
QJsonObject extractStateFromMergedRoot(QJsonObject& primaryRoot);

} // namespace ConfigBackupStateDocument
