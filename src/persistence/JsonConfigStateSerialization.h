#pragma once

#include <QJsonObject>
#include <QString>

#include "domain/models/Config.h"

// State is split by who the data belongs to, not by which struct holds it:
//
//   user state    -- hand-made or preference data that travels with the
//                    config: `ui.*`, `serverStates[].favorite` and
//                    `serverStates[].locationOverride`. Stored beside the
//                    primary config as `<base>.state.json`.
//   runtime state -- regenerable facts about the last run:
//                    `systemProxySnapshot`, `terminalProxySnapshot` and
//                    `serverStates[].testResult`. Stored in the runtime
//                    directory under the local data directory, where
//                    deleting it costs a retest and, at worst, a forced
//                    clear instead of a snapshot restore (see
//                    JsonConfigRepository).
//
// Older builds wrote both classes into the single beside-config file.
// Reading therefore accepts runtime fields in the user document as a legacy
// source; the runtime document, when present, wins field by field. Writing
// always splits, so the legacy fields leave the beside-config file on the
// first save after the upgrade.
namespace JsonConfigStateSerialization {

// `<config dir>/<base>.state.json`; the one spelling of the user state path.
QString userStatePathFor(const QString& configPath);
// `<runtime directory>/<base>.<config-path hash>.runtime-state.json`. The
// hash keeps two configs with the same base name in different directories
// (a portable copy and an installed one) from sharing snapshots and test
// results. Empty when `runtimeDirectory` is empty.
QString runtimeStatePathFor(const QString& configPath, const QString& runtimeDirectory);
// Where a build that kept the whole state document in the machine-local
// data directory would have left it, when that file exists and is not just
// the beside-config path again; empty otherwise. Read-only migration
// source. `runtimeDirectoryInjected` marks a caller-supplied directory
// (tests, backup staging) as opposed to AppPaths::runtimeDirectory(): with
// the real one, a non-empty `instanceKey` (a --config instance) has no
// legacy candidate at all, because the parent-directory candidate would
// sit inside the default instance's runtime directory. With an injected
// directory the tree is the caller's own and the candidates are unchanged.
QString legacyLocalStatePathFor(
    const QString& configPath,
    const QString& runtimeDirectory,
    bool runtimeDirectoryInjected,
    const QString& instanceKey);

void readUserState(const QJsonObject& root, Config& config);
void readRuntimeState(const QJsonObject& root, Config& config);
// Both classes from one document: the legacy beside-config format and the
// whole-document form a config backup embeds.
void read(const QJsonObject& root, Config& config);

void writeUserState(QJsonObject& root, const Config& config);
void writeRuntimeState(QJsonObject& root, const Config& config);
// Both classes in one document, for the backup embedding.
void write(QJsonObject& root, const Config& config);

// Raw-document forms of the same split, for callers moving documents
// without a Config (config backup). Unknown top-level keys are user data
// until classified otherwise, so splitDocument keeps them on the user side
// and mergeDocuments preserves them; runtime keys win over legacy copies
// of themselves in the user document.
void splitDocument(const QJsonObject& root, QJsonObject* userRoot, QJsonObject* runtimeRoot);
QJsonObject mergeDocuments(const QJsonObject& userRoot, const QJsonObject& runtimeRoot);

} // namespace JsonConfigStateSerialization
