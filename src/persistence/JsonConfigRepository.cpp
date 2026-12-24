#include "persistence/JsonConfigRepository.h"

#include <algorithm>
#include <utility>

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
#include <QMutexLocker>
#include <QStringList>
#include <QUuid>

#include "common/AppPaths.h"
#include "common/JsonFile.h"
#include "common/JsonThreeWayMerge.h"
#include "common/LocalInboundPorts.h"
#include "persistence/CachingSecretStore.h"
#include "persistence/JsonConfigRootSerialization.h"
#include "persistence/JsonConfigSerialization.h"
#include "persistence/JsonConfigStateSerialization.h"
#include "persistence/SecretFieldCodec.h"
#include "platform/SecretStoreFactory.h"
// The backup fallback uses ConfigBackupService, included here in the .cpp only: the
// service's header does not include this header, so the include graph stays acyclic
// (the service itself builds a repository only when writing a backup).
#include "services/ConfigBackupService.h"

namespace {

// Turns a JsonFile::WriteResult failure into a message that names both the file
// and the step, so a caller reporting lastSaveError() can say which of the files
// failed and why instead of just "save failed".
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

// Whether a backup file at least parses as a JSON object. restoreFromPath re-checks this
// itself; the repository checks first so the corrupt primary is only preserved once a
// backup is actually going to be attempted.
bool backupFileParsesAsObject(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    return QJsonDocument::fromJson(file.readAll()).isObject();
}

// Copies the corrupt primary aside before an automatic restore overwrites it, matching the
// state file's ".corrupt-<uuid>" preservation on save. Returns the copy's path,
// or empty when the copy could not be made -- in which case the caller must not overwrite
// the primary at all: corrupt or not, it is still the only copy of whatever the user had.
QString preserveCorruptPrimaryConfig(const QString& configPath)
{
    const QString preservedPath = configPath + QStringLiteral(".corrupt-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    return QFile::copy(configPath, preservedPath) ? preservedPath : QString();
}

// One mutex for every repository instance in this process: the UI thread
// and background subscription workers save through different instances, and
// a file lock held by our own pid proves nothing between them.
QMutex& configSaveMutex()
{
    static QMutex mutex;
    return mutex;
}

} // namespace

JsonConfigRepository::JsonConfigRepository(QString configPath, QString runtimeStateDirectory)
    : JsonConfigRepository(std::move(configPath), createSecretStore(),
                           std::move(runtimeStateDirectory))
{
}

JsonConfigRepository::JsonConfigRepository(QString configPath,
                                           std::unique_ptr<const ISecretStore> secretStore,
                                           QString runtimeStateDirectory)
    : configPath_(std::move(configPath))
    , runtimeStateDirectory_(std::move(runtimeStateDirectory))
    // Wrapped so a credential is protected/decrypted by the platform store once per process
    // rather than on every save (see CachingSecretStore).
    , secretStore_(std::make_unique<CachingSecretStore>(std::move(secretStore)))
{
}

Config JsonConfigRepository::load()
{
    lastLoadError_.clear();
    lastLoadWarning_.clear();
    lastSecretStoreWarning_.clear();
    secretMigrationPending_ = false;
    schemaTooNew_ = false;
    loadedSchemaVersion_ = -1;
    preservedCorruptPrimaryPath_.clear();
    hasBasePrimaryDocument_ = false;
    hasBaseStateDocument_ = false;
    hasBaseRuntimeStateDocument_ = false;
    Config config = loadPrimaryConfig();
    if (!lastLoadError_.isEmpty()) {
        // The primary file is unreadable or unparseable: try the backups newest-first
        // before giving up with an empty config. A backup that loads is restored onto
        // the primary path and the load is retried, so the next start is normal again.
        const QString primaryLoadError = lastLoadError_;
        const QString restoredBackup = restoreNewestUsableBackup();
        if (restoredBackup.isEmpty()) {
            lastLoadError_ = primaryLoadError;
            return {};
        }
        lastLoadError_.clear();
        config = loadPrimaryConfig();
        if (!lastLoadError_.isEmpty()) {
            // The restored file itself does not load: that error describes the file now
            // on disk, so it is kept instead of the primary's.
            return {};
        }
        const QString restoreNote = preservedCorruptPrimaryPath_.isEmpty()
            ? QCoreApplication::translate(
                  "JsonConfigRepository",
                  "Configuration file was corrupt; restored from backup %1.")
                  .arg(QDir::toNativeSeparators(restoredBackup))
            : QCoreApplication::translate(
                  "JsonConfigRepository",
                  "Configuration file was corrupt; restored from backup %1. The corrupt file was preserved as %2.")
                  .arg(QDir::toNativeSeparators(restoredBackup),
                       QDir::toNativeSeparators(preservedCorruptPrimaryPath_));
        lastLoadWarning_ = lastLoadWarning_.isEmpty()
            ? restoreNote
            : restoreNote + QLatin1Char(' ') + lastLoadWarning_;
    }

    if (!loadStateInto(config)) {
        return {};
    }

    // A port override that no longer matches `localPort` is a leftover from an earlier run,
    // not a decision the user made. Dropping it here is
    // what stops a config that has since changed `localPort` from resolving the HTTP inbound and
    // the location probe off two different bases.
    LocalInboundPorts::clearStaleOverrides(config);

    // Bases are in place before the migration save below, so that save
    // merges against the document just loaded instead of overwriting
    // blindly.
    hasBasePrimaryDocument_ = true;
    hasBaseStateDocument_ = true;
    hasBaseRuntimeStateDocument_ = true;

    // Migration: legacy plaintext credentials found while a store is available
    // are re-saved protected. A failed re-save is not a failed load -- the
    // config in memory is complete -- but it is recorded, because the file
    // still holds plaintext. On a successful re-save, save() has already
    // recorded the encode outcome in lastSecretStoreWarning_, so nothing is
    // cleared here. A file from a newer build is never re-saved at all: save()
    // refuses it, and the refusal must not surface as a failed migration.
    if (secretMigrationPending_ && !schemaTooNew_) {
        secretMigrationPending_ = false;
        if (!save(config)) {
            lastSecretStoreWarning_ = QCoreApplication::translate(
                "JsonConfigRepository",
                "Stored proxy credentials could not be re-saved encrypted; they remain in plain text in the configuration file.");
        }
    }

    return config;
}

bool JsonConfigRepository::save(const Config& config)
{
    lastSaveError_.clear();

    // A config written by a newer build may carry fields this build does not know.
    // Saving would silently drop them, so the whole save is refused instead.
    if (schemaTooNew_) {
        lastSaveError_ = QCoreApplication::translate(
            "JsonConfigRepository",
            "Refusing to save the configuration file because it was written by a newer version of SongBird (schema version %1).")
            .arg(loadedSchemaVersion_);
        return false;
    }

    // Serialize the read-merge-write below across repository instances.
    // The mutex covers this process (UI thread versus background workers,
    // where a file lock held by our own pid proves nothing); the lock file
    // covers other processes. A lock that still cannot be taken after a
    // retry fails the save instead of writing unlocked: the merge reads
    // the disk copy and then replaces it, so an unlocked write can
    // interleave with another process doing the same and silently drop
    // whichever side landed first. The caller keeps its in-memory config
    // and the next save retries the whole thing.
    const QMutexLocker saveLocker(&configSaveMutex());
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
    // primary config. The one exception is the state split in
    // saveStateDocuments.
    QStringList failures;
    const JsonFile::WriteResult primaryResult = savePrimaryConfig(config);
    if (!primaryResult.ok) {
        failures.append(describeWriteFailure(
            QCoreApplication::translate("JsonConfigRepository", "configuration file"),
            configPath_,
            primaryResult.stage));
    }
    saveStateDocuments(config, &failures);

    lastSaveError_ = failures.join(QLatin1Char(' '));
    return failures.isEmpty();
}

bool JsonConfigRepository::saveState(const Config& config)
{
    lastSaveError_.clear();

    // Deliberately not gated on schemaTooNew_: that refusal protects unknown
    // primary fields from being dropped, and this write never touches the
    // primary. The pending app update marker in the user state must stay
    // writable (and clearable) even when the primary was written by a newer
    // build.
    const QMutexLocker saveLocker(&configSaveMutex());
    QLockFile lock(configPath_ + QStringLiteral(".lock"));
    lock.setStaleLockTime(10000);
    if (!lock.tryLock(1000) && !lock.tryLock(1000)
        && lock.error() == QLockFile::LockFailedError) {
        // Another process holds the lock: writing unlocked could interleave
        // with its read-merge-write, so fail and let the caller retry. A
        // lock file that cannot even be created (a read-only portable
        // folder) is different: refusing then would defeat the point of a
        // state-only write, which exists for exactly that folder, so the
        // write proceeds under the in-process mutex alone.
        lastSaveError_ = QCoreApplication::translate(
                             "JsonConfigRepository",
                             "Failed to lock the configuration file for saving: %1")
                             .arg(QDir::toNativeSeparators(configPath_));
        return false;
    }

    QStringList failures;
    saveStateDocuments(config, &failures);
    lastSaveError_ = failures.join(QLatin1Char(' '));
    return failures.isEmpty();
}

void JsonConfigRepository::saveStateDocuments(const Config& config, QStringList* failures)
{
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
        : saveStateDocument(runtimePath, runtimeStateRoot, &baseRuntimeStateDocument_,
                            &hasBaseRuntimeStateDocument_,
                            &lastRuntimeStateBytes_, &lastRuntimeStateStamp_);

    QJsonObject userStateRoot;
    JsonConfigStateSerialization::writeUserState(userStateRoot, config);
    const bool holdUserStateForLegacyRuntime =
        !runtimeStateResult.ok && legacyRuntimeStateAtRisk(baseStateDocument_);
    const JsonFile::WriteResult stateResult = holdUserStateForLegacyRuntime
        ? JsonFile::WriteResult{true, JsonFile::WriteFailureStage::None}
        : saveStateDocument(stateConfigPath(), userStateRoot, &baseStateDocument_,
                            &hasBaseStateDocument_,
                            &lastUserStateBytes_, &lastUserStateStamp_);

    if (!stateResult.ok) {
        failures->append(describeWriteFailure(
            QCoreApplication::translate("JsonConfigRepository", "configuration state file"),
            stateConfigPath(),
            stateResult.stage));
    }
    if (!runtimeStateResult.ok) {
        failures->append(describeWriteFailure(
            QCoreApplication::translate("JsonConfigRepository", "runtime state file"),
            runtimePath,
            runtimeStateResult.stage));
    }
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

QString JsonConfigRepository::lastSecretStoreWarning() const
{
    return lastSecretStoreWarning_;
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

QString JsonConfigRepository::legacyLocalStateConfigPath() const
{
    // A build that kept the whole state document in the machine-local data
    // directory wrote `<local>/<base>.state.json`; the runtime directory is
    // `<local>/runtime`, so the legacy file is its parent directory's
    // companion. With an injected runtime directory (tests, backup staging)
    // the legacy file may instead sit directly in that directory. Either
    // candidate that is just the beside-config path again is no candidate.
    const QString fileName = QFileInfo(stateConfigPath()).fileName();
    const QString runtimeDirectory = runtimeStateDirectory_.trimmed().isEmpty()
        ? AppPaths::runtimeDirectory()
        : runtimeStateDirectory_;
    if (runtimeDirectory.trimmed().isEmpty()) {
        return {};
    }
    const QString besideConfig = QDir::cleanPath(QFileInfo(stateConfigPath()).absoluteFilePath());
    QStringList candidates{QDir(runtimeDirectory).filePath(fileName)};
    // The parent-directory form only makes sense when the runtime directory
    // really is the `runtime` subdirectory of the local data directory;
    // with an arbitrary injected directory the parent is somebody else's
    // folder and must not be read.
    if (runtimeStateDirectory_.trimmed().isEmpty()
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

Config JsonConfigRepository::loadPrimaryConfig()
{
    QFile file(configPath_);
    if (!file.exists()) {
        basePrimaryDocument_ = QJsonObject();
        forgetPrimary();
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
        forgetPrimary();
        return {};
    }

    // Credentials are translated before the document is parsed: a protected
    // value must never reach the in-memory config still encrypted, and a
    // legacy plaintext value must be reported so load() can migrate it.
    QJsonObject root = document.object();

    // schemaVersion is written by every save but was never read: a config from a newer
    // build may carry fields this build does not know, which a save would silently
    // drop. Loading still works -- the known fields read the same -- but the file is
    // never overwritten, and the warning is recorded for the log panel.
    loadedSchemaVersion_ = root.value(QStringLiteral("schemaVersion")).toInt(-1);
    if (loadedSchemaVersion_ > JsonConfigRootSerialization::kSongBirdJsonConfigSchemaVersion) {
        schemaTooNew_ = true;
        const QString schemaWarning = QCoreApplication::translate(
            "JsonConfigRepository",
            "Configuration file was written by a newer version of SongBird (schema version %1); it will not be overwritten.")
            .arg(loadedSchemaVersion_);
        lastLoadWarning_ = lastLoadWarning_.isEmpty()
            ? schemaWarning
            : lastLoadWarning_ + QLatin1Char(' ') + schemaWarning;
    }

    forgetPrimary();
    const SecretFieldCodec::LoadReport secretReport =
        SecretFieldCodec::decodeSecrets(root, secretStore_.get());
    if (secretReport.secretDecryptFailed) {
        lastSecretStoreWarning_ = QCoreApplication::translate(
            "JsonConfigRepository",
            "Some stored proxy credentials could not be decrypted and were ignored. Re-enter the credentials for the affected servers or re-import them.");
    } else if (secretReport.storeUnavailable) {
        lastSecretStoreWarning_ = QCoreApplication::translate(
            "JsonConfigRepository",
            "No secret store is available on this platform, so proxy credentials are stored in plain text in the configuration file.");
    }
    // A decrypt failure forbids the migration: re-saving would write the
    // undecryptable value away as an empty field.
    secretMigrationPending_ = secretReport.legacyPlaintextSecretsFound && !secretReport.secretDecryptFailed;

    // The merge base is the decoded form: save() merges in plaintext space
    // and protects only the merged result, so a concurrent writer's
    // protected credentials are never compared against plaintext.
    basePrimaryDocument_ = root;

    // A cleanly decoded, fully protected file is a known baseline for the save skip. Legacy
    // plaintext (it must be migrated) and decrypt failures (the in-memory form is not what the
    // file holds) are not.
    if (!secretReport.legacyPlaintextSecretsFound && !secretReport.secretDecryptFailed) {
        rememberPrimary(root);
    } else {
        forgetPrimary();
    }

    return JsonConfigSerialization::parseConfig(root);
}

QString JsonConfigRepository::restoreNewestUsableBackup()
{
    const QString backupDirectory = ConfigBackupService::backupDirectoryPathFor(configPath_);
    if (backupDirectory.trimmed().isEmpty()) {
        return {};
    }

    QDir directory(backupDirectory);
    QFileInfoList backupFiles = directory.entryInfoList(
        QStringList{QStringLiteral("songbird_*.json")},
        QDir::Files | QDir::NoDotAndDotDot);
    // Newest first, same order the backup service prunes by: last modified, then name.
    std::sort(backupFiles.begin(), backupFiles.end(), [](const QFileInfo& left, const QFileInfo& right) {
        if (left.lastModified() == right.lastModified()) {
            return left.fileName() > right.fileName();
        }
        return left.lastModified() > right.lastModified();
    });

    // The backup service's directory argument is the runtime state
    // directory, matching this repository's own: a restore must re-split
    // state into the same runtime file this load will read back.
    ConfigBackupService backupService(configPath_, runtimeStateDirectory_);
    for (const QFileInfo& backupFile : backupFiles) {
        if (!backupFileParsesAsObject(backupFile.absoluteFilePath())) {
            continue;
        }
        // Preserve the corrupt primary exactly once, just before the first restore attempt:
        // preserving before knowing any backup is usable would leave a fresh copy on every
        // start for as long as the primary stays corrupt with no usable backup. When the
        // copy cannot be made the restore is abandoned instead of destroying the only copy.
        if (preservedCorruptPrimaryPath_.isEmpty()) {
            preservedCorruptPrimaryPath_ = preserveCorruptPrimaryConfig(configPath_);
            if (preservedCorruptPrimaryPath_.isEmpty()) {
                return {};
            }
        }
        if (backupService.restoreFromPath(backupFile.absoluteFilePath()).success) {
            return backupFile.absoluteFilePath();
        }
    }
    return {};
}

bool JsonConfigRepository::loadStateInto(Config& config)
{
    baseRuntimeStateDocument_ = readStateDocument(runtimeStateConfigPath(), true);
    if (QFileInfo::exists(stateConfigPath())) {
        baseStateDocument_ = readStateDocument(stateConfigPath(), false);
    } else {
        // No beside-config user state yet: a whole-document state file in
        // the local data directory (the layout that kept all session state
        // machine-local) is the legacy source, read once here and re-split
        // by the first save. Once the beside-config file exists it wins
        // outright, so the stale legacy copy can never resurrect values
        // the split files have since dropped.
        const QString legacyPath = legacyLocalStateConfigPath();
        baseStateDocument_ = legacyPath.isEmpty()
            ? QJsonObject()
            : readStateDocument(legacyPath, false);
    }

    // Legacy first, runtime second: an older build wrote the runtime fields
    // into the beside-config (or local whole-document) file, and those
    // values are still the only copy until the first split save. The
    // runtime document then wins field by field wherever it carries a
    // value.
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
    if (!file.exists()) {
        return {};
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString warning = QCoreApplication::translate("JsonConfigRepository", "The configuration state file could not be read: %1. The original system proxy settings may not be recoverable.")
                                    .arg(QDir::toNativeSeparators(path));
        lastLoadWarning_ = lastLoadWarning_.isEmpty()
            ? warning
            : QStringLiteral("%1 %2").arg(lastLoadWarning_, warning);
        return {};
    }

    const QByteArray payload = file.readAll();
    const bool readFailed = file.error() != QFileDevice::NoError;
    file.close();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (!readFailed && parseError.error == QJsonParseError::NoError && document.isObject()) {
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

    // The logical form, before credentials are protected: the stored bytes
    // change on every save when the store re-protects with fresh randomness,
    // so only the plaintext form is a stable comparison for the skip below
    // and for the three-way merge.
    const QJsonObject plaintextRoot = root;

    // Nothing changed since this repository last loaded or wrote the file, and nobody else has
    // written it since: done, before a single credential is protected or a byte is read. The
    // secret-store warning from that load/save still describes the file, so it is kept.
    if (!lastPrimaryPlaintext_.isEmpty() && plaintextRoot == lastPrimaryPlaintext_
        && stampOf(configPath_) == lastPrimaryStamp_) {
        // The caller's document is still the merge base for the next save.
        basePrimaryDocument_ = plaintextRoot;
        hasBasePrimaryDocument_ = true;
        return {true, JsonFile::WriteFailureStage::None};
    }

    const QFileInfo fileInfo(configPath_);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return {false, JsonFile::WriteFailureStage::Open};
    }

    // Merge in plaintext space. The disk copy is decoded first: comparing
    // its protected credentials against the plaintext base and caller
    // document would read every credential as changed by both sides. A
    // disk copy whose credentials cannot be decoded is not merged at all
    // -- its decoded form has holes where the credentials were, and
    // merging against it could pick a hole over a real value; the
    // caller's document is written as before, and the decrypt failure has
    // already been reported at load.
    QJsonObject merged = plaintextRoot;
    QJsonObject onDisk;
    bool diskIsCurrent = false;
    if (readDocumentOnDisk(configPath_, &onDisk)) {
        const SecretFieldCodec::LoadReport diskReport =
            SecretFieldCodec::decodeSecrets(onDisk, secretStore_.get());
        if (!diskReport.secretDecryptFailed) {
            if (hasBasePrimaryDocument_ && onDisk != basePrimaryDocument_) {
                merged = JsonThreeWayMerge::mergeDocument(
                    basePrimaryDocument_, plaintextRoot, onDisk);
            }
            // The stored bytes are not comparable (a store that re-protects
            // with fresh randomness produces different bytes on every save),
            // so equality is decided on the decoded form: if the merged
            // document is what the disk already holds, there is nothing to
            // write. Legacy plaintext on disk is never skipped -- it still
            // needs its migration to protected form.
            diskIsCurrent = merged == onDisk && !diskReport.legacyPlaintextSecretsFound;
        }
    }

    // Credentials are protected on the way out. A value that cannot be
    // protected stays plaintext and is reported -- dropping it would lose the
    // credential, and failing the save would lose the whole config.
    QJsonObject storedRoot = merged;
    const SecretFieldCodec::SaveReport secretReport =
        SecretFieldCodec::encodeSecrets(storedRoot, secretStore_.get());
    if (secretReport.secretProtectFailed) {
        lastSecretStoreWarning_ = QCoreApplication::translate(
            "JsonConfigRepository",
            "Some proxy credentials could not be encrypted and are stored in plain text in the configuration file.");
    } else if (secretReport.storeUnavailable) {
        lastSecretStoreWarning_ = QCoreApplication::translate(
            "JsonConfigRepository",
            "No secret store is available on this platform, so proxy credentials are stored in plain text in the configuration file.");
    } else {
        lastSecretStoreWarning_.clear();
    }

    if (diskIsCurrent) {
        basePrimaryDocument_ = plaintextRoot;
        hasBasePrimaryDocument_ = true;
        // A value that stayed plaintext (no store, or protect failed) is
        // retried by the next save, which the skip above would otherwise
        // prevent.
        if (!secretReport.secretProtectFailed && !secretReport.storeUnavailable) {
            rememberPrimary(plaintextRoot);
        } else {
            forgetPrimary();
        }
        return {true, JsonFile::WriteFailureStage::None};
    }

    const QJsonDocument document(storedRoot);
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
        basePrimaryDocument_ = plaintextRoot;
        hasBasePrimaryDocument_ = true;
    }
    if (result.ok && !secretReport.secretProtectFailed && !secretReport.storeUnavailable) {
        rememberPrimary(plaintextRoot);
    } else {
        forgetPrimary();
    }
    return result;
}

JsonConfigRepository::FileStamp JsonConfigRepository::stampOf(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists()) {
        return {};
    }
    return FileStamp{true, info.size(), info.lastModified().toMSecsSinceEpoch()};
}

void JsonConfigRepository::rememberPrimary(const QJsonObject& plaintextRoot)
{
    lastPrimaryPlaintext_ = plaintextRoot;
    lastPrimaryStamp_ = stampOf(configPath_);
    if (!lastPrimaryStamp_.valid) {
        forgetPrimary();
    }
}

void JsonConfigRepository::forgetPrimary()
{
    lastPrimaryPlaintext_ = QJsonObject();
    lastPrimaryStamp_ = FileStamp{};
}

JsonFile::WriteResult JsonConfigRepository::saveStateDocument(
    const QString& path,
    const QJsonObject& root,
    QJsonObject* baseDocument,
    bool* hasBaseDocument,
    QByteArray* lastBytes,
    FileStamp* lastStamp)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return {false, JsonFile::WriteFailureStage::Open};
    }

    QJsonObject merged = root;
    QJsonObject onDisk;
    if (*hasBaseDocument && readDocumentOnDisk(path, &onDisk)
        && onDisk != *baseDocument) {
        merged = JsonThreeWayMerge::mergeDocument(*baseDocument, root, onDisk);
    }

    // Same skip as the primary: the bytes this repository last wrote, still
    // on disk untouched, and the merge agrees they are current.
    const QByteArray bytes = merged.isEmpty()
        ? QByteArray()
        : QJsonDocument(merged).toJson(QJsonDocument::Compact);
    if (!bytes.isEmpty() && bytes == *lastBytes && stampOf(path) == *lastStamp) {
        *baseDocument = root;
        *hasBaseDocument = true;
        return {true, JsonFile::WriteFailureStage::None};
    }
    lastBytes->clear();
    *lastStamp = FileStamp{};

    // Preserve invalid state before replacement, even for a repository that
    // did not load it (a restore's authoritative save, say): the corrupt
    // file is still the only copy of whatever state the user had.
    if (QFileInfo::exists(path)) {
        QFile existing(path);
        if (!existing.open(QIODevice::ReadOnly)) {
            return {false, JsonFile::WriteFailureStage::Open};
        }
        const QByteArray existingBytes = existing.readAll();
        if (existing.error() != QFileDevice::NoError) {
            return {false, JsonFile::WriteFailureStage::Open};
        }
        existing.close();
        QJsonParseError error;
        const QJsonDocument previous = QJsonDocument::fromJson(existingBytes, &error);
        if (error.error != QJsonParseError::NoError || !previous.isObject()) {
            const QString backupPath = path + QStringLiteral(".corrupt-")
                + QUuid::createUuid().toString(QUuid::WithoutBraces);
            if (!QFile::copy(path, backupPath)) {
                return {false, JsonFile::WriteFailureStage::Commit};
            }
        }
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
        *hasBaseDocument = true;
        return {true, JsonFile::WriteFailureStage::None};
    }

    const JsonFile::WriteResult result = JsonFile::writeFileAtomically(path, bytes, QIODevice::Text);
    if (result.ok) {
        // The caller's document, not the merged one: see savePrimaryConfig.
        *baseDocument = root;
        *hasBaseDocument = true;
        *lastBytes = bytes;
        *lastStamp = stampOf(path);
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
