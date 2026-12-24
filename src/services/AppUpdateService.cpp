#include "services/AppUpdateService.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QIODevice>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QList>
#include <QSaveFile>
#include <QThread>
#include <QTimer>

#include <utility>

#include "common/DownloadIntegrity.h"
#include "common/GitHubMirrorHelper.h"
#include "common/GitHubUrls.h"
#include "common/JsonFile.h"
#include "common/UserAgent.h"
#include "services/AppUpdateReleaseMetadata.h"
#include "services/CoreUpdateVersion.h"
#include "services/ServiceTimeouts.h"

namespace {

constexpr int kAppUpdateMetadataTimeoutMs = ServiceTimeouts::kDefaultNetworkTimeoutMs;
constexpr int kAppUpdateDownloadTimeoutMs = ServiceTimeouts::kLargeDownloadTimeoutMs;
constexpr int kCancellationPollIntervalMs = ServiceTimeouts::kCancellationPollIntervalMs;

OperationResult downloadBytesWithNetwork(const QUrl& url, QByteArray* content, int timeoutMs, qint64 maxBytes)
{
    if (content == nullptr) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update metadata buffer is unavailable."));
    }
    if (!url.isValid() || url.scheme().trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update metadata URL is invalid."));
    }

    QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, fallbackUserAgent());

    bool timedOut = false;
    bool cancelled = false;
    bool tooLarge = false;
    QEventLoop loop;
    QTimer timeoutTimer;
    QTimer cancellationTimer;
    timeoutTimer.setSingleShot(true);
    cancellationTimer.setInterval(kCancellationPollIntervalMs);

    QNetworkReply* reply = manager.get(request);
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
        [reply, maxBytes, &tooLarge](qint64 received, qint64) {
            if (maxBytes > 0 && received > maxBytes) { tooLarge = true; reply->abort(); }
        });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&]() {
        timedOut = true;
        reply->abort();
        loop.quit();
    });
    QObject::connect(&cancellationTimer, &QTimer::timeout, &loop, [&]() {
        QThread* const currentThread = QThread::currentThread();
        if (currentThread == nullptr || !currentThread->isInterruptionRequested()) {
            return;
        }

        cancelled = true;
        reply->abort();
        loop.quit();
    });

    timeoutTimer.start(timeoutMs);
    cancellationTimer.start();
    loop.exec();
    timeoutTimer.stop();
    cancellationTimer.stop();

    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (cancelled) {
        reply->deleteLater();
        return OperationResult::cancel(
            QCoreApplication::translate("AppUpdateService", "Update check was canceled."));
    }
    if (tooLarge) {
        reply->deleteLater();
        return OperationResult::fail(QCoreApplication::translate(
            "AppUpdateService", "Download exceeded the %1 MB size limit and was aborted.")
            .arg(maxBytes / (1024 * 1024)));
    }
    if (timedOut) {
        reply->deleteLater();
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update metadata request timed out."));
    }
    if (reply->error() != QNetworkReply::NoError) {
        const QString errorText = reply->errorString();
        reply->deleteLater();
        return statusCode > 0
            ? OperationResult::fail(
                QCoreApplication::translate("AppUpdateService", "HTTP %1: %2")
                    .arg(statusCode)
                    .arg(errorText))
            : OperationResult::fail(errorText);
    }

    *content = reply->readAll();
    reply->deleteLater();
    if (maxBytes > 0 && content->size() > maxBytes) {
        content->clear();
        return OperationResult::fail(QCoreApplication::translate(
            "AppUpdateService", "Download exceeded the %1 MB size limit and was aborted.")
            .arg(maxBytes / (1024 * 1024)));
    }
    if (statusCode >= 400) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "HTTP %1").arg(statusCode));
    }

    return OperationResult::ok();
}

bool writeBytesToFile(const QString& path, const QByteArray& content)
{
    return JsonFile::writeFileAtomically(path, content).ok;
}

} // namespace

AppUpdateService::AppUpdateService(DownloadHandler downloadHandler)
    : downloadHandler_(std::move(downloadHandler))
{
}

