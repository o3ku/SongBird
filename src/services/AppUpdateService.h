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
    QString assetSha256Digest;
    qint64 assetSizeBytes = 0;
    bool metadataFromMirror = false;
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
    // `expectedSha256Digest`/`expectedSizeBytes` come from the release
    // metadata; bytes that do not match are discarded and the next source
    // is tried. Empty digest means the release publishes none.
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
