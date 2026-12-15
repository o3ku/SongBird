#pragma once

#include <memory>

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include "common/JsonFile.h"
#include "persistence/IConfigRepository.h"
#include "platform/ISecretStore.h"

class JsonConfigRepository final : public IConfigRepository {
public:
    // `stateDirectory` is the test seam for where the session state file lives: an empty value
    // resolves to AppPaths::localDataDirectory(), the machine-local data directory. The primary
    // config stays beside the executable; only the state file moves.
    explicit JsonConfigRepository(QString configPath, QString stateDirectory = QString());
    // Test seam: a caller that owns a store (a fake in tests, a platform
    // store in production) passes it in; the default constructor builds the
    // platform store itself.
    JsonConfigRepository(QString configPath, std::unique_ptr<const ISecretStore> secretStore,
                         QString stateDirectory = QString());

    Config load() override;
    bool save(const Config& config) override;
    bool saveState(const Config& config) override;

    QString configPath() const;
    QString lastLoadError() const override;
    QString lastSaveError() const override;
    // The last load warning, if the load succeeded but something needs the user's
    // attention: the primary file was corrupt and a backup was restored, or the file
    // was written by a newer build. Empty when the load was clean. Set by load(); read
    // it right after the call, the way lastLoadError() is read.
    QString lastLoadWarning() const override;
    // The last secret-store outcome, if it needs the user's attention: no
    // store on this platform, a protect/decrypt failure, or a failed
    // migration. Empty when credentials are protected or there are none.
    // Set by load() and save(); read it right after the call that produced
    // it, the way lastLoadError()/lastSaveError() are read.
    QString lastSecretStoreWarning() const;

private:
    QString stateConfigPath() const;
    Config loadPrimaryConfig();
    bool loadStateInto(Config& config);
    // The newest backup that restores onto the primary path, or empty when none does.
    // Backups are tried newest-first; a corrupt backup is skipped, not fatal. Before the
    // first restore attempt the corrupt primary is copied aside (see
    // preservedCorruptPrimaryPath_); when that copy cannot be made, nothing is restored
    // and the primary is left untouched.
    QString restoreNewestUsableBackup();
    JsonFile::WriteResult savePrimaryConfig(const Config& config);
    JsonFile::WriteResult saveStateConfig(const Config& config);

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
    void rememberPrimary(const QJsonObject& plaintextRoot);
    void forgetPrimary();

    QString configPath_;
    QString lastLoadError_;
    QString lastLoadWarning_;
    QString lastSaveError_;
    QString lastSecretStoreWarning_;
    // Where the session state file lives. Empty at construction resolves to
    // AppPaths::localDataDirectory(); tests pass a temporary directory here so
    // session state never touches the real machine-local directory.
    QString stateDirectory_;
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
    std::unique_ptr<const ISecretStore> secretStore_;

    // What this repository last knows the primary file to hold, in plaintext (credentials
    // decoded), and the file's stamp at that moment. A save whose plaintext equals it, with the
    // file stamp unchanged, is a no-op decided before any credential is protected or any byte
    // is read. Set after a load that read the file cleanly and after every save that wrote or
    // matched it; cleared whenever that cannot be vouched for.
    QJsonObject lastPrimaryPlaintext_;
    FileStamp lastPrimaryStamp_;
    // The same for the state file, compared as the serialized bytes.
    QByteArray lastStateBytes_;
    FileStamp lastStateStamp_;
};
