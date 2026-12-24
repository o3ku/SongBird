#pragma once

#include <QJsonObject>
#include <QString>

#include "common/JsonFile.h"
#include "persistence/IConfigRepository.h"

// Three files: the primary config, the user state beside it
// (`<base>.state.json`: ui preferences, favorite, locationOverride) and the
// runtime state in the local runtime directory (proxy snapshots,
// testResult). See JsonConfigStateSerialization for the classification.
//
// Deleting the runtime state file -- or the whole local runtime directory
// -- must not affect normal use: test results are remeasured, and a lost
// proxy snapshot only degrades the next restore from putting the user's
// previous proxy settings back to clearing the managed values (the
// ownership policy's existing no-snapshot fallback). Nothing user-made
// lives there.
class JsonConfigRepository final : public IConfigRepository {
public:
    // `runtimeStateDirectory` empty resolves to AppPaths::runtimeDirectory()
    // at use time; tests and the config-backup staging paths pass a
    // temporary directory so they never touch the real local data.
    explicit JsonConfigRepository(QString configPath, QString runtimeStateDirectory = {});

    Config load() override;
    bool save(const Config& config) override;

    QString configPath() const;
    QString runtimeStateConfigPath() const;
    QString lastLoadError() const override;
    QString lastLoadWarning() const override;
    QString lastSaveError() const override;

private:
    QString stateConfigPath() const;
    Config loadPrimaryConfig();
    bool loadStateInto(Config& config);
    // Reads one state document. A missing or unreadable file is an empty
    // document, not an error; a corrupt one is set aside and warned about,
    // because silently dropping it once degraded proxy restore to a forced
    // clear with no trace of why.
    QJsonObject readStateDocument(const QString& path, bool runtimeState);
    JsonFile::WriteResult savePrimaryConfig(const Config& config);
    JsonFile::WriteResult saveStateDocument(
        const QString& path,
        const QJsonObject& root,
        QJsonObject* baseDocument);
    // Reads the document currently on disk for the three-way merge in save().
    // Returns false when the file is missing or unparseable, in which case
    // the caller writes its own document as before.
    bool readDocumentOnDisk(const QString& path, QJsonObject* document) const;

    QString configPath_;
    QString runtimeStateDirectory_;
    QString lastLoadError_;
    QString lastLoadWarning_;
    QString lastSaveError_;
    // The documents as this instance last loaded them, then as the caller
    // last handed them to save() -- deliberately not the merged document
    // that landed on disk. The caller's in-memory Config still holds its
    // pre-merge values, so recording the merged result as the base made
    // the next save read those stale values as a deliberate revert of
    // whatever the merge had preserved, and the preservation lasted
    // exactly one save. With the caller's own document as the base, a
    // field the caller did not touch since keeps losing to the disk
    // copy, and a field it did touch wins. See JsonThreeWayMerge.
    QJsonObject basePrimaryDocument_;
    QJsonObject baseStateDocument_;
    QJsonObject baseRuntimeStateDocument_;
    bool hasBaseDocuments_ = false;
};