OperationResult AppUpdateService::checkForUpdate(
    const QString& currentVersion,
    bool allowPrerelease,
    const CoreAssetPlatform& platform,
    AppUpdateCheckResult* result) const
{
    if (result == nullptr) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update check output buffer is unavailable."));
    }

    *result = {};
    result->currentVersion = currentVersion.trimmed();

    QString lastError;
    AppUpdateRelease release;
    // Metadata origin-first: it carries the digest package verification
    // anchors on. Mirrors remain as fallback and are flagged as such.
    for (const QUrl& candidateUrl : buildGitHubMetadataCandidateUrls(songbirdReleasesApiUrl())) {
        QThread* const currentThread = QThread::currentThread();
        if (currentThread != nullptr && currentThread->isInterruptionRequested()) {
            return OperationResult::cancel(
                QCoreApplication::translate("AppUpdateService", "Update check was canceled."));
        }

        QByteArray payload;
        const OperationResult downloadResult = downloadHandler_
            ? downloadHandler_(candidateUrl, &payload)
            : downloadBytesWithNetwork(
                candidateUrl, &payload, kAppUpdateMetadataTimeoutMs, DownloadLimits::kMetadataBytes);
        if (downloadResult.cancelled) {
            return downloadResult;
        }
        if (!downloadResult.success) {
            lastError = downloadResult.message;
            continue;
        }

        if (payload.size() > DownloadLimits::kMetadataBytes) {
            lastError = QCoreApplication::translate(
                "AppUpdateService", "Download exceeded the %1 MB size limit and was aborted.")
                .arg(DownloadLimits::kMetadataBytes / (1024 * 1024));
            continue;
        }
        QString parseError;
        if (parseLatestAppRelease(payload, allowPrerelease, &release, &parseError)) {
            result->metadataFromMirror = !isGitHubOriginUrl(candidateUrl);
            lastError.clear();
            break;
        }
        lastError = parseError;
    }

    if (release.tagName.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Failed to check the latest SongBird release: %1")
                .arg(lastError.isEmpty()
                    ? QCoreApplication::translate("AppUpdateService", "Unknown error")
                    : lastError));
    }

    result->latestVersion = release.tagName;
    result->releaseName = release.name;
    result->releaseUrl = release.htmlUrl.isValid()
        ? release.htmlUrl
        : QUrl(songbirdReleasePageUrl());
    if (const AppUpdateReleaseAsset* asset = selectBestAppUpdateAsset(release.assets, platform)) {
        result->assetName = asset->name;
        result->assetDownloadUrl = asset->downloadUrl;
        result->assetSha256Digest = asset->sha256Digest;
        result->assetSizeBytes = asset->sizeBytes;
    }
    result->updateAvailable = CoreUpdateVersion::isNewerThan(release.tagName, currentVersion);

    if (result->updateAvailable) {
        return OperationResult::ok(
            QCoreApplication::translate("AppUpdateService", "SongBird %1 is available.")
                .arg(release.tagName));
    }

    return OperationResult::ok(
        QCoreApplication::translate("AppUpdateService", "SongBird is up to date: %1.")
            .arg(currentVersion.trimmed().isEmpty() ? release.tagName : currentVersion.trimmed()));
}

OperationResult AppUpdateService::downloadUpdate(
    const QUrl& downloadUrl,
    const QString& assetName,
    const QString& targetDirectory,
    QString* savedPath,
    const QString& expectedSha256Digest,
    qint64 expectedSizeBytes) const
{
    if (!downloadUrl.isValid()) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update package URL is unavailable."));
    }

    const QString normalizedAssetName = QFileInfo(assetName.trimmed()).fileName();
    if (normalizedAssetName.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update package name is unavailable."));
    }

    QDir directory(targetDirectory);
    if (!directory.exists() && !directory.mkpath(QStringLiteral("."))) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Failed to create update directory: %1")
                .arg(QDir::toNativeSeparators(targetDirectory)));
    }

    QByteArray packageBytes;
    QString lastError;
    for (const QUrl& candidateUrl : buildGitHubMirrorCandidateUrls(downloadUrl)) {
        QThread* const currentThread = QThread::currentThread();
        if (currentThread != nullptr && currentThread->isInterruptionRequested()) {
            return OperationResult::cancel(
                QCoreApplication::translate("AppUpdateService", "Update download was canceled."));
        }

        packageBytes.clear();
        const OperationResult downloadResult = downloadHandler_
            ? downloadHandler_(candidateUrl, &packageBytes)
            : downloadBytesWithNetwork(
                candidateUrl, &packageBytes, kAppUpdateDownloadTimeoutMs, DownloadLimits::kPackageBytes);
        if (downloadResult.cancelled) {
            return downloadResult;
        }
        if (downloadResult.success && packageBytes.size() > DownloadLimits::kPackageBytes) {
            lastError = QCoreApplication::translate(
                "AppUpdateService", "Download exceeded the %1 MB size limit and was aborted.")
                .arg(DownloadLimits::kPackageBytes / (1024 * 1024));
            packageBytes.clear();
            continue;
        }
        if (downloadResult.success && !packageBytes.isEmpty()
            && !DownloadIntegrity::verifyDownloadedBytes(
                packageBytes, expectedSha256Digest, expectedSizeBytes)) {
            lastError = QCoreApplication::translate(
                "AppUpdateService",
                "Downloaded package failed SHA-256 verification and was discarded.");
            packageBytes.clear();
            continue;
        }
        if (downloadResult.success && !packageBytes.isEmpty()) {
            lastError.clear();
            break;
        }
        lastError = downloadResult.success
            ? QCoreApplication::translate("AppUpdateService", "Downloaded update package is empty.")
            : downloadResult.message;
    }

    if (packageBytes.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Failed to download SongBird update: %1")
                .arg(lastError.isEmpty()
                    ? QCoreApplication::translate("AppUpdateService", "Unknown error")
                    : lastError));
    }

    const QString packagePath = directory.filePath(normalizedAssetName);
    if (!writeBytesToFile(packagePath, packageBytes)) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Failed to save update package: %1")
                .arg(QDir::toNativeSeparators(packagePath)));
    }

    if (savedPath != nullptr) {
        *savedPath = packagePath;
    }

    return OperationResult::ok(
        QCoreApplication::translate("AppUpdateService", "SongBird update downloaded: %1")
            .arg(QDir::toNativeSeparators(packagePath)),
        true);
}
