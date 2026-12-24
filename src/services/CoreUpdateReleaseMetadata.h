#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include "runtime/core/CoreAssetPlatform.h"

class ICoreBackend;

namespace CoreUpdateReleaseMetadata {

struct GitHubReleaseAsset {
    QString name;
    QUrl downloadUrl;
    // Bare lowercase SHA-256 hex from the release metadata, empty when the
    // release publishes no digest (old releases, built-in fallback, direct
    // latest). See DownloadIntegrity for the verification policy.
    QString sha256Digest;
    qint64 sizeBytes = 0;
    // The raw `digest` the releases API returns for the asset
    // ("sha256:<hex>"), as ReleaseChecksum consumes it; empty for the
    // locally built fallback release, which has no metadata to carry one.
    QString digest;
};

struct GitHubRelease {
    QString tagName;
    bool prerelease = false;
    QList<GitHubReleaseAsset> assets;
    // True when this metadata came from a third-party mirror because the
    // GitHub origin did not answer: the digests in it are then only as
    // trustworthy as the mirror, which the download path reports.
    bool metadataFromMirror = false;
};

GitHubRelease buildBuiltInFallbackRelease(const ICoreBackend& backend, CoreAssetPlatform platform);
bool parseGitHubReleasePayload(
    const QByteArray& payload,
    bool allowPrerelease,
    GitHubRelease* release,
    QString* errorMessage,
    bool* stableReleaseUnavailable = nullptr);
const GitHubReleaseAsset* selectBestReleaseAsset(
    const ICoreBackend& backend,
    const QList<GitHubReleaseAsset>& assets,
    CoreAssetPlatform platform);

} // namespace CoreUpdateReleaseMetadata
