#pragma once

#include <memory>

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "common/JsonFile.h"
#include "persistence/IConfigRepository.h"
#include "platform/ISecretStore.h"

// Three files: the primary config, the user state beside it
// (`<base>.state.json`: ui preferences, favorite, locationOverride -- data
// that travels with a portable config) and the runtime state in the local
// runtime directory (proxy snapshots, testResult -- machine-local session
// facts that must not travel with a synced portable folder). See
// JsonConfigStateSerialization for the classification. A whole-document
// state file an older build left in the local data directory is still read
// as a legacy source when no beside-config file exists yet; the first save
// re-splits it into the two files above.
//
// Deleting the runtime state file -- or the whole local runtime directory
// -- must not affect normal use: test results are remeasured, and a lost
// proxy snapshot only degrades the next restore from putting the user's
// previous proxy settings back to clearing the managed values (the
// ownership policy's existing no-snapshot fallback). Nothing user-made
// lives there.
//
// Saves are serialized (in-process mutex plus a lock file) and three-way
// merged against the document this instance loaded, so the UI thread and
// background subscription workers holding independent snapshots do not
// revert each other's changes. Credentials in the primary file are
// protected through the platform secret store on the way out and decoded
// on the way in; the merge and the unchanged-save skip both work on the
// decoded plaintext form, never on the stored bytes.
class JsonConfigRepository final : public IConfigRepository {
public:
    // `runtimeStateDirectory` empty resolves to AppPaths::runtimeDirectory()
    // at use time; tests and the config-backup staging paths pass a
    // temporary directory so they never touch the real local data. The user
    // state file always sits beside the primary config.
    explicit JsonConfigRepository(QString configPath, QString runtimeStateDirectory = {});
    // Test seam: a caller that owns a store (a fake in tests, a platform
    // store in production) passes it in; the constructor above builds the
    // platform store itself.
    JsonConfigRepository(QString configPath, std::unique_ptr<const ISecretStore> secretStore,
                         QString runtimeStateDirectory = {});

    Config load() override;
    bool save(const Config& config) override;
    bool saveState(const Config& config) override;

    QString configPath() const;
    QString runtimeStateConfigPath() const;
    QString lastLoadError() const override;
    // The last load warning, if the load succeeded but something needs the user's
    // attention: a corrupt state file was set aside, the primary file was corrupt
    // and a backup was restored, or the file was written by a newer build. Empty
    // when the load was clean. Set by load(); read it right after the call, the
    // way lastLoadError() is read.
    QString lastLoadWarning() const override;
    QString lastSaveError() const override;
    // The last secret-store outcome, if it needs the user's attention: no
    // store on this platform, a protect/decrypt failure, or a failed
    // migration. Empty when credentials are protected or there are none.
    // Set by load() and save(); read it right after the call that produced
    // it, the way lastLoadError()/lastSaveError() are read.
    QString lastSecretStoreWarning() const;

private:
    QString stateConfigPath() const;
    // Where a build that kept the whole state document in the machine-local
    // data directory would have left it, or empty when there is no such
    // candidate distinct from stateConfigPath(). Read-only migration source.
    QString legacyLocalStateConfigPath() const;
    Config loadPrimaryConfig();
    bool loadStateInto(Config& config);
    // Reads one state document. A missing file is an empty document, not an
    // error; an unreadable one warns, and a corrupt one is set aside and
    // warned about, because silently dropping it once degraded proxy
    // restore to a forced clear with no trace of why.
    QJsonObject readStateDocument(const QString& path, bool runtimeState);
    // The newest backup that restores onto the primary path, or empty when none does.
    // Backups are tried newest-first; a corrupt backup is skipped, not fatal. Before the
    // first restore attempt the corrupt primary is copied aside (see
    // preservedCorruptPrimaryPath_); when that copy cannot be made, nothing is restored
    // and the primary is left untouched.
    QString restoreNewestUsableBackup();
    // Size + modification time of a file, as last seen by this repository. Two equal stamps
    // are taken to mean "nobody else wrote the file in between"; a missing file never matches.
    struct FileStamp {
        bool valid = false;
        qint64 size = -1;
        qint64 modifiedMs = -1;
        bool operator==(const FileStamp& other) const
        {
            return valid && other.valid && size == other.size && modifiedMs == other.modifiedMs;
        }
    };
    static FileStamp stampOf(const QString& path);
    JsonFile::WriteResult savePrimaryConfig(const Config& config);
    // Writes both split state documents, runtime first (see save() for why
    // the order matters), appending a failure description per failed file.
    // The caller holds the save lock.
    void saveStateDocuments(const Config& config, QStringList* failures);
    JsonFile::WriteResult saveStateDocument(
        const QString& path,
        const QJsonObject& root,
        QJsonObject* baseDocument,
        bool* hasBaseDocument,
        QByteArray* lastBytes,
        FileStamp* lastStamp);
    // Reads the document currently on disk for the three-way merge in save().
    // Returns false when the file is missing or unparseable, in which case
    // the caller writes its own document as before.
    bool readDocumentOnDisk(const QString& path, QJsonObject* document) const;

