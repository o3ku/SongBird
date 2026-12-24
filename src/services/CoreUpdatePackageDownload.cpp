#include "services/CoreUpdatePackageDownload.h"

#include <QCoreApplication>

#include "common/DownloadIntegrity.h"
#include "common/GitHubMirrorHelper.h"
#include "common/UserAgent.h"
#include "services/CoreUpdateOperations.h"

namespace {

constexpr int kCoreDownloadTimeoutMs = 180000;

CoreUpdatePackageDownload::PackageDownloadResult downloadedPackage(const QByteArray& packageBytes)
{
    CoreUpdatePackageDownload::PackageDownloadResult result;
    result.packageBytes = packageBytes;
    return result;
}

CoreUpdatePackageDownload::PackageDownloadResult failedDownload(const OperationResult& error)
{
    CoreUpdatePackageDownload::PackageDownloadResult result;
    result.error = error;
    result.hasError = true;
    return result;
}

} // namespace

CoreUpdatePackageDownload::PackageDownloadResult CoreUpdatePackageDownload::downloadPackage(
    const QString& displayName,
    const CoreUpdateReleaseMetadata::GitHubReleaseAsset& asset,
    const CoreUpdateService::DownloadHandler& downloadHandler,
    const CoreUpdateService::CancelCheckHandler& cancelCheck,
    const CoreUpdateService::ProgressHandler& progressHandler,
    const CoreUpdateService::DownloadProgressHandler& downloadProgress,
    bool metadataFromMirror)
{
    namespace UpdateOps = CoreUpdateOperations;

    if (UpdateOps::isCancellationRequested(cancelCheck)) {
        return failedDownload(UpdateOps::cancelledResult());
    }

    UpdateOps::reportProgress(
        progressHandler,
        QCoreApplication::translate("CoreUpdateService", "Downloading %1 %2...")
            .arg(displayName)
            .arg(asset.name));

    if (asset.sha256Digest.isEmpty()) {
        UpdateOps::reportProgress(progressHandler, QCoreApplication::translate(
            "CoreUpdateService",
            "Warning: this release publishes no SHA-256 digest, so the downloaded package cannot be verified."));
    } else if (metadataFromMirror) {
        UpdateOps::reportProgress(progressHandler, QCoreApplication::translate(
            "CoreUpdateService",
            "Warning: release metadata came from a mirror, so its SHA-256 digest is not anchored to GitHub."));
    }

    QByteArray packageBytes;
    QString lastError;
    for (const QUrl& candidateUrl : buildGitHubMirrorCandidateUrls(asset.downloadUrl)) {
        if (UpdateOps::isCancellationRequested(cancelCheck)) {
            return failedDownload(UpdateOps::cancelledResult());
        }

        UpdateOps::reportProgress(
            progressHandler,
            QCoreApplication::translate("CoreUpdateService", "Trying download source: %1")
                .arg(candidateUrl.toString(QUrl::FullyEncoded)));

        const OperationResult downloadResult = downloadHandler
            ? downloadHandler(candidateUrl, &packageBytes)
            : UpdateOps::downloadBytesWithNetwork(
                candidateUrl,
                &packageBytes,
                fallbackUserAgent(),
                kCoreDownloadTimeoutMs,
                cancelCheck,
                DownloadLimits::kPackageBytes,
                progressHandler,
                downloadProgress);
        if (UpdateOps::isCancelledResult(downloadResult)) {
            return failedDownload(downloadResult);
        }
        if (downloadResult.success && packageBytes.size() > DownloadLimits::kPackageBytes) {
            lastError = QCoreApplication::translate(
                "CoreUpdateService", "Download exceeded the %1 MB size limit and was aborted.")
                .arg(DownloadLimits::kPackageBytes / (1024 * 1024));
            packageBytes.clear();
            continue;
        }
        if (downloadResult.success && !packageBytes.isEmpty()
            && !DownloadIntegrity::verifyDownloadedBytes(
                packageBytes, asset.sha256Digest, asset.sizeBytes)) {
            // A mirror (or a truncated transfer) served bytes that are not
            // the published asset. Discard and try the next source; never
            // hand unverified bytes to the installer.
            lastError = QCoreApplication::translate(
                "CoreUpdateService",
                "Downloaded package failed SHA-256 verification and was discarded.");
            UpdateOps::reportProgress(progressHandler, lastError);
            packageBytes.clear();
            continue;
        }
        if (downloadResult.success && !packageBytes.isEmpty()) {
            lastError.clear();
            UpdateOps::reportProgress(
                progressHandler,
                QCoreApplication::translate("CoreUpdateService", "Downloaded %1 (%2 bytes).")
                    .arg(asset.name)
                    .arg(packageBytes.size()));
            return downloadedPackage(packageBytes);
        }

        lastError = downloadResult.success
            ? QCoreApplication::translate("CoreUpdateService", "Downloaded package is empty.")
            : downloadResult.message;
        UpdateOps::reportProgress(
            progressHandler,
            QCoreApplication::translate("CoreUpdateService", "Download attempt failed: %1")
                .arg(lastError));
        packageBytes.clear();
    }

    return failedDownload(
        OperationResult::fail(
            QCoreApplication::translate("CoreUpdateService", "Failed to download %1: %2")
                .arg(asset.name)
                .arg(lastError.isEmpty()
                    ? QCoreApplication::translate("CoreUpdateService", "Unknown error")
                    : lastError)));
}
