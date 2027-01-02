#include "persistence/JsonConfigStateSerialization.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QMap>
#include <QStringList>

#include "appcore/LocationCatalog.h"
#include "persistence/JsonConfigUtils.h"

namespace {

using namespace JsonConfigUtils;

// A captured value has three states, not two, and the JSON has to carry all three or a restore
// cannot tell "this key did not exist" from "this key was empty" -- which is exactly the
// distinction SystemProxySnapshot exists to preserve.
//
//   key absent   -> nullopt (delete the registry key on restore)
//   key present  -> the string, possibly empty
//
// Only reached when the snapshot is valid; an invalid one writes no object at all.
QJsonObject toSystemProxySnapshotObject(const SystemProxySnapshot& snapshot)
{
    QJsonObject object;
    object.insert(QStringLiteral("enabled"), snapshot.enabled);

    const auto writeCaptured = [&object](const QString& key, const std::optional<QString>& value) {
        if (value.has_value()) {
            object.insert(key, *value);
        }
    };
    writeCaptured(QStringLiteral("server"), snapshot.server);
    writeCaptured(QStringLiteral("overrideList"), snapshot.overrideList);
    writeCaptured(QStringLiteral("autoConfigUrl"), snapshot.autoConfigUrl);
    return object;
}

std::optional<QString> readCaptured(const QJsonObject& object, const QString& key)
{
    if (!object.contains(key)) {
        return std::nullopt;
    }
    return object.value(key).toString();
}

SystemProxySnapshot fromSystemProxySnapshotObject(const QJsonObject& object)
{
    SystemProxySnapshot snapshot;
    if (object.isEmpty()) {
        return snapshot;
    }
    snapshot.valid = true;
    snapshot.enabled = readBool(object, QStringLiteral("enabled"), false);
    snapshot.server = readCaptured(object, QStringLiteral("server"));
    snapshot.overrideList = readCaptured(object, QStringLiteral("overrideList"));
    snapshot.autoConfigUrl = readCaptured(object, QStringLiteral("autoConfigUrl"));
    return snapshot;
}

QJsonObject toTerminalProxySnapshotObject(const TerminalProxySnapshot& snapshot)
{
    QJsonObject object;
    const auto writeCaptured = [&object](const QString& key, const std::optional<QString>& value) {
        if (value.has_value()) {
            object.insert(key, *value);
        }
    };
    writeCaptured(QStringLiteral("httpProxy"), snapshot.httpProxy);
    writeCaptured(QStringLiteral("httpsProxy"), snapshot.httpsProxy);
    writeCaptured(QStringLiteral("allProxy"), snapshot.allProxy);
    writeCaptured(QStringLiteral("noProxy"), snapshot.noProxy);
    // Marker so an all-absent capture still round-trips as valid.
    object.insert(QStringLiteral("valid"), true);
    return object;
}

TerminalProxySnapshot fromTerminalProxySnapshotObject(const QJsonObject& object)
{
    TerminalProxySnapshot snapshot;
    if (object.isEmpty()) {
        return snapshot;
    }
    snapshot.valid = true;
    snapshot.httpProxy = readCaptured(object, QStringLiteral("httpProxy"));
    snapshot.httpsProxy = readCaptured(object, QStringLiteral("httpsProxy"));
    snapshot.allProxy = readCaptured(object, QStringLiteral("allProxy"));
    snapshot.noProxy = readCaptured(object, QStringLiteral("noProxy"));
    return snapshot;
}

QJsonObject toUiStateObject(const Config& config)
{
    QJsonObject ui;
    writeIfNotDefault(ui, QStringLiteral("mainLocationX"), config.ui().mainLocationX, 0);
    writeIfNotDefault(ui, QStringLiteral("mainLocationY"), config.ui().mainLocationY, 0);
    writeIfNotDefault(ui, QStringLiteral("mainSizeWidth"), config.ui().mainSizeWidth, 0);
    writeIfNotDefault(ui, QStringLiteral("mainSizeHeight"), config.ui().mainSizeHeight, 0);
    writeIfTrue(ui, QStringLiteral("mainMaximized"), config.ui().mainMaximized);
    if (config.ui().mainServerSortColumn >= 0) {
        ui.insert(QStringLiteral("mainServerSortColumn"), config.ui().mainServerSortColumn);
        ui.insert(QStringLiteral("mainServerSortOrder"), config.ui().mainServerSortOrder);
    }
    writeIfNotEmpty(ui, QStringLiteral("mainSelectedSubscriptionId"), config.ui().mainSelectedSubId);
    // Written only when set: unchecked is the default, and a state file from a build without the
    // toggle reads back as subscription view, which is what its user last saw.
    writeIfTrue(ui, QStringLiteral("mainGroupByLocation"), config.ui().mainGroupByLocation);
    writeIfNotEmpty(ui, QStringLiteral("mainSelectedLocationId"), config.ui().mainSelectedLocationId);
    writeIfTrue(ui, QStringLiteral("autoSwitchInGroup"), config.ui().autoSwitchInGroup);
    // The group activation target rides the state file so a restart restores the group
    // session the way mainProxyEnabled restores proxying itself.
    writeIfNotEmpty(ui, QStringLiteral("activeLocationGroupId"), config.ui().activeLocationGroupId);
    writeIfNotDefault(ui, QStringLiteral("mainServerLogSplitPercent"), config.ui().mainServerLogSplitPercent, 60);
    writeIfNotDefault(ui, QStringLiteral("mainServerQrSplitPercent"), config.ui().mainServerQrSplitPercent, 78);
    writeIfTrue(ui, QStringLiteral("mainQrPreviewVisible"), config.ui().mainQrPreviewVisible);
    writeIfTrue(ui, QStringLiteral("mainLogPanelVisible"), config.ui().mainLogPanelVisible);
    writeIfNotDefault(ui, QStringLiteral("mainDiagnosticsTab"), config.ui().mainDiagnosticsTab, 0);
    writeIfTrue(ui, QStringLiteral("mainProxyEnabled"), config.ui().mainProxyEnabled);
    writeIfTrue(ui, QStringLiteral("terminalProxyEnabled"), config.ui().terminalProxyEnabled);
    writeIfTrue(ui, QStringLiteral("showRealtimeTraffic"), config.ui().showRealtimeTraffic);
    // Default on, so only the opt-out is written.
    writeIfFalse(ui, QStringLiteral("logToFileEnabled"), config.ui().logToFileEnabled);
    // Default on, so only the opt-out is written.
    writeIfFalse(ui, QStringLiteral("autoBackupConfig"), config.ui().autoBackupConfig);
    // Default count is not written, so existing state files stay identical.
    writeIfNotDefault(ui, QStringLiteral("autoBackupCount"),
                      clampedAutoBackupCount(config.ui().autoBackupCount), kDefaultAutoBackupCount);
    writeIfTrue(ui, QStringLiteral("coreSetupPromptShown"), config.ui().coreSetupPromptShown);
    // Spent notice: written only once shown, so a state file from before the prompt existed reads
    // back as unspent. Same one-shot shape as coreSetupPromptShown above.
    writeIfTrue(ui, QStringLiteral("udpRelayNoticeShown"), config.ui().udpRelayNoticeShown);
    // Only a launched-but-unreported update writes these; the ordinary state file stays
    // byte-identical to one from a build without the marker.
    writeIfNotEmpty(ui, QStringLiteral("pendingAppUpdateVersion"), config.ui().pendingAppUpdateVersion);
    writeIfNotDefault(ui, QStringLiteral("pendingAppUpdateStartedAtMs"),
                      config.ui().pendingAppUpdateStartedAtMs, qint64{0});

    QJsonObject mainColumnWidths;
    for (auto it = config.ui().mainColumnWidths.constBegin(); it != config.ui().mainColumnWidths.constEnd(); ++it) {
        if (it.value() > 0) {
            mainColumnWidths.insert(it.key(), it.value());
        }
    }
    writeObjectIfNotEmpty(ui, QStringLiteral("mainColumnWidths"), mainColumnWidths);

    return ui;
}

// Per-server state splits with the rest: the hand-made assignment
// (locationOverride, favorite) is user data and stays beside the config;
// the measurement (testResult) is runtime state. favorite is only written
// when set, so a state file written before this field existed reads back
// identically to one written by a build that has it.
QJsonArray toUserServerStateArray(const QList<VmessItem>& servers)
{
    QJsonArray array;
    for (const VmessItem& server : servers) {
        QJsonObject object;
        writeIfNotEmpty(object, QStringLiteral("indexId"), server.indexId);
        writeIfNotEmpty(object, QStringLiteral("locationOverride"), server.locationOverride);
        if (server.favorite) {
            object.insert(QStringLiteral("favorite"), true);
        }
        if (object.contains(QStringLiteral("indexId")) && object.size() > 1) {
            array.append(object);
        }
    }
    return array;
}

QJsonArray toRuntimeServerStateArray(const QList<VmessItem>& servers)
{
    QJsonArray array;
    for (const VmessItem& server : servers) {
        QJsonObject object;
        writeIfNotEmpty(object, QStringLiteral("indexId"), server.indexId);
        writeIfNotEmpty(object, QStringLiteral("testResult"), server.testResult);
        if (object.contains(QStringLiteral("indexId")) && object.size() > 1) {
            array.append(object);
        }
    }
    return array;
}

bool isRuntimeStateKey(const QString& key)
{
    return key == QStringLiteral("systemProxySnapshot")
        || key == QStringLiteral("terminalProxySnapshot");
}

QString configBaseName(const QString& configPath)
{
    const QString baseName = QFileInfo(configPath).completeBaseName().trimmed();
    return baseName.isEmpty() ? QStringLiteral("songbird") : baseName;
}

} // namespace

