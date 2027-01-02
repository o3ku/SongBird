#pragma once

#include <functional>

#include <QByteArray>
#include <QString>
#include <QUrl>

#include "common/OperationResult.h"
#include "runtime/core/CoreDescriptor.h"

class GeoResourceUpdateService {
public:
    using DownloadHandler = std::function<OperationResult(const QUrl& url, QByteArray* content)>;
    using ProgressHandler = std::function<void(const QString& message)>;

    explicit GeoResourceUpdateService(
        QString targetDirectory = {},
        DownloadHandler downloadHandler = {},
        ProgressHandler progressHandler = {});

    OperationResult update(const QString& geoName) const;
    OperationResult updateSingBoxRuleSet(const QString& tag) const;
    // Tags of the rule-set files already installed under <target>/rule-set, in name order, for
    // the refresh that keeps an offline bundle current: what to update is what is there, not
    // what a profile names -- a profile's missing file is the startup download's job.
    static QStringList installedSingBoxRuleSetTags(const QString& targetDirectory);
    // Fetches one geodata database a core expects on disk. The file is saved under the name the
    // core reads, which is not always the name the release publishes it under.
    OperationResult updateCoreGeoFile(const CoreGeoFileRequirement& requirement) const;

private:
    void reportProgress(const QString& message) const;
    // Downloads `fileName` from `url` and saves it at `targetPath`, verifying its SHA-256
    // against the digest the releases API reports for `sourceFileName` in `repositoryPath`
    // before anything is written. When the release publishes no checksum for the file at
    // all, the file is still downloaded and saved, but with a loud warning: refusing
    // would leave a fresh sing-box install with no rule-set and no way to start, and
    // the absence is upstream design, not a transient failure (SagerNet/sing-geosite
    // publishes no .srs assets). A digest mismatch still refuses outright, and a
    // metadata fetch that fails still refuses: only a release that was actually read
    // and names no checksum for the file may proceed unverified.
    OperationResult downloadAndSave(
        const QUrl& url,
        const QString& fileName,
        const QString& targetPath,
        const QString& repositoryPath,
        const QString& sourceFileName) const;
    // The SHA-256 the latest stable release of `repositoryPath` reports for `sourceFileName`,
    // or empty when the metadata cannot be fetched or names no such asset. `fromOfficial`
    // says whether the metadata arrived over the official GitHub channel: a digest from a
    // mirror only proves the file agrees with the mirror, so a match still installs, but
    // with a loud warning (see downloadAndSave). `metadataFetched` says whether the
    // releases API answered with a parseable release list at all: an empty hex with it
    // set means the release publishes no checksum for this file (upstream design), while
    // an empty hex without it means the fetch itself failed -- the two cases must not
    // be conflated, because only the first may proceed unverified.
    struct ExpectedGeoDigest {
        QString hex;
        bool fromOfficial = false;
        bool metadataFetched = false;
        // The asset's browser_download_url from the same release the digest
        // came from. Downloading from it pins file and checksum to one
        // release: repositories like Loyalsoldier/v2ray-rules-dat publish
        // several dated releases a day and have no `latest` tag, so a
        // tag-less URL either 404s or races the next release.
        QUrl downloadUrl;
    };
    ExpectedGeoDigest expectedDigestForGeoFile(const QString& repositoryPath, const QString& sourceFileName) const;
    static QUrl buildDownloadUrl(const QString& geoName);
    static QUrl buildSingBoxRuleSetDownloadUrl(const QString& tag);

    QString targetDirectory_;
    DownloadHandler downloadHandler_;
    ProgressHandler progressHandler_;
};
