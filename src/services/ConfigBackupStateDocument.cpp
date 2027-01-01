#include "services/ConfigBackupStateDocument.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStringList>
#include <QJsonValue>

#include "common/AppPaths.h"
#include "common/JsonFile.h"
#include "persistence/JsonConfigStateSerialization.h"

namespace {

// The whole portable state document, embedded in the backup file.
//
// The merged ui/server fields below exist so a backup stays readable and an
// older build can still restore the parts it knows about, but they are a
// field whitelist and whitelists leak: favorite, locationOverride and the
// group-by-location and terminal-proxy switches were silently dropped
// because nobody added them here when they were added to the state file.
// Embedding the document whole makes the backup carry every current and
// future portable state field by construction; extraction prefers it and
// only falls back to the whitelist for backups written before it existed.
// The exceptions are machine-local state (the proxy snapshots and the
// session ui keys listed below) and volatile state (testResult and the
// ui keys listed below): the first describes this machine's live session,
// not the configuration, so it is stripped before embedding and again on
// extraction, and restore keeps this machine's current values instead
// (preserveMachineLocalState); the second is a stale measurement or a
// where-you-left-off marker that changes on ordinary use, so carrying it
// only makes every startup backup differ from the last and crowds the
// rotation with copies that differ in nothing worth restoring.
const QString kEmbeddedStateKey = QStringLiteral("_songbirdStateDocument");

// The state-only fields a backup carries inside the merged primary document. These lists are
// the round-trip contract between mergeStateIntoPrimary and extractStateFromMergedRoot, and
// they must cover everything portable the state file writes (JsonConfigStateSerialization): a
// field missing here is silently lost on backup/restore, which is how favorite,
// locationOverride and several ui keys used to disappear. Add a new state field here in the
// same change that adds it to the state file. Deliberately absent:
// - healthStrip: nothing collects health history in normal runtime yet, so there is nothing
//   to carry.
// - systemProxySnapshot and the machine-local ui keys below: they describe this machine's
//   live session (or an update install this machine launched), not the user's
//   configuration. A backup is portable, and restoring one must not import another
//   machine's captured system proxy settings, resume its proxy/group session, or report
//   its update outcome, so they are neither written into a backup nor read back out of
//   one that already contains them. Restore keeps this machine's current values instead
//   (preserveMachineLocalState).
// - testResult and the volatile ui keys below: a stale measurement and where-you-left-off
//   markers. stateUiKeys still names the volatile keys so extraction takes them out of a
//   backup that already contains them; portableStateDocument then drops them instead of
//   handing them back.
const QStringList& stateUiKeys()
{
    static const QStringList keys = {
        QStringLiteral("mainLocationX"),
        QStringLiteral("mainLocationY"),
        QStringLiteral("mainSizeWidth"),
        QStringLiteral("mainSizeHeight"),
        QStringLiteral("mainMaximized"),
        QStringLiteral("mainServerSortColumn"),
        QStringLiteral("mainServerSortOrder"),
        QStringLiteral("mainSelectedSubscriptionId"),
        QStringLiteral("mainGroupByLocation"),
        QStringLiteral("mainSelectedLocationId"),
        QStringLiteral("autoSwitchInGroup"),
        QStringLiteral("settingsRoutingRuleTabKey"),
        QStringLiteral("mainServerLogSplitPercent"),
        QStringLiteral("mainServerQrSplitPercent"),
        QStringLiteral("mainQrPreviewVisible"),
        QStringLiteral("mainLogPanelVisible"),
        QStringLiteral("mainDiagnosticsTab"),
        QStringLiteral("terminalProxyEnabled"),
        QStringLiteral("showRealtimeTraffic"),
        QStringLiteral("logToFileEnabled"),
        QStringLiteral("autoBackupConfig"),
        QStringLiteral("autoBackupCount"),
        QStringLiteral("coreSetupPromptShown"),
        QStringLiteral("udpRelayNoticeShown"),
        QStringLiteral("mainColumnWidths")
    };
    return keys;
}

// The ui keys that belong to this machine rather than to the configuration:
// mainProxyEnabled re-activates proxying at startup, activeLocationGroupId resumes the
// location-group session, and the pendingAppUpdate pair records an update install this
// machine launched whose outcome the next start must report. Everything else in the state
// ui is a preference (autoSwitchInGroup included -- it is a toggle, not a session).
const QStringList& machineLocalUiKeys()
{
    static const QStringList keys = {
        QStringLiteral("activeLocationGroupId"),
        QStringLiteral("mainProxyEnabled"),
        QStringLiteral("pendingAppUpdateVersion"),
        QStringLiteral("pendingAppUpdateStartedAtMs")
    };
    return keys;
}

// Ui keys that record where the user left off rather than a preference:
// the window position (display-dependent besides), the selected tab and
// location, panel splits, and one-time prompt flags. They change on
// ordinary use, so a backup carrying them differs from the previous one
// after almost every session and the rotation fills with near-identical
// copies. Window size, sort, column widths and the preference switches
// stay -- those are choices worth restoring.
const QStringList& volatileUiKeys()
{
    static const QStringList keys = {
        QStringLiteral("mainLocationX"),
        QStringLiteral("mainLocationY"),
        QStringLiteral("mainSelectedSubscriptionId"),
        QStringLiteral("mainSelectedLocationId"),
        QStringLiteral("settingsRoutingRuleTabKey"),
        QStringLiteral("mainServerLogSplitPercent"),
        QStringLiteral("mainServerQrSplitPercent"),
        QStringLiteral("mainQrPreviewVisible"),
        QStringLiteral("mainLogPanelVisible"),
        QStringLiteral("mainDiagnosticsTab"),
        QStringLiteral("coreSetupPromptShown"),
        QStringLiteral("udpRelayNoticeShown")
    };
    return keys;
}

// Every server-state field extraction recognises in a backup, including
// testResult from backups written before it was excluded: extraction
// still has to take it out of the merged server object, it just does not
// hand it back (portableStateDocument strips it).
const QStringList& serverStateKeys()
{
    static const QStringList keys = {
        QStringLiteral("testResult"),
        QStringLiteral("locationOverride"),
        QStringLiteral("favorite")
    };
    return keys;
}

// The server-state fields a backup still merges into the server object
// itself, for an older build restoring the parts it knows. testResult is
// absent on purpose: it is a runtime measurement, stale the moment it is
// restored, and merging it into every server made each speed test change
// the backup document.
const QStringList& mergedServerStateKeys()
{
    static const QStringList keys = {
        QStringLiteral("locationOverride"),
        QStringLiteral("favorite")
    };
    return keys;
}

// The captured proxy settings of this machine's live session. Like the
// machine-local ui keys, they never enter a backup and are never read back
// out of one; restore preserves this machine's current copies instead.
const QStringList& machineLocalSnapshotKeys()
{
    static const QStringList keys = {
        QStringLiteral("systemProxySnapshot"),
        QStringLiteral("terminalProxySnapshot")
    };
    return keys;
}

// `stateRoot` with every machine-local and volatile field removed: what
// a backup may carry, and what extraction may hand back from a backup
// that already contains such fields.
QJsonObject portableStateDocument(const QJsonObject& stateRoot)
{
    QJsonObject portable = stateRoot;
    for (const QString& key : machineLocalSnapshotKeys()) {
        portable.remove(key);
    }
    if (portable.contains(QStringLiteral("ui"))) {
        QJsonObject ui = portable.value(QStringLiteral("ui")).toObject();
        for (const QString& key : machineLocalUiKeys()) {
            ui.remove(key);
        }
        for (const QString& key : volatileUiKeys()) {
            ui.remove(key);
        }
        if (ui.isEmpty()) {
            portable.remove(QStringLiteral("ui"));
        } else {
            portable.insert(QStringLiteral("ui"), ui);
        }
    }
    if (portable.contains(QStringLiteral("serverStates"))) {
        QJsonArray keptStates;
        for (const QJsonValue& value : portable.value(QStringLiteral("serverStates")).toArray()) {
            if (!value.isObject()) {
                continue;
            }
            QJsonObject stateObject = value.toObject();
            stateObject.remove(QStringLiteral("testResult"));
            // An entry left with only its indexId records nothing.
            if (stateObject.size() > 1
                || (stateObject.size() == 1
                    && !stateObject.contains(QStringLiteral("indexId")))) {
                keptStates.append(stateObject);
            }
        }
        if (keptStates.isEmpty()) {
            portable.remove(QStringLiteral("serverStates"));
        } else {
            portable.insert(QStringLiteral("serverStates"), keptStates);
        }
    }
    return portable;
}

} // namespace

