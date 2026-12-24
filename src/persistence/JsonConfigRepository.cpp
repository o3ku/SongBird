#include "persistence/JsonConfigRepository.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLockFile>
#include <QMutex>
#include <QStringList>

#include "common/AppPaths.h"
#include "common/JsonFile.h"
#include "common/JsonThreeWayMerge.h"
#include "common/LocalInboundPorts.h"
#include "persistence/JsonConfigSerialization.h"
#include "persistence/JsonConfigStateSerialization.h"

#include <utility>

namespace {

// Turns a JsonFile::WriteResult failure into a message that names both the file
// and the step, so a caller reporting lastSaveError() can say which of the two
// files failed and why instead of just "save failed".
QString describeWriteFailure(
    const QString& label,
    const QString& path,
    JsonFile::WriteFailureStage stage)
{
    const QString target = QDir::toNativeSeparators(path);

    // One complete sentence per step, rather than gluing a step verb and a noun phrase into a
    // shared "Failed to %1 %2: %3" template. Chinese word order puts the verb and its object the
    // other way round ("打开配置文件失败"), which swapping parameters cannot express -- the whole
    // sentence has to be translatable, so each step gets its own source string.
    switch (stage) {
    case JsonFile::WriteFailureStage::Open:
        return QCoreApplication::translate("JsonConfigRepository", "Failed to open %1: %2").arg(label, target);
    case JsonFile::WriteFailureStage::Commit:
        return QCoreApplication::translate("JsonConfigRepository", "Failed to commit %1: %2").arg(label, target);
    case JsonFile::WriteFailureStage::Write:
    case JsonFile::WriteFailureStage::None:
        break;
    }

    return QCoreApplication::translate("JsonConfigRepository", "Failed to write %1: %2").arg(label, target);
}

// True when the beside-config document this instance loaded still carries
// runtime fields in the legacy whole-document form. Those fields leave
// the beside-config file on the first split save, so that save must not
// commit the user document until the runtime document is safely written:
// if the runtime write failed after the user write had already dropped
// the legacy copy, the proxy snapshots and test results would exist in
// neither file.
bool legacyRuntimeStateAtRisk(const QJsonObject& loadedUserDocument)
{
    if (loadedUserDocument.contains(QStringLiteral("systemProxySnapshot"))
        || loadedUserDocument.contains(QStringLiteral("terminalProxySnapshot"))) {
        return true;
    }
    const QJsonArray serverStates =
        loadedUserDocument.value(QStringLiteral("serverStates")).toArray();
    for (const QJsonValue& value : serverStates) {
        if (value.toObject().contains(QStringLiteral("testResult"))) {
            return true;
        }
    }
    return false;
}

} // namespace

JsonConfigRepository::JsonConfigRepository(QString configPath, QString runtimeStateDirectory)
    : configPath_(std::move(configPath))
    , runtimeStateDirectory_(std::move(runtimeStateDirectory))
{
}

Config JsonConfigRepository::load()
{
    lastLoadError_.clear();
    lastLoadWarning_.clear();
    hasBaseDocuments_ = false;
    Config config = loadPrimaryConfig();
    if (!lastLoadError_.isEmpty()) {
        return {};
    }

    if (!loadStateInto(config)) {
        return {};
    }

    // A port override that no longer matches `localPort` is a leftover from an earlier run,
    // not a decision the user made. Dropping it here is
    // what stops a config that has since changed `localPort` from resolving the HTTP inbound and
    // the location probe off two different bases.
    LocalInboundPorts::clearStaleOverrides(config);

    hasBaseDocuments_ = true;
    return config;
}