namespace JsonConfigStateSerialization {

QString userStatePathFor(const QString& configPath)
{
    return QFileInfo(configPath).dir().filePath(
        QStringLiteral("%1.state.json").arg(configBaseName(configPath)));
}

QString runtimeStatePathFor(const QString& configPath, const QString& runtimeDirectory)
{
    if (runtimeDirectory.trimmed().isEmpty()) {
        return {};
    }
    // Hash of the absolute config path, so same-named configs in different
    // directories get different runtime state files. Case-folded on Windows
    // semantics: the same file reached through a differently-cased path is
    // still the same config there.
    QString identity = QDir::cleanPath(QFileInfo(configPath).absoluteFilePath());
#if defined(Q_OS_WIN)
    identity = identity.toLower();
#endif
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256)
            .toHex()
            .left(12));
    return QDir(runtimeDirectory).filePath(
        QStringLiteral("%1.%2.runtime-state.json").arg(configBaseName(configPath), hash));
}

QString legacyLocalStatePathFor(
    const QString& configPath,
    const QString& runtimeDirectory,
    bool runtimeDirectoryInjected,
    const QString& instanceKey)
{
    // A non-default instance has no legacy candidate. Its runtime
    // directory is runtime/<instance key>/, so the parent-directory
    // candidate below would be runtime/<base>.state.json -- inside the
    // default instance's runtime directory, where a same-named config's
    // state is another instance's data, not this one's history. The
    // whole-document legacy layout predates --config instances sharing a
    // machine, so only the default instance can own that file.
    if (!runtimeDirectoryInjected && !instanceKey.trimmed().isEmpty()) {
        return {};
    }
    if (runtimeDirectory.trimmed().isEmpty()) {
        return {};
    }
    // A build that kept the whole state document in the machine-local data
    // directory wrote `<local>/<base>.state.json`; the runtime directory is
    // `<local>/runtime`, so the legacy file is its parent directory's
    // companion. With an injected runtime directory (tests, backup staging)
    // the legacy file may instead sit directly in that directory. Either
    // candidate that is just the beside-config path again is no candidate.
    const QString fileName = QFileInfo(userStatePathFor(configPath)).fileName();
    const QString besideConfig =
        QDir::cleanPath(QFileInfo(userStatePathFor(configPath)).absoluteFilePath());
    QStringList candidates{QDir(runtimeDirectory).filePath(fileName)};
    // The parent-directory form only makes sense when the runtime directory
    // really is the `runtime` subdirectory of the local data directory;
    // with an arbitrary injected directory the parent is somebody else's
    // folder and must not be read. (A non-default instance's own directory
    // is runtime/<key>, whose parent is the runtime root -- excluded by
    // the instance-key gate above, never reaching here.)
    if (!runtimeDirectoryInjected
        || QFileInfo(runtimeDirectory).fileName() == QStringLiteral("runtime")) {
        candidates.append(QFileInfo(runtimeDirectory).dir().filePath(fileName));
    }
    for (const QString& candidate : candidates) {
        if (QDir::cleanPath(QFileInfo(candidate).absoluteFilePath()) != besideConfig
            && QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

void readUserState(const QJsonObject& root, Config& config)
{
    const QJsonObject ui = readObject(root, QStringLiteral("ui"));
    if (!ui.isEmpty()) {
        config.ui().mainLocationX = readInt(ui, QStringLiteral("mainLocationX"), config.ui().mainLocationX);
        config.ui().mainLocationY = readInt(ui, QStringLiteral("mainLocationY"), config.ui().mainLocationY);
        config.ui().mainSizeWidth = readInt(ui, QStringLiteral("mainSizeWidth"), config.ui().mainSizeWidth);
        config.ui().mainSizeHeight = readInt(ui, QStringLiteral("mainSizeHeight"), config.ui().mainSizeHeight);
        config.ui().mainMaximized = readBool(ui, QStringLiteral("mainMaximized"), config.ui().mainMaximized);
        if (ui.contains(QStringLiteral("mainServerSortColumn"))) {
            config.ui().mainServerSortColumn = readInt(ui, QStringLiteral("mainServerSortColumn"), -1);
            config.ui().mainServerSortOrder = readInt(ui, QStringLiteral("mainServerSortOrder"), 0);
            if (config.ui().mainServerSortColumn < 0) {
                config.ui().mainServerSortColumn = -1;
                config.ui().mainServerSortOrder = 0;
            }
        }
        if (ui.contains(QStringLiteral("mainSelectedSubscriptionId"))) {
            config.ui().mainSelectedSubId = readString(ui, QStringLiteral("mainSelectedSubscriptionId"));
        }
        config.ui().mainGroupByLocation =
            readBool(ui, QStringLiteral("mainGroupByLocation"), config.ui().mainGroupByLocation);
        if (ui.contains(QStringLiteral("mainSelectedLocationId"))) {
            config.ui().mainSelectedLocationId = readString(ui, QStringLiteral("mainSelectedLocationId"));
        }
        config.ui().autoSwitchInGroup =
            readBool(ui, QStringLiteral("autoSwitchInGroup"), config.ui().autoSwitchInGroup);
        if (ui.contains(QStringLiteral("activeLocationGroupId"))) {
            // Migrated on load: a legacy OTHER target (any case) is dropped -- OTHER is never a
            // group -- and a known id is canonicalised, so every restore path starts from a
            // target the session would actually run as a group.
            config.ui().activeLocationGroupId =
                LocationCatalog::groupTargetId(readString(ui, QStringLiteral("activeLocationGroupId")));
        }
        config.ui().mainServerLogSplitPercent =
            readInt(ui, QStringLiteral("mainServerLogSplitPercent"), config.ui().mainServerLogSplitPercent);
        config.ui().mainServerQrSplitPercent =
            readInt(ui, QStringLiteral("mainServerQrSplitPercent"), config.ui().mainServerQrSplitPercent);
        config.ui().mainQrPreviewVisible =
            readBool(ui, QStringLiteral("mainQrPreviewVisible"), config.ui().mainQrPreviewVisible);
        config.ui().mainLogPanelVisible =
            readBool(ui, QStringLiteral("mainLogPanelVisible"), config.ui().mainLogPanelVisible);
        config.ui().mainDiagnosticsTab =
            qBound(0, readInt(ui, QStringLiteral("mainDiagnosticsTab"), config.ui().mainDiagnosticsTab), 1);
        config.ui().mainProxyEnabled =
            readBool(ui, QStringLiteral("mainProxyEnabled"), config.ui().mainProxyEnabled);
        config.ui().terminalProxyEnabled =
            readBool(ui, QStringLiteral("terminalProxyEnabled"), config.ui().terminalProxyEnabled);
        config.ui().showRealtimeTraffic =
            readBool(ui, QStringLiteral("showRealtimeTraffic"), config.ui().showRealtimeTraffic);
        config.ui().logToFileEnabled =
            readBool(ui, QStringLiteral("logToFileEnabled"), config.ui().logToFileEnabled);
        config.ui().autoBackupConfig =
            readBool(ui, QStringLiteral("autoBackupConfig"), config.ui().autoBackupConfig);
        config.ui().autoBackupCount = clampedAutoBackupCount(
            readInt(ui, QStringLiteral("autoBackupCount"), config.ui().autoBackupCount));
        config.ui().coreSetupPromptShown =
            readBool(ui, QStringLiteral("coreSetupPromptShown"), config.ui().coreSetupPromptShown);
        config.ui().udpRelayNoticeShown =
            readBool(ui, QStringLiteral("udpRelayNoticeShown"), config.ui().udpRelayNoticeShown);
        if (ui.contains(QStringLiteral("pendingAppUpdateVersion"))) {
            config.ui().pendingAppUpdateVersion =
                readString(ui, QStringLiteral("pendingAppUpdateVersion"));
        }
        config.ui().pendingAppUpdateStartedAtMs = readInt64(
            ui, QStringLiteral("pendingAppUpdateStartedAtMs"), config.ui().pendingAppUpdateStartedAtMs);

        const QJsonObject mainColumnWidths = readObject(ui, QStringLiteral("mainColumnWidths"));
        for (auto it = mainColumnWidths.constBegin(); it != mainColumnWidths.constEnd(); ++it) {
            if (!it.value().isDouble()) {
                continue;
            }

            const int width = it.value().toInt();
            if (width > 0) {
                config.ui().mainColumnWidths.insert(it.key(), width);
            }
        }
    }

    const QJsonArray serverStates = readArray(root, QStringLiteral("serverStates"));
    for (const QJsonValue& value : serverStates) {
        if (!value.isObject()) {
            continue;
        }

        const QJsonObject object = value.toObject();
        const QString indexId = readString(object, QStringLiteral("indexId"));
        if (indexId.trimmed().isEmpty()) {
            continue;
        }

        for (VmessItem& server : config.collection().servers) {
            if (server.indexId != indexId) {
                continue;
            }

            if (object.contains(QStringLiteral("locationOverride"))) {
                // Not validated against the catalog here: persistence is a dumb copy, and the
                // catalog's own normalize-at-read (LocationCatalog::resolvedLocationId) is what
                // keeps a stale or hand-edited value from hiding the node from every item.
                server.locationOverride = readString(object, QStringLiteral("locationOverride"));
            }
            server.favorite = readBool(object, QStringLiteral("favorite"), false);
            break;
        }
    }
}

void readRuntimeState(const QJsonObject& root, Config& config)
{
    // Only keys actually present override: the repository reads the legacy
    // beside-config document first and the runtime document second, and an
    // absent key in the newer document must not erase a value the legacy
    // document still carries before the first split save has run.
    if (root.contains(QStringLiteral("systemProxySnapshot"))) {
        config.systemProxySnapshot() = fromSystemProxySnapshotObject(
            readObject(root, QStringLiteral("systemProxySnapshot")));
    }
    if (root.contains(QStringLiteral("terminalProxySnapshot"))) {
        config.terminalProxySnapshot() = fromTerminalProxySnapshotObject(
            readObject(root, QStringLiteral("terminalProxySnapshot")));
    }

    const QJsonArray serverStates = readArray(root, QStringLiteral("serverStates"));
    for (const QJsonValue& value : serverStates) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject object = value.toObject();
        if (!object.contains(QStringLiteral("testResult"))) {
            continue;
        }
        const QString indexId = readString(object, QStringLiteral("indexId"));
        if (indexId.trimmed().isEmpty()) {
            continue;
        }
        for (VmessItem& server : config.collection().servers) {
            if (server.indexId == indexId) {
                server.testResult = readString(object, QStringLiteral("testResult"));
                break;
            }
        }
    }
}

void read(const QJsonObject& root, Config& config)
{
    readUserState(root, config);
    readRuntimeState(root, config);
}

void writeUserState(QJsonObject& root, const Config& config)
{
    root = QJsonObject();

    const QJsonObject ui = toUiStateObject(config);
    writeObjectIfNotEmpty(root, QStringLiteral("ui"), ui);

    const QJsonArray serverStates = toUserServerStateArray(config.collection().servers);
    writeArrayIfNotEmpty(root, QStringLiteral("serverStates"), serverStates);
}

void writeRuntimeState(QJsonObject& root, const Config& config)
{
    root = QJsonObject();

    const QJsonArray serverStates = toRuntimeServerStateArray(config.collection().servers);
    writeArrayIfNotEmpty(root, QStringLiteral("serverStates"), serverStates);

    // Written last, and only when capture() actually ran: an invalid snapshot must leave no key
    // behind, so a config that never touched the proxy stays byte-identical to one written by a
    // build that predates this field.
    if (config.systemProxySnapshot().valid) {
        root.insert(QStringLiteral("systemProxySnapshot"),
                    toSystemProxySnapshotObject(config.systemProxySnapshot()));
    }
    if (config.terminalProxySnapshot().valid) {
        root.insert(QStringLiteral("terminalProxySnapshot"),
                    toTerminalProxySnapshotObject(config.terminalProxySnapshot()));
    }
}

void write(QJsonObject& root, const Config& config)
{
    QJsonObject userRoot;
    QJsonObject runtimeRoot;
    writeUserState(userRoot, config);
    writeRuntimeState(runtimeRoot, config);
    root = mergeDocuments(userRoot, runtimeRoot);
}

void splitDocument(const QJsonObject& root, QJsonObject* userRoot, QJsonObject* runtimeRoot)
{
    QJsonObject user;
    QJsonObject runtime;
    for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
        if (isRuntimeStateKey(it.key())) {
            runtime.insert(it.key(), it.value());
        } else if (it.key() != QStringLiteral("serverStates")) {
            user.insert(it.key(), it.value());
        }
    }

    QJsonArray userStates;
    QJsonArray runtimeStates;
    for (const QJsonValue& value : readArray(root, QStringLiteral("serverStates"))) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject object = value.toObject();
        QJsonObject userObject;
        QJsonObject runtimeObject;
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            if (it.key() == QStringLiteral("testResult")) {
                runtimeObject.insert(it.key(), it.value());
            } else {
                userObject.insert(it.key(), it.value());
            }
        }
        if (userObject.contains(QStringLiteral("indexId")) && userObject.size() > 1) {
            userStates.append(userObject);
        }
        if (runtimeObject.size() == 1 && userObject.contains(QStringLiteral("indexId"))) {
            runtimeObject.insert(QStringLiteral("indexId"),
                                 userObject.value(QStringLiteral("indexId")));
        }
        if (runtimeObject.contains(QStringLiteral("indexId")) && runtimeObject.size() > 1) {
            runtimeStates.append(runtimeObject);
        }
    }
    writeArrayIfNotEmpty(user, QStringLiteral("serverStates"), userStates);
    writeArrayIfNotEmpty(runtime, QStringLiteral("serverStates"), runtimeStates);

    if (userRoot != nullptr) {
        *userRoot = user;
    }
    if (runtimeRoot != nullptr) {
        *runtimeRoot = runtime;
    }
}

