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

// The whole state document, embedded verbatim in the backup file.
//
// The merged ui/server fields below exist so a backup stays readable and an
// older build can still restore the parts it knows about, but they are a
// field whitelist and whitelists leak: favorite, locationOverride, the
// group-by-location and terminal-proxy switches and both proxy snapshots
// were silently dropped because nobody added them here when they were
// added to the state file. Embedding the document whole makes the backup
// carry every current and future state field by construction; extraction
// prefers it and only falls back to the whitelist for backups written
// before it existed.
const QString kEmbeddedStateKey = QStringLiteral("_songbirdStateDocument");

} // namespace

QString ConfigBackupStateDocument::stateConfigPathFor(const QString& configPath)
{
    return JsonConfigStateSerialization::userStatePathFor(configPath);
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
    const QString& runtimeDirectory)
{
    return JsonConfigStateSerialization::mergeDocuments(
        readJsonObject(stateConfigPathFor(configPath)),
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
    if (!stateRoot.isEmpty()) {
        primaryRoot.insert(kEmbeddedStateKey, stateRoot);
    }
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

            for (auto it = stateObject.constBegin(); it != stateObject.constEnd(); ++it) {
                if (it.key() != QStringLiteral("indexId")) {
                    server.insert(it.key(), it.value());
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
        const QStringList stateKeys = {
            QStringLiteral("mainLocationX"),
            QStringLiteral("mainLocationY"),
            QStringLiteral("mainSizeWidth"),
            QStringLiteral("mainSizeHeight"),
            QStringLiteral("mainServerSortColumn"),
            QStringLiteral("mainServerSortOrder"),
            QStringLiteral("mainSelectedSubscriptionId"),
            QStringLiteral("settingsRoutingRuleTabKey"),
            QStringLiteral("mainServerLogSplitPercent"),
            QStringLiteral("mainServerQrSplitPercent"),
            QStringLiteral("mainQrPreviewVisible"),
            QStringLiteral("mainProxyEnabled"),
            QStringLiteral("mainGroupByLocation"),
            QStringLiteral("mainSelectedLocationId"),
            QStringLiteral("autoSwitchInGroup"),
            QStringLiteral("terminalProxyEnabled"),
            QStringLiteral("coreSetupPromptShown"),
            QStringLiteral("mainColumnWidths")
        };
        for (const QString& key : stateKeys) {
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
            for (const QString& key : {QStringLiteral("testResult"),
                                       QStringLiteral("favorite"),
                                       QStringLiteral("locationOverride")}) {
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

    if (embeddedState.isEmpty()) {
        // Backup written before the embedded document existed: the
        // whitelist extraction above is all there is.
        return stateRoot;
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

    return embeddedState;
}