QString ConfigBackupStateDocument::stateConfigPathFor(const QString& configPath,
                                                      const QString& userStateDirectory)
{
    const QFileInfo fileInfo(configPath);
    const QString baseName = fileInfo.completeBaseName().trimmed().isEmpty()
        ? QStringLiteral("songbird")
        : fileInfo.completeBaseName();
    const QString stateFileName = QStringLiteral("%1.state.json").arg(baseName);
    if (userStateDirectory.trimmed().isEmpty()) {
        // The production location: beside the primary config, matching
        // JsonConfigStateSerialization::userStatePathFor.
        return fileInfo.dir().filePath(stateFileName);
    }
    return QDir(userStateDirectory).filePath(stateFileName);
}

QString ConfigBackupStateDocument::runtimeStateConfigPathFor(
    const QString& configPath,
    const QString& runtimeDirectory)
{
    const QString directory = runtimeDirectory.trimmed().isEmpty()
        ? AppPaths::runtimeDirectory()
        : runtimeDirectory;
    return JsonConfigStateSerialization::runtimeStatePathFor(configPath, directory);
}

QJsonObject ConfigBackupStateDocument::mergedStateDocumentFor(
    const QString& configPath,
    const QString& runtimeDirectory,
    const QString& userStateDirectory)
{
    return JsonConfigStateSerialization::mergeDocuments(
        readJsonObject(stateConfigPathFor(configPath, userStateDirectory)),
        readJsonObject(runtimeStateConfigPathFor(configPath, runtimeDirectory)));
}