bool JsonConfigRepository::save(const Config& config)
{
    lastSaveError_.clear();

    // Serialize the read-merge-write below across repository instances.
    // The mutex covers this process (UI thread versus background workers,
    // where a file lock held by our own pid proves nothing); the lock file
    // covers other processes. A lock that still cannot be taken after a
    // retry fails the save instead of writing unlocked: the merge reads
    // the disk copy and then replaces it, so an unlocked write can
    // interleave with another process doing the same and silently drop
    // whichever side landed first. The caller keeps its in-memory config
    // and the next save retries the whole thing.
    static QMutex saveMutex;
    const QMutexLocker saveLocker(&saveMutex);
    const QFileInfo configFileInfo(configPath_);
    if (!configFileInfo.dir().exists()) {
        QDir().mkpath(configFileInfo.dir().absolutePath());
    }
    QLockFile lock(configPath_ + QStringLiteral(".lock"));
    lock.setStaleLockTime(10000);
    if (!lock.tryLock(1000) && !lock.tryLock(1000)) {
        lastSaveError_ = QCoreApplication::translate(
                             "JsonConfigRepository",
                             "Failed to lock the configuration file for saving: %1")
                             .arg(QDir::toNativeSeparators(configPath_));
        return false;
    }

    // Write every file even if one fails, so a state-file problem never hides
    // that the primary config was persisted (or vice versa). The return value
    // stays a single boolean, but lastSaveError() records which write failed --
    // without it a state-file failure was indistinguishable from losing the
    // primary config. The one exception is the state split below.
    const JsonFile::WriteResult primaryResult = savePrimaryConfig(config);

    // Runtime state first, user state second. The reverse order lost data
    // during the legacy split: writing the user document drops the legacy
    // runtime fields from the beside-config file, so a runtime write that
    // then failed left the snapshots and test results in neither file.
    // Runtime-first is safe the other way round -- if the user write
    // fails, the legacy copy is still beside the config and the runtime
    // document already written wins on the next load, so the next save
    // simply retries the split. And when the runtime write does fail
    // while a legacy copy is still at risk, the user write is held back
    // entirely (its base document is left untouched, so the retry still
    // sees the legacy form) rather than committing the split halfway.
    // Once no legacy copy exists, a runtime failure no longer blocks the
    // user document: the old runtime file still holds the previous
    // values, and holding user data hostage to it would lose more.
    QJsonObject runtimeStateRoot;
    JsonConfigStateSerialization::writeRuntimeState(runtimeStateRoot, config);
    const QString runtimePath = runtimeStateConfigPath();
    const JsonFile::WriteResult runtimeStateResult = runtimePath.isEmpty()
        ? (runtimeStateRoot.isEmpty()
               ? JsonFile::WriteResult{true, JsonFile::WriteFailureStage::None}
               : JsonFile::WriteResult{false, JsonFile::WriteFailureStage::Open})
        : saveStateDocument(runtimePath, runtimeStateRoot, &baseRuntimeStateDocument_);

    QJsonObject userStateRoot;
    JsonConfigStateSerialization::writeUserState(userStateRoot, config);
    const bool holdUserStateForLegacyRuntime =
        !runtimeStateResult.ok && legacyRuntimeStateAtRisk(baseStateDocument_);
    const JsonFile::WriteResult stateResult = holdUserStateForLegacyRuntime
        ? JsonFile::WriteResult{true, JsonFile::WriteFailureStage::None}
        : saveStateDocument(stateConfigPath(), userStateRoot, &baseStateDocument_);

    QStringList failures;
    if (!primaryResult.ok) {
        failures.append(describeWriteFailure(
            QCoreApplication::translate("JsonConfigRepository", "configuration file"),
            configPath_,
            primaryResult.stage));
    }
    if (!stateResult.ok) {
        failures.append(describeWriteFailure(
            QCoreApplication::translate("JsonConfigRepository", "configuration state file"),
            stateConfigPath(),
            stateResult.stage));
    }
    if (!runtimeStateResult.ok) {
        failures.append(describeWriteFailure(
            QCoreApplication::translate("JsonConfigRepository", "runtime state file"),
            runtimePath,
            runtimeStateResult.stage));
    }

    lastSaveError_ = failures.join(QLatin1Char(' '));
    return failures.isEmpty();
}

QString JsonConfigRepository::configPath() const
{
    return configPath_;
}

QString JsonConfigRepository::lastLoadError() const
{
    return lastLoadError_;
}

QString JsonConfigRepository::lastLoadWarning() const
{
    return lastLoadWarning_;
}

QString JsonConfigRepository::lastSaveError() const
{
    return lastSaveError_;
}

QString JsonConfigRepository::stateConfigPath() const
{
    return JsonConfigStateSerialization::userStatePathFor(configPath_);
}

QString JsonConfigRepository::runtimeStateConfigPath() const
{
    const QString directory = runtimeStateDirectory_.trimmed().isEmpty()
        ? AppPaths::runtimeDirectory()
        : runtimeStateDirectory_;
    return JsonConfigStateSerialization::runtimeStatePathFor(configPath_, directory);
}

Config JsonConfigRepository::loadPrimaryConfig()
{
    QFile file(configPath_);
    if (!file.exists()) {
        basePrimaryDocument_ = QJsonObject();
        return JsonConfigSerialization::parseConfig(QJsonObject());
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        lastLoadError_ = QCoreApplication::translate("JsonConfigRepository", "Failed to open configuration file: %1")
                             .arg(QDir::toNativeSeparators(configPath_));
        return {};
    }

    const QByteArray payload = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        lastLoadError_ = parseError.error != QJsonParseError::NoError
            ? QCoreApplication::translate("JsonConfigRepository", "Failed to parse configuration file: %1 (offset %2: %3).")
                  .arg(QDir::toNativeSeparators(configPath_))
                  .arg(parseError.offset)
                  .arg(parseError.errorString())
            : QCoreApplication::translate("JsonConfigRepository", "Configuration file root must be a JSON object: %1")
                  .arg(QDir::toNativeSeparators(configPath_));
        return {};
    }

    basePrimaryDocument_ = document.object();
    return JsonConfigSerialization::parseConfig(document.object());
}

