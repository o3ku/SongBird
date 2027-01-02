#include "services/CoreControlApiClient.h"

#include <utility>

#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace {

// A loopback control API answers in milliseconds or not at all; anything
// slower is a core that is wedged or a port now owned by something else.
// Aborting keeps a hung reply from pinning the in-flight flag forever.
constexpr int kRequestTimeoutMs = 3000;
constexpr int kMinimumPollIntervalMs = 250;
// /connections grows with the live connection count, so the cap is generous;
// it exists only to bound a misbehaving endpoint's memory use.
constexpr qint64 kMaximumResponseBytes = 16 * 1024 * 1024;

bool isUsableBaseUrl(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty()
        && (url.scheme() == QStringLiteral("http")
            || url.scheme() == QStringLiteral("https"));
}

bool replySucceeded(QNetworkReply* reply)
{
    if (reply->error() != QNetworkReply::NoError) {
        return false;
    }
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return status >= 200 && status < 300;
}

} // namespace

CoreControlApiClient::CoreControlApiClient(QObject* parent)
    : QObject(parent)
    , network_(new QNetworkAccessManager(this))
    , pollTimer_(new QTimer(this))
{
    // The control API is loopback-only by construction; never let an
    // application-wide proxy setting route the request through the very
    // core it observes.
    network_->setProxy(QNetworkProxy::NoProxy);
    connect(pollTimer_, &QTimer::timeout, this, [this]() {
        poll();
    });
}

CoreControlApiClient::~CoreControlApiClient() = default;

void CoreControlApiClient::start(const Endpoint& endpoint)
{
    stop();
    if (!isUsableBaseUrl(endpoint.baseUrl)) {
        return;
    }
    endpoint_ = endpoint;
    running_ = true;
    pollTimer_->start(qMax(endpoint.pollIntervalMs, kMinimumPollIntervalMs));
    poll();
}

void CoreControlApiClient::stop()
{
    ++generation_;
    running_ = false;
    pollTimer_->stop();
    selectionInFlight_ = false;
    connectionsInFlight_ = false;
    verificationInFlight_ = false;
    secretVerified_ = false;
    lastSelection_.clear();
    available_ = false;
    resetTrafficBaseline();
}

bool CoreControlApiClient::isRunning() const
{
    return running_;
}

void CoreControlApiClient::setConnectionDetailsWanted(ConnectionDetailsWanted wanted)
{
    connectionDetailsWanted_ = std::move(wanted);
}

void CoreControlApiClient::pollNow()
{
    poll();
}

bool CoreControlApiClient::secretTrusted() const
{
    return endpoint_.secret.isEmpty() || secretVerified_;
}

void CoreControlApiClient::poll()
{
    if (!running_) {
        return;
    }
    const quint64 generation = generation_;
    if (!secretTrusted()) {
        // Nothing this endpoint says is reported until it proves it
        // enforces our secret; the probe repeats every interval, so a
        // core that binds the port late (or takes it back from a
        // squatter) is picked up without a restart of the client.
        if (!verificationInFlight_) {
            verifySecretEnforced(generation);
        }
        return;
    }
    if (!endpoint_.proxyGroup.isEmpty() && !selectionInFlight_) {
        pollSelection(generation);
    }
    if (!connectionsInFlight_) {
        pollConnections(generation);
    }
}

void CoreControlApiClient::verifySecretEnforced(quint64 generation)
{
    verificationInFlight_ = true;
    // Deliberately wrong, and guaranteed different from the real secret:
    // our own core must reject it, a squatter without the secret (or a
    // foreign API with no auth) answers it like any other request.
    QNetworkReply* reply = sendGet(
        QStringLiteral("/connections"),
        endpoint_.secret + QStringLiteral("-songbird-invalid"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        reply->deleteLater();
        if (generation != generation_) {
            return;
        }
        verificationInFlight_ = false;
        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) {
            secretVerified_ = true;
            poll();
            return;
        }
        if (replySucceeded(reply)) {
            // Answered a wrong secret: not this session's core. Report
            // nothing from it and drop any selection it may have fed us
            // before the port changed hands.
            clearSelection();
            resetTrafficBaseline();
            notePollResult(false);
        }
        // Anything else (connection refused while the core starts, a
        // timeout) leaves the endpoint unverified; the next interval
        // probes again.
    });
}

void CoreControlApiClient::clearSelection()
{
    if (lastSelection_.isEmpty()) {
        return;
    }
    lastSelection_.clear();
    emit currentSelectionChanged(endpoint_.proxyGroup, QString());
}

QNetworkReply* CoreControlApiClient::sendGet(
    const QString& path, const QString& secretOverride)
{
    QString base = endpoint_.baseUrl.toString(QUrl::StripTrailingSlash);
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    QNetworkRequest request(QUrl(base + path));
    request.setRawHeader("Accept", "application/json");
    const QString secret = secretOverride.isEmpty() ? endpoint_.secret : secretOverride;
    if (!secret.isEmpty()) {
        request.setRawHeader(
            "Authorization",
            QByteArrayLiteral("Bearer ") + secret.toUtf8());
    }
    QNetworkReply* reply = network_->get(request);
    QTimer::singleShot(kRequestTimeoutMs, reply, [reply]() {
        reply->abort();
    });
    return reply;
}

