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

#include "common/JsonFile.h"

namespace {

// The state-only fields a backup carries inside the merged primary document. These lists are
// the round-trip contract between mergeStateIntoPrimary and extractStateFromMergedRoot, and
// they must cover everything the state file writes (JsonConfigStateSerialization): a field
// missing here is silently lost on backup/restore, which is how favorite, locationOverride,
// systemProxySnapshot and several ui keys used to disappear. Add a new state field here in
// the same change that adds it to the state file. healthStrip is deliberately absent:
// nothing collects health history in normal runtime yet, so there is nothing to carry.
const QStringList& stateUiKeys()
{
    static const QStringList keys = {
        QStringLiteral("mainLocationX"),
        QStringLiteral("mainLocationY"),
        QStringLiteral("mainSizeWidth"),
        QStringLiteral("mainSizeHeight"),
        QStringLiteral("mainServerSortColumn"),
        QStringLiteral("mainServerSortOrder"),
        QStringLiteral("mainSelectedSubscriptionId"),
        QStringLiteral("mainGroupByLocation"),
        QStringLiteral("mainSelectedLocationId"),
        QStringLiteral("autoSwitchInGroup"),
        QStringLiteral("activeLocationGroupId"),
        QStringLiteral("settingsRoutingRuleTabKey"),
        QStringLiteral("mainServerLogSplitPercent"),
        QStringLiteral("mainServerQrSplitPercent"),
        QStringLiteral("mainQrPreviewVisible"),
        QStringLiteral("mainProxyEnabled"),
        QStringLiteral("coreSetupPromptShown"),
        QStringLiteral("udpRelayNoticeShown"),
        QStringLiteral("mainColumnWidths")
    };
    return keys;
}

const QStringList& serverStateKeys()
{
    static const QStringList keys = {
        QStringLiteral("testResult"),
        QStringLiteral("locationOverride"),
        QStringLiteral("favorite")
    };
    return keys;
}

} // namespace

QString ConfigBackupStateDocument::stateConfigPathFor(const QString& configPath,
                                                      const QString& localDataDirectory)
{
    const QFileInfo fileInfo(configPath);
    const QString baseName = fileInfo.completeBaseName().trimmed().isEmpty()
        ? QStringLiteral("songbird")
        : fileInfo.completeBaseName();
    const QString stateFileName = QStringLiteral("%1.state.json").arg(baseName);
    if (localDataDirectory.trimmed().isEmpty()) {
        // No machine-local directory on this platform: keep the historical companion location
        // beside the primary config so session state is still written somewhere.
        return fileInfo.dir().filePath(stateFileName);
    }
    return QDir(localDataDirectory).filePath(stateFileName);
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
    // Every state ui key rides into the backup, known or not: extraction decides what comes
    // back out, and a key this build does not know is still recoverable from the backup file
    // instead of being dropped at backup time.
    if (stateRoot.contains(QStringLiteral("ui")) && stateRoot.value(QStringLiteral("ui")).isObject()) {
        QJsonObject ui = primaryRoot.value(QStringLiteral("ui")).toObject();
        const QJsonObject stateUi = stateRoot.value(QStringLiteral("ui")).toObject();
        for (auto it = stateUi.constBegin(); it != stateUi.constEnd(); ++it) {
            ui.insert(it.key(), it.value());
        }
        if (!ui.isEmpty()) {
            primaryRoot.insert(QStringLiteral("ui"), ui);
        }
    }

    // The snapshot is not a primary field, so it rides at the root of the merged document and
    // extraction takes it back out; without this a restore silently dropped the captured
    // system proxy settings the teardown path needs.
    if (stateRoot.value(QStringLiteral("systemProxySnapshot")).isObject()) {
        primaryRoot.insert(QStringLiteral("systemProxySnapshot"),
                           stateRoot.value(QStringLiteral("systemProxySnapshot")));
    }

    const QJsonArray serverStates = stateRoot.value(QStringLiteral("serverStates")).toArray();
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

            for (const QString& key : serverStateKeys()) {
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
    QJsonObject stateRoot;

    if (primaryRoot.contains(QStringLiteral("ui")) && primaryRoot.value(QStringLiteral("ui")).isObject()) {
        QJsonObject ui = primaryRoot.value(QStringLiteral("ui")).toObject();
        QJsonObject stateUi;
        for (const QString& key : stateUiKeys()) {
            if (ui.contains(key)) {
                stateUi.insert(key, ui.take(key));
            }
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

    // A backup written before the snapshot was carried has no such key and simply restores
    // without one; a non-object value is not a snapshot and is dropped rather than left in
    // the primary document, where it was never a field.
    if (primaryRoot.contains(QStringLiteral("systemProxySnapshot"))) {
        const QJsonValue snapshot = primaryRoot.take(QStringLiteral("systemProxySnapshot"));
        if (snapshot.isObject()) {
            stateRoot.insert(QStringLiteral("systemProxySnapshot"), snapshot);
        }
    }

    return stateRoot;
}
