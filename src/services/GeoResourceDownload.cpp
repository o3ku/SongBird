#include "services/GeoResourceDownload.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>
#include <QTimer>

#include <memory>

#include "common/DataSizeFormatter.h"
#include "common/DownloadIntegrity.h"
#include "common/GitHubMirrorHelper.h"
#include "common/UserAgent.h"
#include "services/ServiceTimeouts.h"

namespace {

// Geo files (geoip.dat is ~17 MB) are large downloads, so they share the
// large-download budget with the core packages instead of the 30 s metadata
// budget: below ~4.5 Mbps a 30 s timeout could never finish one.

// Some geo downloads carry no published digest to verify against (the
// sing-geosite rule-sets), so content sanity is the only integrity gate
// there, and it stays as a second gate where a digest does exist: an HTML
// error page or a truncated body from a mirror must not overwrite a good
// file, and discarding it here lets the next source be tried instead of
// failing the whole update on one bad copy. Real geoip/geosite
// databases are megabytes; the floors below only reject error pages and
// stubs, they are not size expectations.
QString validateGeoContent(const QString& fileName, const QByteArray& content)
{
    const QByteArray trimmed = content.trimmed();
    if (trimmed.startsWith('<')) {
        return QCoreApplication::translate(
            "GeoResourceUpdateService",
            "Downloaded %1 is an HTML page, not geo data; discarding it.")
            .arg(fileName);
    }
    const QString lowerName = fileName.toLower();
    qint64 minimumBytes = 1024;
    if (lowerName.endsWith(QStringLiteral(".dat"))
        || lowerName.endsWith(QStringLiteral(".metadb"))) {
        minimumBytes = 100 * 1024;
    }
    if (content.size() < minimumBytes) {
        return QCoreApplication::translate(
            "GeoResourceUpdateService",
            "Downloaded %1 is only %2 bytes and looks truncated; discarding it.")
            .arg(fileName)
            .arg(content.size());
    }
    return {};
}

void reportProgress(
    const GeoResourceUpdateService::ProgressHandler& progressHandler,
    const QString& message)
{
    if (progressHandler && !message.trimmed().isEmpty()) {
        progressHandler(message);
    }
}

} // namespace