QJsonObject mergeDocuments(const QJsonObject& userRoot, const QJsonObject& runtimeRoot)
{
    QJsonObject merged = userRoot;
    for (auto it = runtimeRoot.constBegin(); it != runtimeRoot.constEnd(); ++it) {
        if (it.key() == QStringLiteral("serverStates")
            || it.key() == QStringLiteral("ui")) {
            continue;
        }
        merged.insert(it.key(), it.value());
    }

    QMap<QString, QJsonObject> statesById;
    QStringList order;
    const auto collect = [&statesById, &order](const QJsonArray& states) {
        for (const QJsonValue& value : states) {
            if (!value.isObject()) {
                continue;
            }
            const QJsonObject object = value.toObject();
            const QString indexId = object.value(QStringLiteral("indexId")).toString();
            if (indexId.trimmed().isEmpty()) {
                continue;
            }
            if (!statesById.contains(indexId)) {
                order.append(indexId);
                statesById.insert(indexId, object);
                continue;
            }
            QJsonObject combined = statesById.value(indexId);
            for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
                combined.insert(it.key(), it.value());
            }
            statesById.insert(indexId, combined);
        }
    };
    collect(readArray(userRoot, QStringLiteral("serverStates")));
    collect(readArray(runtimeRoot, QStringLiteral("serverStates")));

    QJsonArray states;
    for (const QString& indexId : order) {
        const QJsonObject object = statesById.value(indexId);
        if (object.size() > 1) {
            states.append(object);
        }
    }
    if (states.isEmpty()) {
        merged.remove(QStringLiteral("serverStates"));
    } else {
        merged.insert(QStringLiteral("serverStates"), states);
    }
    return merged;
}

} // namespace JsonConfigStateSerialization