QJsonObject ConfigBackupStateDocument::readJsonObject(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.isObject() ? document.object() : QJsonObject();
}

OperationResult ConfigBackupStateDocument::writeJsonObject(const QString& path, const QJsonObject& root)
{
    const JsonFile::WriteResult written = JsonFile::writeFileAtomically(
        path,
        QJsonDocument(root).toJson(QJsonDocument::Compact),
        QIODevice::Text);
    if (written.ok) {
        return OperationResult::ok();
    }

    // One complete sentence per step rather than a shared "Failed to %1 %2" template, for the same
    // reason JsonConfigRepository does it that way: a translator cannot reorder a template's parts.
    // The OS reason is appended rather than slotted in, because it is empty when the OS offered
    // none and would otherwise leave a dangling separator.
    const QString target = QDir::toNativeSeparators(path);
    const auto withReason = [&written](const QString& message) {
        return written.errorString.isEmpty()
            ? message
            : QStringLiteral("%1: %2").arg(message, written.errorString);
    };

    switch (written.stage) {
    case JsonFile::WriteFailureStage::Open:
        return OperationResult::fail(withReason(
            QCoreApplication::translate("ConfigBackupStateDocument", "Failed to open %1").arg(target)));
    case JsonFile::WriteFailureStage::Commit:
        return OperationResult::fail(withReason(
            QCoreApplication::translate("ConfigBackupStateDocument", "Failed to commit %1").arg(target)));
    case JsonFile::WriteFailureStage::Write:
    case JsonFile::WriteFailureStage::None:
        break;
    }

    return OperationResult::fail(withReason(
        QCoreApplication::translate("ConfigBackupStateDocument", "Failed to write %1").arg(target)));
}