OperationResult GeoResourceDownload::downloadBytes(
    const QUrl& url,
    const QString& fileName,
    QByteArray* content,
    const GeoResourceUpdateService::DownloadHandler& downloadHandler,
    const GeoResourceUpdateService::ProgressHandler& progressHandler,
    bool officialFirst,
    QUrl* downloadedFrom)
{
    if (content == nullptr) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo download buffer is unavailable."));
    }

    if (!url.isValid() || url.scheme().trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo download URL is invalid."));
    }

    // Origin first, mirrors as fallback, for the metadata and the data
    // alike: a geo file with no published digest has nothing anchoring a
    // mirror copy, so a mirror is only trusted when the origin is
    // unreachable (and its bytes still pass validateGeoContent and, where
    // one exists, the digest check in the caller). `officialFirst` still
    // distinguishes the two callers below: the metadata fetch it marks is
    // capped as metadata and exempt from the geo content floors, which a
    // small JSON document would fail.
    const qint64 maxBytes = officialFirst
        ? DownloadLimits::kMetadataBytes
        : DownloadLimits::kGeoResourceBytes;
    QString lastError;
    const QList<QUrl> candidateUrls = buildGitHubOfficialFirstCandidateUrls(url);
    for (const QUrl& candidateUrl : candidateUrls) {
        // Honor cancellation requested by AppBootstrap::waitForBackgroundThreads()
        // at shutdown so we stop trying additional mirrors when the app is exiting.
        QThread* const currentThread = QThread::currentThread();
        if (currentThread != nullptr && currentThread->isInterruptionRequested()) {
            return OperationResult::cancel(lastError.isEmpty()
                ? QCoreApplication::translate("GeoResourceUpdateService", "Geo update cancelled by shutdown.")
                : lastError);
        }

        reportProgress(
            progressHandler,
            QCoreApplication::translate("GeoResourceUpdateService", "Trying download source: %1")
                .arg(candidateUrl.toString()));

        if (downloadHandler) {
            const OperationResult result = downloadHandler(candidateUrl, content);
            if (result.success && content->size() > maxBytes) {
                lastError = QCoreApplication::translate(
                    "GeoResourceUpdateService",
                    "Download exceeded the %1 MB size limit and was aborted.")
                    .arg(maxBytes / (1024 * 1024));
                content->clear();
                continue;
            }
            if (result.success) {
                if (!officialFirst) {
                    const QString validationError = validateGeoContent(fileName, *content);
                    if (!validationError.isEmpty()) {
                        lastError = validationError;
                        content->clear();
                        continue;
                    }
                }
                if (downloadedFrom != nullptr) {
                    *downloadedFrom = candidateUrl;
                }
                reportProgress(
                    progressHandler,
                    QCoreApplication::translate("GeoResourceUpdateService", "Downloaded %1 (%2).")
                        .arg(fileName, formatByteCount(static_cast<quint64>(content->size()))));
                return result;
            }

            lastError = result.message;
            continue;
        }

        QNetworkAccessManager manager;
        QNetworkRequest request(candidateUrl);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, fallbackUserAgent());

        bool timedOut = false;
        bool tooLarge = false;
        bool cancelled = false;
        QEventLoop loop;
        QTimer timeoutTimer;
        QTimer cancellationTimer;
        cancellationTimer.setInterval(ServiceTimeouts::kCancellationPollIntervalMs);
        timeoutTimer.setSingleShot(true);

        bool stalledBeforeFirstByte = false;
        QNetworkReply* reply = manager.get(request);
        // The first-byte clock. A source that has sent nothing yet is the one case the
        // large-download budget must not cover: on a network that drops packets to the
        // origin instead of refusing them, the official-first order waited the full 180 s
        // per file before falling back to a mirror, and a first activation on a plain build
        // has eighteen rule-set files to fetch. Cancelled by the first header or body byte;
        // after that the transfer budget is the right one.
        QTimer firstByteTimer;
        firstByteTimer.setSingleShot(true);
        QObject::connect(&firstByteTimer, &QTimer::timeout, reply, [&]() {
            stalledBeforeFirstByte = true;
            reply->abort();
            loop.quit();
        });
        QObject::connect(reply, &QNetworkReply::metaDataChanged, reply, [&firstByteTimer]() {
            firstByteTimer.stop();
        });
        QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
                         [&firstByteTimer](qint64, qint64) { firstByteTimer.stop(); });
        firstByteTimer.start(ServiceTimeouts::kGeoFirstByteTimeoutMs);
        auto lastReportedPercent = std::make_shared<int>(-1);
        auto lastReportedBytes = std::make_shared<qint64>(0);
        QObject::connect(
            reply,
            &QNetworkReply::downloadProgress,
            reply,
            [reply, &tooLarge, maxBytes, fileName, progressHandler, lastReportedPercent, lastReportedBytes](qint64 bytesReceived, qint64 bytesTotal) {
                if (bytesReceived < 0) {
                    return;
                }
                if (bytesReceived > maxBytes) {
                    tooLarge = true;
                    reply->abort();
                    return;
                }

                if (bytesTotal > 0) {
                    const int percent = static_cast<int>((bytesReceived * 100) / bytesTotal);
                    if (percent < 100
                        && *lastReportedPercent >= 0
                        && percent - *lastReportedPercent < 5) {
                        return;
                    }

                    *lastReportedPercent = percent;
                    reportProgress(
                        progressHandler,
                        QCoreApplication::translate("GeoResourceUpdateService", "Downloading %1... %2% (%3/%4)")
                            .arg(fileName)
                            .arg(percent)
                            .arg(formatByteCount(static_cast<quint64>(bytesReceived)))
                            .arg(formatByteCount(static_cast<quint64>(bytesTotal))));
                    return;
                }

                constexpr qint64 kUnknownTotalProgressStepBytes = 512 * 1024;
                if (bytesReceived < kUnknownTotalProgressStepBytes
                    || bytesReceived - *lastReportedBytes < kUnknownTotalProgressStepBytes) {
                    return;
                }

                *lastReportedBytes = bytesReceived;
                reportProgress(
                    progressHandler,
                    QCoreApplication::translate("GeoResourceUpdateService", "Downloading %1... %2")
                        .arg(fileName, formatByteCount(static_cast<quint64>(bytesReceived))));
            });
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&]() {
            timedOut = true;
            reply->abort();
            loop.quit();
        });
        QObject::connect(&cancellationTimer, &QTimer::timeout, &loop, [&]() {
            if (QThread::currentThread()->isInterruptionRequested()) {
                cancelled = true;
                reply->abort();
                loop.quit();
            }
        });
        cancellationTimer.start();
        timeoutTimer.start(ServiceTimeouts::kLargeDownloadTimeoutMs);
        loop.exec();
        timeoutTimer.stop();
        cancellationTimer.stop();
        if (cancelled || QThread::currentThread()->isInterruptionRequested()) {
            reply->abort();
            return OperationResult::cancel(
                QCoreApplication::translate("GeoResourceUpdateService", "Geo update cancelled by shutdown."));
        }

        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (tooLarge) {
            reply->deleteLater();
            lastError = QCoreApplication::translate(
                "GeoResourceUpdateService",
                "Download exceeded the %1 MB size limit and was aborted.")
                .arg(maxBytes / (1024 * 1024));
            continue;
        }
        if (stalledBeforeFirstByte) {
            reply->deleteLater();
            reportProgress(
                progressHandler,
                QCoreApplication::translate(
                    "GeoResourceUpdateService",
                    "Source sent nothing within %1 s, trying the next one.")
                    .arg(ServiceTimeouts::kGeoFirstByteTimeoutMs / 1000));
            lastError = QCoreApplication::translate(
                "GeoResourceUpdateService", "Geo download source unreachable.");
            continue;
        }
        if (timedOut) {
            reply->deleteLater();
            lastError = QCoreApplication::translate("GeoResourceUpdateService", "Geo download timed out.");
            continue;
        }

        if (reply->error() != QNetworkReply::NoError) {
            const QString errorText = reply->errorString();
            reply->deleteLater();
            lastError = statusCode > 0
                ? QCoreApplication::translate("GeoResourceUpdateService", "HTTP %1: %2")
                      .arg(statusCode)
                      .arg(errorText)
                : errorText;
            continue;
        }

        *content = reply->readAll();
        reply->deleteLater();

        if (content->size() > maxBytes) {
            content->clear();
            lastError = QCoreApplication::translate(
                "GeoResourceUpdateService",
                "Download exceeded the %1 MB size limit and was aborted.")
                .arg(maxBytes / (1024 * 1024));
            continue;
        }
        if (statusCode >= 400) {
            lastError = QCoreApplication::translate("GeoResourceUpdateService", "HTTP %1").arg(statusCode);
            continue;
        }
        if (!officialFirst) {
            const QString validationError = validateGeoContent(fileName, *content);
            if (!validationError.isEmpty()) {
                lastError = validationError;
                content->clear();
                continue;
            }
        }

        if (downloadedFrom != nullptr) {
            *downloadedFrom = candidateUrl;
        }
        reportProgress(
            progressHandler,
            QCoreApplication::translate("GeoResourceUpdateService", "Downloaded %1 (%2).")
                .arg(fileName, formatByteCount(static_cast<quint64>(content->size()))));
        return OperationResult::ok();
    }

    return OperationResult::fail(lastError.isEmpty()
            ? QCoreApplication::translate("GeoResourceUpdateService", "Geo download failed.")
            : lastError);
}
