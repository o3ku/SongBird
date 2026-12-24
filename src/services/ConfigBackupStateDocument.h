#pragma once

#include <QJsonObject>
#include <QString>

#include "common/OperationResult.h"

namespace ConfigBackupStateDocument {

// The user state file keeps the primary config's base name ("songbird.json" pairs with
// "songbird.state.json") and lives beside the primary: ui preferences, favorite and
// locationOverride are hand-made data that travels with a portable config. Only runtime
// state (proxy snapshots, testResult) is machine-local, in the runtime directory under
// the local data directory (see runtimeStateConfigPathFor). `userStateDirectory` is a
// seam for the backup staging/fallback paths, which keep their temporary state beside
// the temporary config; production callers omit it, and empty means beside the primary.
QString stateConfigPathFor(const QString& configPath,
                           const QString& userStateDirectory = {});
// The runtime state file (proxy snapshots, test results) in the runtime
// directory. `runtimeDirectory` empty resolves to
// AppPaths::runtimeDirectory(); the backup staging/fallback paths pass
// their own directory so their temporary runtime state file stays beside
// the temporary config instead of the real one.
QString runtimeStateConfigPathFor(const QString& configPath, const QString& runtimeDirectory = {});
QJsonObject readJsonObject(const QString& path);

// The whole state a backup must carry, reassembled from the split files:
// user state beside the primary config plus runtime state in the runtime
// directory (Local/.../runtime), merged with the runtime document winning
// over any legacy runtime fields still in the user file. A backup is one
// document, so the split is undone here and redone by the repository on
// restore. Both directories are seams; empty resolves to the production
// location for that file (beside the config / AppPaths::runtimeDirectory()).
QJsonObject mergedStateDocumentFor(
    const QString& configPath,
    const QString& runtimeDirectory = {},
    const QString& userStateDirectory = {});

// Writes `root` to `path`. On failure the message names the file, the step that failed and
// whatever the OS reported, so a caller can say which file failed and why -- a bare bool left
// callers reporting "the backup could not be written" with nothing to act on.
OperationResult writeJsonObject(const QString& path, const QJsonObject& root);

void mergeStateIntoPrimary(QJsonObject& primaryRoot, const QJsonObject& stateRoot);
QJsonObject extractStateFromMergedRoot(QJsonObject& primaryRoot);

// Carries this machine's live-session state -- the captured system and terminal proxy
// snapshots and the session ui keys -- from the current state document into the one a
// restore is about to
// write. Backups never carry those fields (see the lists in the .cpp), and restore replaces
// the state file wholesale, so without this a restore would destroy the snapshot teardown
// needs and silently end the current session's resume state.
void preserveMachineLocalState(QJsonObject& restoredStateRoot, const QJsonObject& currentStateRoot);

} // namespace ConfigBackupStateDocument
