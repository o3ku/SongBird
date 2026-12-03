#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QStringList>

class QUdpSocket;
class QTimer;

// One question: does a UDP datagram sent from this machine right now come back?
//
// The answer has to come from a real socket rather than from reading the core's log, because the
// interesting failure is silent: a node that cannot relay UDP drops the packet and logs nothing
// at the level this app runs the core at. A STUN binding request is the cheapest datagram that
// provably came back -- the response carries a transaction id this side invented, so nothing but
// the intended server can fake an answer.
//
// It is deliberately not a gate. A probe that fails proves "UDP did not work this time", which is
// enough to warn and not enough to change a setting behind the user's back.
class UdpRelayProbe final : public QObject
{
    Q_OBJECT

public:
    struct Endpoint {
        QString host;
        quint16 port = 3478;
    };

    struct Result {
        bool answered = false;
        // The address the STUN server saw as the sender, when the answer carried one. This is the
        // fact the leak check is built on: equal to the proxy exit means UDP is inside the tunnel,
        // equal to the direct baseline means it is not.
        QString mappedIp;
        int latencyMs = 0;
        // The endpoint that answered, or the last one tried when none did.
        QString endpoint;
        QString error;
    };

    // Two independent operators on purpose: one blocked STUN server must not carry the verdict.
    static QList<Endpoint> defaultEndpoints();
    // Per-endpoint budget. Long enough for a proxied round trip across an ocean, short enough
    // that the whole probe finishes while the user is still looking at the activation result.
    static constexpr int kEndpointTimeoutMs = 3000;
    // The binding request this side sends: 20 bytes, no attributes.
    static QByteArray buildBindingRequest(const QByteArray& transactionId);
    // True when `datagram` is a binding success response that echoes `transactionId`.
    static bool isBindingSuccess(const QByteArray& datagram, const QByteArray& transactionId);
    // The IPv4 address from the XOR-MAPPED-ADDRESS attribute (RFC 5389), or an empty string when
    // the answer carries none. Any other attribute is skipped rather than guessed at.
    static QString mappedIpv4(const QByteArray& datagram);

    explicit UdpRelayProbe(QObject* parent = nullptr);
    UdpRelayProbe(QList<Endpoint> endpoints, QObject* parent = nullptr);

    // Starts (or restarts) the probe. `finished` is emitted exactly once per start().
    void start();
    void abort();
    // Per-endpoint budget, as an argument for the same reason every other deadline in this
    // codebase is one: production keeps kEndpointTimeoutMs, and a test that cannot shorten it
    // cannot assert on the silent branch without spending the real three seconds doing it.
    void setEndpointTimeoutMs(int ms) { endpointTimeoutMs_ = ms > 0 ? ms : kEndpointTimeoutMs; }

signals:
    void finished(UdpRelayProbe::Result result);

private:
    void tryEndpoint(int index);
    void sendTo(const QHostAddress& address);
    void finish(bool answered, const QString& error);

    QList<Endpoint> endpoints_;
    QUdpSocket* socket_ = nullptr;
    QTimer* timeout_ = nullptr;
    QElapsedTimer elapsed_;
    QByteArray transactionId_;
    int endpointIndex_ = 0;
    QString pendingLabel_;
    QString answeredMappedIp_;
    int endpointTimeoutMs_ = kEndpointTimeoutMs;
    bool running_ = false;
};
