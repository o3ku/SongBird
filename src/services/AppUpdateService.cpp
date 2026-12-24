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
#include "common/ReleaseChecksum.h"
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
    // Release metadata decides whether the checksum anchor can be trusted at all, so it
    // is fetched official-first: GitHub first, the mirrors only if GitHub does not
    // answer. A mirror that answered first could hand us a digest and checksum URLs it
    // chose itself, which no later check could tell apart from GitHub's own.
    for (const QUrl& candidateUrl : buildGitHubOfficialFirstCandidateUrls(songbirdReleasesApiUrl())) {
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
            result->metadataFromOfficial = isGitHubOriginUrl(candidateUrl);
            result->metadataFromMirror = !result->metadataFromOfficial;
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
        result->assetDigest = ReleaseChecksum::digestToHex(asset->digest);
        if (result->assetDigest.isEmpty()) {
            result->assetDigest = asset->sha256Digest;
        }
        if (result->assetSha256Digest.isEmpty()) {
            result->assetSha256Digest = result->assetDigest;
        }
        QList<ReleaseChecksum::NamedAsset> releaseAssets;
        releaseAssets.reserve(release.assets.size());
        for (const AppUpdateReleaseAsset& releaseAsset : release.assets) {
            releaseAssets.append(
                ReleaseChecksum::NamedAsset{releaseAsset.name, releaseAsset.downloadUrl});
        }
        if (const std::optional<ReleaseChecksum::NamedAsset> checksumAsset =
                ReleaseChecksum::findChecksumAsset(releaseAssets, asset->name)) {
            result->checksumAssetName = checksumAsset->name;
            result->checksumAssetDownloadUrl = checksumAsset->downloadUrl;
        }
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
    const AppUpdateCheckResult& checkResult,
    const QString& targetDirectory,
    QString* savedPath,
    const QString& expectedSha256Digest,
    qint64 expectedSizeBytes) const
{
    const QUrl& downloadUrl = checkResult.assetDownloadUrl;
    const QString& assetName = checkResult.assetName;
    // The digest/size the per-source check anchors on: the caller's explicit
    // values win, then the ones checkForUpdate recorded in the result.
    const QString effectiveSha256Digest = !expectedSha256Digest.isEmpty()
        ? expectedSha256Digest
        : (!checkResult.assetSha256Digest.isEmpty() ? checkResult.assetSha256Digest
                                                   : checkResult.assetDigest);
    const qint64 effectiveSizeBytes = expectedSizeBytes > 0
        ? expectedSizeBytes
        : checkResult.assetSizeBytes;
    if (!downloadUrl.isValid()) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "Update package URL is unavailable."));
    }

    // The published name is what the checksum document lists; the saved name is what the file
    // lands under, which may differ (see AppUpdateCheckResult::downloadFileName).
    const QString publishedName = QFileInfo(assetName.trimmed()).fileName();
    const QString savedName = QFileInfo(checkResult.downloadFileName.trimmed()).fileName();
    const QString normalizedAssetName = savedName.isEmpty() ? publishedName : savedName;
    if (publishedName.isEmpty()) {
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
                packageBytes, effectiveSha256Digest, effectiveSizeBytes)) {
            lastError = QCoreApplication::translate(
                "AppUpdateService",
                "Downloaded package failed SHA-256 verification (checksum mismatch or "
                "size mismatch) and was discarded.");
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

    // The bytes are verified before anything is written, against the official GitHub
    // channel first: an executable that fails its checksum is refused outright, and one
    // with no official checksum to check against is refused too. SongBird's own releases
    // publish "<asset>.sha256" (see .github/workflows/release.yml) and the API digest
    // covers older releases, so a release with neither is one to fetch by hand from the
    // releases page, not one to install blind.
    //
    // When GitHub itself was unreachable the metadata -- and the package -- came through
    // a mirror, so there is no official anchor at all. The package is then verified
    // against a mirror-supplied checksum instead: a match only proves the bytes agree
    // with the mirror, so the install proceeds with a loud warning rather than silently,
    // and a mismatch still refuses outright. That is the availability tradeoff the
    // mirrors exist for, and the warning is the price of it.
    const std::optional<ReleaseChecksum::NamedAsset> checksumAsset =
        checkResult.checksumAssetDownloadUrl.isValid()
        ? std::optional<ReleaseChecksum::NamedAsset>{ReleaseChecksum::NamedAsset{
            checkResult.checksumAssetName, checkResult.checksumAssetDownloadUrl}}
        : std::nullopt;
    ReleaseChecksum::VerificationRequest request;
    request.packageBytes = packageBytes;
    request.assetName = publishedName;
    request.packageDownloadUrl = downloadUrl;
    request.apiDigest = !checkResult.assetDigest.isEmpty()
        ? checkResult.assetDigest
        : effectiveSha256Digest;
    request.checksumAsset = checksumAsset;
    request.metadataFromOfficial = checkResult.metadataFromOfficial;
    const auto fetchChecksum = [this](const QUrl& url, QByteArray* content) {
        return downloadHandler_
            ? downloadHandler_(url, content)
            : downloadBytesWithNetwork(
                url, content, kAppUpdateMetadataTimeoutMs, DownloadLimits::kMetadataBytes);
    };
    ReleaseChecksum::VerificationOutcome verification =
        ReleaseChecksum::verifyDownloadedBytes(request, fetchChecksum);
    bool mirrorVerified = false;
    if (verification.status == ReleaseChecksum::Verification::Unverifiable
        && !checkResult.metadataFromOfficial) {
        verification = ReleaseChecksum::verifyDownloadedBytesViaMirror(request, fetchChecksum);
        mirrorVerified =
            verification.status == ReleaseChecksum::Verification::MirrorVerified;
    }
    if (verification.status == ReleaseChecksum::Verification::Mismatched) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "SHA-256 checksum mismatch for SongBird %1: the downloaded update does not match the published checksum (expected %2, got %3). The update was not saved.")
                .arg(publishedName)
                .arg(verification.expectedHex)
                .arg(verification.actualHex));
    }
    if (verification.status == ReleaseChecksum::Verification::Unverifiable) {
        return OperationResult::fail(
            QCoreApplication::translate("AppUpdateService", "No SHA-256 checksum is available for SongBird %1, so the downloaded update cannot be verified. The update was not saved; download it manually from the releases page if this persists.")
                .arg(publishedName));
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

    QString savedMessage =
        QCoreApplication::translate("AppUpdateService", "SongBird update downloaded: %1")
            .arg(QDir::toNativeSeparators(packagePath));
    if (mirrorVerified) {
        savedMessage += QStringLiteral(" ") + QCoreApplication::translate(
            "AppUpdateService",
            "Warning: GitHub was unreachable, so this update was verified against a checksum from a download mirror only. A mirror can serve any bytes it chooses, so install it only if you trust the mirror that served it.");
    }

    return OperationResult::ok(savedMessage, true);
}

OperationResult AppUpdateService::downloadUpdate(
    const QUrl& downloadUrl,
    const QString& assetName,
    const QString& targetDirectory,
    QString* savedPath,
    const QString& expectedSha256Digest,
    qint64 expectedSizeBytes) const
{
    AppUpdateCheckResult checkResult;
    checkResult.assetName = assetName;
    checkResult.assetDownloadUrl = downloadUrl;
    checkResult.assetSha256Digest = expectedSha256Digest;
    checkResult.assetDigest = expectedSha256Digest;
    checkResult.assetSizeBytes = expectedSizeBytes;
    // The caller supplied the digest explicitly, so it is the anchor the
    // official-channel verification may trust; with no digest at all the
    // derived checksum files beside the package URL are tried instead, and
    // a package nothing can verify is refused like any other.
    checkResult.metadataFromOfficial = true;
    checkResult.metadataFromMirror = false;
    return downloadUpdate(
        checkResult, targetDirectory, savedPath, expectedSha256Digest, expectedSizeBytes);
}
