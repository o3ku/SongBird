#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QUrl>

#include "services/CoreControlApiParsing.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

// Polling client for the running core's Clash-compatible control API
// (sing-box `experimental.clash_api`, mihomo `external-controller`).
//
// This is a display-only observer: it reads the selector group's current
// outbound and the traffic totals, and never writes to the core. Every
// failure -- connection refused while the core is still starting, a 401 from
// a stale secret, a malformed body -- degrades silently to "unavailable" and
// the next poll simply tries again; nothing here may surface an error to the
// user or feed a start/stop decision. A failed poll also clears the last
// reported selection, so the status bar never keeps showing a group node
// the client can no longer confirm.
//
// The endpoint port is probed, not reserved, so another process can win
// the race and squat it. With a secret configured, no response is trusted
// until the endpoint proves it enforces that secret: a probe carrying a
// deliberately wrong secret must be rejected (401/403). An endpoint that
// answers it successfully is not this session's core -- a squatter or a
// foreign Clash API -- and its traffic and selection are never reported.
//
// Rates come from differencing the cumulative /connections totals between
// polls rather than from /traffic, which streams one sample per second and
// would pin a reply open for the whole session. The connection count rides
// along in the same response, so one request per interval covers both.
//
// Threading: lives on the GUI thread like the other QNetworkAccessManager
// users; all signals are emitted from that thread.
class CoreControlApiClient final : public QObject
{
    Q_OBJECT

public:
    struct Endpoint {
        // e.g. http://127.0.0.1:<port>; a trailing slash is tolerated.
        QUrl baseUrl;
        // Sent as `Authorization: Bearer <secret>` when non-empty. Must match
        // the secret written into the generated core config.
        QString secret;
        // Selector group to read `now` from (GET /proxies/<group>). Empty
        // disables the selection poll and only traffic is reported.
        QString proxyGroup;
        int pollIntervalMs = 1000;
    };

    explicit CoreControlApiClient(QObject* parent = nullptr);
    ~CoreControlApiClient() override;

    // Starts (or restarts, with a fresh endpoint) polling. The first poll
    // runs immediately rather than after one interval, so a core that is
    // already up shows data without a dead second. An invalid base URL
    // leaves the client stopped.
    void start(const Endpoint& endpoint);
    // Stops polling and abandons any in-flight replies; no signal is
    // emitted for them afterwards.
    void stop();
    bool isRunning() const;

    // Whether the connection detail rows are wanted right now, asked on
    // every /connections answer. Unset means always wanted. The composition
    // root points this at the connections panel's visibility: while nobody
    // is looking at the table, the detail rows are neither built nor
    // emitted, and only the totals (the traffic rate and the count, which
    // the status bar shows) are read. A connection that opens and closes
    // entirely while the panel is hidden therefore never appears in its
    // recently-closed list; one that was open when it hid is still diffed
    // into that list by the first visible snapshot.
    using ConnectionDetailsWanted = std::function<bool()>;
    void setConnectionDetailsWanted(ConnectionDetailsWanted wanted);

    // Polls immediately instead of waiting for the next interval, for the
    // moment the connections panel becomes visible: its table would
    // otherwise show the stale snapshot for up to a second. A no-op while
    // stopped; in-flight requests are not duplicated.
    void pollNow();

    // Asks the core to close one live connection (DELETE
    // /connections/<id>). Fire-and-forget: the next poll shows the result.
    // A no-op while stopped or for an empty id.
    void closeConnection(const QString& id);

signals:
    // Emitted only when the selection actually changes, including the first
    // successful read after start(). An empty `now` means the selection
    // could no longer be confirmed (a failed poll, or the endpoint failed
    // secret validation) and any displayed group node must be cleared.
    void currentSelectionChanged(const QString& proxyGroup, const QString& now);
    // Emitted on every successful /connections poll. The first sample after
    // start() (and the first after the totals reset under a restarted core)
    // has no predecessor to difference against and reports zero rates with a
    // real connection count.
    void trafficUpdated(qint64 upBytesPerSecond, qint64 downBytesPerSecond, int connectionCount);
    // The live connection detail from the same poll, for the connections
    // table. Emitted alongside trafficUpdated on every successful poll
    // whose details were wanted (see setConnectionDetailsWanted).
    void connectionsUpdated(const QVector<CoreControlApiParsing::ConnectionInfo>& connections);
    // Emitted on transitions only, driven by the /connections poll: true on
    // its first success, false when it fails after having succeeded. The
    // selection poll never drives this, so a routing mode without the named
    // group does not read as an outage.
    // A client that has never succeeded stays silent, so starting it against
    // a core that is not up yet does not flash an unavailable state.
    void availabilityChanged(bool available);

private:
    void poll();
    void pollSelection(quint64 generation);
    void pollConnections(quint64 generation);
    // Wrong-secret probe: the endpoint must reject it before any of its
    // answers are trusted (see the class comment).
    void verifySecretEnforced(quint64 generation);
    QNetworkReply* sendGet(const QString& path, const QString& secretOverride = {});
    void notePollResult(bool success);
    void clearSelection();
    void resetTrafficBaseline();
    bool secretTrusted() const;

    QNetworkAccessManager* network_ = nullptr;
    QTimer* pollTimer_ = nullptr;
    Endpoint endpoint_;
    ConnectionDetailsWanted connectionDetailsWanted_;
    bool running_ = false;
    // Bumped on every start()/stop() so a reply issued for a previous
    // endpoint (or before a stop) can be told apart from a current one when
    // it finishes late; aborting alone is not enough because the finished
    // signal may already be queued.
    quint64 generation_ = 0;
    bool selectionInFlight_ = false;
    bool connectionsInFlight_ = false;
    bool verificationInFlight_ = false;
    // True once the wrong-secret probe was rejected. Reset on start() and
    // whenever a poll fails, so a core that comes back on the same port
    // (crash restart) has to prove itself again before it is trusted.
    bool secretVerified_ = false;
    QString lastSelection_;
    bool available_ = false;
    bool hasTrafficBaseline_ = false;
    CoreControlApiParsing::ConnectionsTotals lastTotals_;
    QElapsedTimer lastTotalsTimer_;
};