void ConfigBackupStateDocument::mergeStateIntoPrimary(QJsonObject& primaryRoot, const QJsonObject& stateRoot)
{
    // The whole portable document rides along embedded (see
    // kEmbeddedStateKey), and every portable state ui key also rides into
    // the merged ui below, known or not: a key this build does not know is
    // still recoverable from the backup file instead of being dropped at
    // backup time. The machine-local keys are the exception -- they never
    // enter a backup at all, and neither do the proxy snapshots, so a
    // backup file carries nothing machine-specific to leak into a restore.
    const QJsonObject portableState = portableStateDocument(stateRoot);
    if (!portableState.isEmpty()) {
        primaryRoot.insert(kEmbeddedStateKey, portableState);
    }
    // The merged fields come from the portable document, not the raw
    // state root, so machine-local and volatile keys stay out of both
    // copies a backup carries.
    if (portableState.contains(QStringLiteral("ui"))) {
        QJsonObject ui = primaryRoot.value(QStringLiteral("ui")).toObject();
        const QJsonObject stateUi = portableState.value(QStringLiteral("ui")).toObject();
        for (auto it = stateUi.constBegin(); it != stateUi.constEnd(); ++it) {
            ui.insert(it.key(), it.value());
        }
        if (!ui.isEmpty()) {
            primaryRoot.insert(QStringLiteral("ui"), ui);
        }
    }

    const QJsonArray serverStates = portableState.value(QStringLiteral("serverStates")).toArray();
    if (serverStates.isEmpty()) {
        return;
    }

    QJsonArray servers = primaryRoot.value(QStringLiteral("servers")).toArray();
    for (int i = 0; i < servers.size(); ++i) {
        if (!servers.at(i).isObject()) {
            continue;
        }

        QJsonObject server = servers.at(i).toObject();
        const QString indexId = server.value(QStringLiteral("indexId")).toString();
        if (indexId.trimmed().isEmpty()) {
            continue;
        }

        for (const QJsonValue& value : serverStates) {
            if (!value.isObject()) {
                continue;
            }

            const QJsonObject stateObject = value.toObject();
            if (stateObject.value(QStringLiteral("indexId")).toString() != indexId) {
                continue;
            }

            // Only the merged server-state fields go into the server
            // object itself; anything newer rides in the embedded
            // document above instead of masquerading as a server field.
            for (const QString& key : mergedServerStateKeys()) {
                if (stateObject.contains(key)) {
                    server.insert(key, stateObject.value(key));
                }
            }
            servers[i] = server;
            break;
        }
    }

    if (!servers.isEmpty()) {
        primaryRoot.insert(QStringLiteral("servers"), servers);
    }
}

