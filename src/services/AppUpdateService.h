#pragma once

#include <functional>

#include <QByteArray>
#include <QString>
#include <QUrl>

#include "common/OperationResult.h"
#include "runtime/core/CoreAssetPlatform.h"

struct AppUpdateCheckResult {
    bool updateAvailable = false;
    QString currentVersion;
    QString latestVersion;
    QString releaseName;
    QUrl releaseUrl;
    QString assetName;
    QUrl assetDownloadUrl;
    // Bare lowercase SHA-256 hex and size from the release metadata, empty/0
    // when the release publishes none. The download discards bytes from any
    // source that do not match and tries the next source.
    QString assetSha256Digest;
    qint64 assetSizeBytes = 0;
    // True when the metadata came from a mirror because the GitHub origin did
    // not answer; the exact negation of `metadataFromOfficial` below, kept
    // for the callers that already read it in this spelling.
    bool metadataFromMirror = false;
    // The `digest` the releases API returns for the asset, normalised to lowercase hex.
    // Empty when the API carried none (older releases predate the field). It is only
    // trustworthy when `metadataFromOfficial` is true: metadata fetched through a mirror
    // can report any digest it likes for the bytes the mirror serves.
    QString assetDigest;
    // True when the release metadata above arrived over the official GitHub channel
    // (api.github.com). The metadata fetch tries GitHub first and the mirrors only as a
    // fallback, so false means GitHub itself was unreachable and the mirrors answered.
    bool metadataFromOfficial = false;
    // The checksum asset for the package in the same release, if one is published
    // ("<asset>.sha256" once the release workflow publishes it, "<asset>.dgst", or
    // "checksums.txt"). The download verifies against the digest first and this second.
    QString checksumAssetName;
    QUrl checksumAssetDownloadUrl;
    // The local name to save the package under. The coordinator sets this: the running
    // executable cannot be overwritten on Windows, so a "*.exe" asset is saved as
    // "SongBird.new.exe". Empty means the asset name. Verification always uses `assetName`,
    // the name the release published the checksum under, never this.
    QString downloadFileName;
};

class AppUpdateService {
public:
    using DownloadHandler = std::function<OperationResult(const QUrl& url, QByteArray* content)>;

    explicit AppUpdateService(DownloadHandler downloadHandler = {});

    OperationResult checkForUpdate(
        const QString& currentVersion,
        bool allowPrerelease,
        const CoreAssetPlatform& platform,
        AppUpdateCheckResult* result) const;
    // Downloads the package `checkResult` describes and verifies its SHA-256 before saving it:
    // the API digest first, then the checksum asset in the same release, then a checksum file
    // derived from the package URL -- but only against the official GitHub channel (see
    // ReleaseChecksum.h). When GitHub itself was unreachable the metadata came from a mirror
    // and the package is verified against a mirror-supplied checksum instead, which only
    // proves the bytes agree with the mirror; the install then proceeds with a loud warning
    // instead of silently. A mismatch, or no checksum source at all, refuses the download
    // and saves nothing -- an unverified executable is never written to disk.
    // `expectedSha256Digest`/`expectedSizeBytes`, when given, override the
    // digest/size recorded in `checkResult` for the per-source check: bytes
    // from a source that do not match are discarded and the next source is
    // tried, instead of failing the whole download on one bad mirror copy.
    OperationResult downloadUpdate(
        const AppUpdateCheckResult& checkResult,
        const QString& targetDirectory,
        QString* savedPath,
        const QString& expectedSha256Digest = {},
        qint64 expectedSizeBytes = 0) const;
    // The pre-checkResult spelling: the caller names the package and the
    // digest it expects explicitly, so that digest is the trust anchor
    // (metadataFromOfficial) and the same verification above applies.
    OperationResult downloadUpdate(
        const QUrl& downloadUrl,
        const QString& assetName,
        const QString& targetDirectory,
        QString* savedPath,
        const QString& expectedSha256Digest = {},
        qint64 expectedSizeBytes = 0) const;

private:
    DownloadHandler downloadHandler_;
};
