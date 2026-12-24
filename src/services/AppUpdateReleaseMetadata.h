#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include "runtime/core/CoreAssetPlatform.h"

struct AppUpdateReleaseAsset {
    QString name;
    QUrl downloadUrl;
    // Bare lowercase SHA-256 hex from the release metadata, empty when the
    // release publishes no digest. See DownloadIntegrity.
    QString sha256Digest;
    qint64 sizeBytes = 0;
    // The raw `digest` the releases API returns for the asset
    // ("sha256:<hex>"), as ReleaseChecksum consumes it.
    QString digest;
};

struct AppUpdateRelease {
    QString tagName;
    QString name;
    QUrl htmlUrl;
    bool prerelease = false;
    bool draft = false;
    QList<AppUpdateReleaseAsset> assets;
};

const AppUpdateReleaseAsset* selectBestAppUpdateAsset(
    const QList<AppUpdateReleaseAsset>& assets,
    const CoreAssetPlatform& platform);
bool parseLatestAppRelease(
    const QByteArray& payload,
    bool allowPrerelease,
    AppUpdateRelease* release,
    QString* errorMessage);