QJsonObject ConfigBackupStateDocument::extractStateFromMergedRoot(QJsonObject& primaryRoot)
{
    const QJsonObject embeddedState =
        primaryRoot.take(kEmbeddedStateKey).toObject();
    QJsonObject stateRoot;

    if (primaryRoot.contains(QStringLiteral("ui")) && primaryRoot.value(QStringLiteral("ui")).isObject()) {
        QJsonObject ui = primaryRoot.value(QStringLiteral("ui")).toObject();
        QJsonObject stateUi;
        for (const QString& key : stateUiKeys()) {
            if (ui.contains(key)) {
                stateUi.insert(key, ui.take(key));
            }
        }
        // Machine-local keys a backup already contains (written before they were excluded,
        // or by hand) are stripped, not restored: left in the primary ui they would still
        // be read back -- JsonConfigUiSerialization reads mainProxyEnabled from there --
        // and the restored session would resume after all.
        for (const QString& key : machineLocalUiKeys()) {
            ui.remove(key);
        }
        if (!stateUi.isEmpty()) {
            stateRoot.insert(QStringLiteral("ui"), stateUi);
        }
        if (ui.isEmpty()) {
            primaryRoot.remove(QStringLiteral("ui"));
        } else {
            primaryRoot.insert(QStringLiteral("ui"), ui);
        }
    }

    if (primaryRoot.contains(QStringLiteral("servers")) && primaryRoot.value(QStringLiteral("servers")).isArray()) {
        QJsonArray servers = primaryRoot.value(QStringLiteral("servers")).toArray();
        QJsonArray serverStates;
        for (int i = 0; i < servers.size(); ++i) {
            if (!servers.at(i).isObject()) {
                continue;
            }

            QJsonObject server = servers.at(i).toObject();
            QJsonObject stateObject;
            const QString indexId = server.value(QStringLiteral("indexId")).toString();
            if (!indexId.trimmed().isEmpty()) {
                stateObject.insert(QStringLiteral("indexId"), indexId);
            }
            for (const QString& key : serverStateKeys()) {
                if (server.contains(key)) {
                    stateObject.insert(key, server.take(key));
                }
            }
            if (stateObject.size() > 1) {
                serverStates.append(stateObject);
            }
            servers[i] = server;
        }
        primaryRoot.insert(QStringLiteral("servers"), servers);
        if (!serverStates.isEmpty()) {
            stateRoot.insert(QStringLiteral("serverStates"), serverStates);
        }
    }

    // Snapshots a backup already contains are dropped, not restored: they
    // captured another machine's proxy settings, and importing them would
    // make teardown "restore" settings this machine never had. They are
    // still taken out of the primary document, where they were never
    // fields.
    for (const QString& key : machineLocalSnapshotKeys()) {
        primaryRoot.remove(key);
    }

    if (embeddedState.isEmpty()) {
        // Backup written before the embedded document existed: the
        // whitelist extraction above is all there is, minus the volatile
        // fields it may still carry.
        return portableStateDocument(stateRoot);
    }

    // The embedded document is authoritative. The whitelist pass above
    // already removed the fields it knows from the primary root; remove
    // every remaining key the embedded document says came from the state
    // file, so state-only fields do not linger in the restored primary
    // config where nothing reads them.
    const QJsonObject embeddedUi = embeddedState.value(QStringLiteral("ui")).toObject();
    if (!embeddedUi.isEmpty() && primaryRoot.contains(QStringLiteral("ui"))) {
        QJsonObject ui = primaryRoot.value(QStringLiteral("ui")).toObject();
        for (auto it = embeddedUi.constBegin(); it != embeddedUi.constEnd(); ++it) {
            ui.remove(it.key());
        }
        if (ui.isEmpty()) {
            primaryRoot.remove(QStringLiteral("ui"));
        } else {
            primaryRoot.insert(QStringLiteral("ui"), ui);
        }
    }

    const QJsonArray embeddedServerStates =
        embeddedState.value(QStringLiteral("serverStates")).toArray();
    if (!embeddedServerStates.isEmpty()
        && primaryRoot.contains(QStringLiteral("servers"))) {
        QJsonArray servers = primaryRoot.value(QStringLiteral("servers")).toArray();
        for (int i = 0; i < servers.size(); ++i) {
            if (!servers.at(i).isObject()) {
                continue;
            }
            QJsonObject server = servers.at(i).toObject();
            const QString indexId = server.value(QStringLiteral("indexId")).toString();
            for (const QJsonValue& value : embeddedServerStates) {
                const QJsonObject stateObject = value.toObject();
                if (stateObject.value(QStringLiteral("indexId")).toString() != indexId) {
                    continue;
                }
                for (auto it = stateObject.constBegin(); it != stateObject.constEnd(); ++it) {
                    if (it.key() != QStringLiteral("indexId")) {
                        server.remove(it.key());
                    }
                }
                break;
            }
            servers[i] = server;
        }
        primaryRoot.insert(QStringLiteral("servers"), servers);
    }

    // A backup written before machine-local fields were excluded embeds
    // them too; they are stripped here for the same reason the whitelist
    // pass above strips them from the merged fields.
    return portableStateDocument(embeddedState);
}

void ConfigBackupStateDocument::preserveMachineLocalState(QJsonObject& restoredStateRoot,
                                                          const QJsonObject& currentStateRoot)
{
    // Restore replaces the state file wholesale, so without this the current machine's
    // snapshot -- the only record of the system proxy settings teardown must put back --
    // would be destroyed by restoring an unrelated backup. The machine-local keys ride
    // along for the same reason: restore changes the configuration, not this machine's
    // live session or its pending update outcome.
    for (const QString& key : machineLocalSnapshotKeys()) {
        if (currentStateRoot.value(key).isObject()) {
            restoredStateRoot.insert(key, currentStateRoot.value(key));
        }
    }

    const QJsonObject currentUi = currentStateRoot.value(QStringLiteral("ui")).toObject();
    QJsonObject restoredUi = restoredStateRoot.value(QStringLiteral("ui")).toObject();
    for (const QString& key : machineLocalUiKeys()) {
        if (currentUi.contains(key)) {
            restoredUi.insert(key, currentUi.value(key));
        }
    }
    if (!restoredUi.isEmpty()) {
        restoredStateRoot.insert(QStringLiteral("ui"), restoredUi);
    }
}