    void rememberPrimary(const QJsonObject& plaintextRoot);
    void forgetPrimary();

    QString configPath_;
    QString runtimeStateDirectory_;
    std::unique_ptr<const ISecretStore> secretStore_;
    QString lastLoadError_;
    QString lastLoadWarning_;
    QString lastSaveError_;
    QString lastSecretStoreWarning_;
    // Set by loadPrimaryConfig when legacy plaintext credentials were found
    // while a store is available: load() re-saves them protected.
    bool secretMigrationPending_ = false;
    // Set by loadPrimaryConfig when the file's schemaVersion is newer than this build
    // understands: the config loads, but save() refuses to overwrite it.
    bool schemaTooNew_ = false;
    int loadedSchemaVersion_ = -1;
    // Where the corrupt primary was copied before an automatic backup restore overwrote
    // it ("<config>.corrupt-<uuid>", the state file's preservation pattern). Set by
    // restoreNewestUsableBackup during load() so the restore warning can name it; empty
    // when no restore happened.
    QString preservedCorruptPrimaryPath_;

    // The documents as this instance last loaded them, then as the caller
    // last handed them to save() -- deliberately not the merged document
    // that landed on disk. The caller's in-memory Config still holds its
    // pre-merge values, so recording the merged result as the base made
    // the next save read those stale values as a deliberate revert of
    // whatever the merge had preserved, and the preservation lasted
    // exactly one save. With the caller's own document as the base, a
    // field the caller did not touch since keeps losing to the disk
    // copy, and a field it did touch wins. See JsonThreeWayMerge. The
    // primary base is the decoded plaintext form, matching what save()
    // merges; the stored form may carry protected credentials.
    QJsonObject basePrimaryDocument_;
    QJsonObject baseStateDocument_;
    QJsonObject baseRuntimeStateDocument_;
    // One flag per document, not one for all three: save() writes the
    // primary first, and a shared flag set there made the state writes
    // merge against an empty base this instance never loaded, reading
    // every field already on disk as an external addition and resurrecting
    // stale (even runtime-only) fields into the user state file.
    bool hasBasePrimaryDocument_ = false;
    bool hasBaseStateDocument_ = false;
    bool hasBaseRuntimeStateDocument_ = false;

    // What this repository last knows the primary file to hold, in plaintext (credentials
    // decoded), and the file's stamp at that moment. A save whose plaintext equals it, with the
    // file stamp unchanged, is a no-op decided before any credential is protected or any byte
    // is read. Set after a load that read the file cleanly and after every save that wrote or
    // matched it; cleared whenever that cannot be vouched for.
    QJsonObject lastPrimaryPlaintext_;
    FileStamp lastPrimaryStamp_;
    // The same for each split state file, compared as the serialized bytes
    // of the merged document that was written.
    QByteArray lastUserStateBytes_;
    FileStamp lastUserStateStamp_;
    QByteArray lastRuntimeStateBytes_;
    FileStamp lastRuntimeStateStamp_;
};