bool JsonConfigRepository::loadStateInto(Config& config)
{
    baseStateDocument_ = readStateDocument(stateConfigPath(), false);
    baseRuntimeStateDocument_ = readStateDocument(runtimeStateConfigPath(), true);

    // Legacy first, runtime second: an older build wrote the runtime fields
    // into the beside-config file, and those values are still the only copy
    // until the first split save. The runtime document then wins field by
    // field wherever it carries a value.
    JsonConfigStateSerialization::readRuntimeState(baseStateDocument_, config);
    JsonConfigStateSerialization::readUserState(baseStateDocument_, config);
    JsonConfigStateSerialization::readRuntimeState(baseRuntimeStateDocument_, config);
    return true;
}

QJsonObject JsonConfigRepository::readStateDocument(const QString& path, bool runtimeState)
{
    if (path.trimmed().isEmpty()) {
        return {};
    }
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    const QByteArray payload = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error == QJsonParseError::NoError && document.isObject()) {
        return document.object();
    }

    // Silently ignoring a corrupt state file once degraded proxy restore to
    // a forced clear with no trace of why. Set the file aside for inspection
    // and warn; the next save writes a fresh one.
    const QString backupPath = QStringLiteral("%1.corrupt-%2")
        .arg(path, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const bool moved = QFile::rename(path, backupPath);
    const QString warning = runtimeState
        ? QCoreApplication::translate(
              "JsonConfigRepository",
              "The runtime state file was corrupt and has been set aside: %1. "
              "Saved proxy state and test results were not restored.")
              .arg(QDir::toNativeSeparators(moved ? backupPath : path))
        : QCoreApplication::translate(
              "JsonConfigRepository",
              "The configuration state file was corrupt and has been set aside: %1. "
              "Saved interface state, favorites and location assignments were not restored.")
              .arg(QDir::toNativeSeparators(moved ? backupPath : path));
    lastLoadWarning_ = lastLoadWarning_.isEmpty()
        ? warning
        : QStringLiteral("%1 %2").arg(lastLoadWarning_, warning);
    return {};
}

JsonFile::WriteResult JsonConfigRepository::savePrimaryConfig(const Config& config)
{
    QJsonObject root;
    JsonConfigSerialization::applyConfig(root, config);

    const QFileInfo fileInfo(configPath_);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return {false, JsonFile::WriteFailureStage::Open};
    }

    QJsonObject merged = root;
    QJsonObject onDisk;
    if (hasBaseDocuments_ && readDocumentOnDisk(configPath_, &onDisk)
        && onDisk != basePrimaryDocument_) {
        merged = JsonThreeWayMerge::mergeDocument(basePrimaryDocument_, root, onDisk);
    }
    const QJsonDocument document(merged);
    const JsonFile::WriteResult result = JsonFile::writeFileAtomically(
        configPath_,
        document.toJson(QJsonDocument::Compact),
        QIODevice::Text);
    if (result.ok) {
        // The caller's document, not the merged one: see the base-document
        // comment in the header. Recording `merged` here preserved a
        // concurrent writer's changes for exactly one save, because the
        // caller's next root still carried its stale values and, against
        // a base equal to the disk copy, they read as a deliberate revert.
        basePrimaryDocument_ = root;
        hasBaseDocuments_ = true;
    }
    return result;
}

JsonFile::WriteResult JsonConfigRepository::saveStateDocument(
    const QString& path,
    const QJsonObject& root,
    QJsonObject* baseDocument)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return {false, JsonFile::WriteFailureStage::Open};
    }

    QJsonObject merged = root;
    QJsonObject onDisk;
    if (hasBaseDocuments_ && readDocumentOnDisk(path, &onDisk)
        && onDisk != *baseDocument) {
        merged = JsonThreeWayMerge::mergeDocument(*baseDocument, root, onDisk);
    }

    if (merged.isEmpty()) {
        // Removing a stale state file is part of committing this state, so a
        // failed removal is reported at the commit stage.
        if (QFileInfo::exists(path) && !QFile::remove(path)) {
            return {false, JsonFile::WriteFailureStage::Commit};
        }
        // The caller's document as the base, as in savePrimaryConfig: an
        // empty merged result can also mean the other writer deleted
        // everything this caller left untouched, and only the caller's
        // own root lets the next merge tell that apart from an addition.
        *baseDocument = root;
        return {true, JsonFile::WriteFailureStage::None};
    }

    const QJsonDocument document(merged);
    const JsonFile::WriteResult result = JsonFile::writeFileAtomically(
        path,
        document.toJson(QJsonDocument::Compact),
        QIODevice::Text);
    if (result.ok) {
        // The caller's document, not the merged one: see savePrimaryConfig.
        *baseDocument = root;
    }
    return result;
}

bool JsonConfigRepository::readDocumentOnDisk(const QString& path, QJsonObject* document) const
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    const QJsonDocument parsed = QJsonDocument::fromJson(file.readAll());
    if (!parsed.isObject()) {
        return false;
    }
    *document = parsed.object();
    return true;
}
