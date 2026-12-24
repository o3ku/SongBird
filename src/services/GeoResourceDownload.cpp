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

namespace {

constexpr int kGeoDownloadTimeoutMs = 30000;

// Geo downloads carry no published digest to verify against, so content
// sanity is the only integrity gate: an HTML error page or a truncated
// body from a mirror must not overwrite a good file. Real geoip/geosite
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
    const GeoResourceUpdateService::ProgressHandler& progressHandler)
{
    if (content == nullptr) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo download buffer is unavailable."));
    }

    if (!url.isValid() || url.scheme().trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo download URL is invalid."));
    }

    QString lastError;
    // Origin first, mirrors as fallback: unlike core/app packages there is
    // no digest anchoring a mirror copy, so a mirror is only trusted when
    // the origin is unreachable (and its bytes still pass validateGeoContent).
    const QList<QUrl> candidateUrls = buildGitHubMetadataCandidateUrls(url);
    for (const QUrl& candidateUrl : candidateUrls) {
        // Honor cancellation requested by AppBootstrap::waitForBackgroundThreads()
        // at shutdown so we stop trying additional mirrors when the app is exiting.
        QThread* const currentThread = QThread::currentThread();
        if (currentThread != nullptr && currentThread->isInterruptionRequested()) {
            return OperationResult::fail(lastError.isEmpty()
                ? QCoreApplication::translate("GeoResourceUpdateService", "Geo update cancelled by shutdown.")
                : lastError);
        }

        reportProgress(
            progressHandler,
            QCoreApplication::translate("GeoResourceUpdateService", "Trying download source: %1")
                .arg(candidateUrl.toString()));

        if (downloadHandler) {
            const OperationResult result = downloadHandler(candidateUrl, content);
            if (result.success && content->size() > DownloadLimits::kGeoResourceBytes) {
                lastError = QCoreApplication::translate(
                    "GeoResourceUpdateService",
                    "Download exceeded the %1 MB size limit and was aborted.")
                    .arg(DownloadLimits::kGeoResourceBytes / (1024 * 1024));
                content->clear();
                continue;
            }
            if (result.success) {
                const QString validationError = validateGeoContent(fileName, *content);
                if (!validationError.isEmpty()) {
                    lastError = validationError;
                    content->clear();
                    continue;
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
        QEventLoop loop;
        QTimer timeoutTimer;
        timeoutTimer.setSingleShot(true);

        QNetworkReply* reply = manager.get(request);
        auto lastReportedPercent = std::make_shared<int>(-1);
        auto lastReportedBytes = std::make_shared<qint64>(0);
        QObject::connect(
            reply,
            &QNetworkReply::downloadProgress,
            reply,
            [reply, &tooLarge, fileName, progressHandler, lastReportedPercent, lastReportedBytes](qint64 bytesReceived, qint64 bytesTotal) {
                if (bytesReceived < 0) {
                    return;
                }
                if (bytesReceived > DownloadLimits::kGeoResourceBytes) {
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
        timeoutTimer.start(kGeoDownloadTimeoutMs);
        loop.exec();
        timeoutTimer.stop();

        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (tooLarge) {
            reply->deleteLater();
            lastError = QCoreApplication::translate(
                "GeoResourceUpdateService",
                "Download exceeded the %1 MB size limit and was aborted.")
                .arg(DownloadLimits::kGeoResourceBytes / (1024 * 1024));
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

        if (content->size() > DownloadLimits::kGeoResourceBytes) {
            content->clear();
            lastError = QCoreApplication::translate(
                "GeoResourceUpdateService",
                "Download exceeded the %1 MB size limit and was aborted.")
                .arg(DownloadLimits::kGeoResourceBytes / (1024 * 1024));
            continue;
        }
        if (statusCode >= 400) {
            lastError = QCoreApplication::translate("GeoResourceUpdateService", "HTTP %1").arg(statusCode);
            continue;
        }
        const QString validationError = validateGeoContent(fileName, *content);
        if (!validationError.isEmpty()) {
            lastError = validationError;
            content->clear();
            continue;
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