void CoreControlApiClient::pollSelection(quint64 generation)
{
    selectionInFlight_ = true;
    const QString group = endpoint_.proxyGroup;
    const QString path = QStringLiteral("/proxies/")
        + QString::fromLatin1(QUrl::toPercentEncoding(group));
    QNetworkReply* reply = sendGet(path);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, group]() {
        reply->deleteLater();
        if (generation != generation_) {
            return;
        }
        selectionInFlight_ = false;
        const QByteArray body = reply->readAll();
        if (!replySucceeded(reply) || body.size() > kMaximumResponseBytes) {
            // A missing group (a routing mode without a selector) is a
            // configuration shape, not an outage, and the traffic poll is
            // what drives availability -- but a selection we can no longer
            // confirm must not stay on screen as if it were current.
            clearSelection();
            return;
        }
        const std::optional<QString> now = CoreControlApiParsing::parseProxyNow(body);
        if (!now.has_value()) {
            clearSelection();
            return;
        }
        if (*now == lastSelection_) {
            return;
        }
        lastSelection_ = *now;
        emit currentSelectionChanged(group, *now);
    });
}

void CoreControlApiClient::pollConnections(quint64 generation)
{
    connectionsInFlight_ = true;
    QNetworkReply* reply = sendGet(QStringLiteral("/connections"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        reply->deleteLater();
        if (generation != generation_) {
            return;
        }
        connectionsInFlight_ = false;
        const QByteArray body = reply->readAll();
        if (!replySucceeded(reply) || body.size() > kMaximumResponseBytes) {
            // The endpoint stopped answering as our core: drop the stale
            // selection and make whatever binds the port next prove the
            // secret again before it is trusted.
            secretVerified_ = false;
            clearSelection();
            resetTrafficBaseline();
            notePollResult(false);
            return;
        }
        // One parse for totals and details, and the details only when
        // somebody is looking at the table: the body grows with the live
        // connection count, and this runs every second whether or not the
        // panel is open. Asked at answer time, not request time, so a panel
        // opened while the request was in flight still gets its rows.
        const bool detailsWanted = !connectionDetailsWanted_
            || connectionDetailsWanted_();
        const std::optional<CoreControlApiParsing::ConnectionsSnapshot> snapshot =
            CoreControlApiParsing::parseConnectionsSnapshot(body, detailsWanted);
        if (!snapshot.has_value()) {
            secretVerified_ = false;
            clearSelection();
            resetTrafficBaseline();
            notePollResult(false);
            return;
        }

        const CoreControlApiParsing::ConnectionsTotals& totals = snapshot->totals;
        qint64 upBytesPerSecond = 0;
        qint64 downBytesPerSecond = 0;
        const qint64 elapsedMs = lastTotalsTimer_.elapsed();
        if (hasTrafficBaseline_ && elapsedMs > 0
            && totals.uploadTotalBytes >= lastTotals_.uploadTotalBytes
            && totals.downloadTotalBytes >= lastTotals_.downloadTotalBytes) {
            upBytesPerSecond = (totals.uploadTotalBytes - lastTotals_.uploadTotalBytes)
                * 1000 / elapsedMs;
            downBytesPerSecond =
                (totals.downloadTotalBytes - lastTotals_.downloadTotalBytes)
                * 1000 / elapsedMs;
        }
        // Totals that went backwards mean the core restarted under us; the
        // sample still counts, it just becomes the new baseline instead of
        // producing a negative rate.
        lastTotals_ = totals;
        hasTrafficBaseline_ = true;
        lastTotalsTimer_.restart();

        notePollResult(true);
        emit trafficUpdated(upBytesPerSecond, downBytesPerSecond, totals.connectionCount);
        if (detailsWanted) {
            emit connectionsUpdated(snapshot->connections);
        }
    });
}

void CoreControlApiClient::notePollResult(bool success)
{
    if (success == available_) {
        return;
    }
    available_ = success;
    emit availabilityChanged(available_);
}

void CoreControlApiClient::resetTrafficBaseline()
{
    hasTrafficBaseline_ = false;
    lastTotals_ = {};
}

void CoreControlApiClient::closeConnection(const QString& id)
{
    if (!running_ || id.trimmed().isEmpty() || !secretTrusted()) {
        return;
    }
    QString base = endpoint_.baseUrl.toString(QUrl::StripTrailingSlash);
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    QNetworkRequest request(QUrl(base + QStringLiteral("/connections/")
        + QString::fromLatin1(QUrl::toPercentEncoding(id.trimmed()))));
    if (!endpoint_.secret.isEmpty()) {
        request.setRawHeader(
            "Authorization",
            QByteArrayLiteral("Bearer ") + endpoint_.secret.toUtf8());
    }
    QNetworkReply* reply = network_->deleteResource(request);
    QTimer::singleShot(kRequestTimeoutMs, reply, [reply]() {
        reply->abort();
    });
    connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}
