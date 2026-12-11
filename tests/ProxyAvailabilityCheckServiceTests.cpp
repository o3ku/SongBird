#include <QtTest>

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThreadPool>

#include <atomic>

#include "services/ProxyAvailabilityCheckService.h"

// What used to be here, and why it is gone
// ----------------------------------------
// This file's only case was `checkRejectsTunMode`, which asserted that `check()` refuses when
// `ProxyAvailabilityCheckConfig::tunEnabled` is set. That guard was wrong, and both the guard and
// the field have been removed:
//
//   * every backend's *main* client config adds the HTTP inbound unconditionally --
//     SingBoxCoreBackend::buildInbounds, XrayCoreBackend::buildInbounds and
//     MihomoConfigFragments all append it with no TUN condition;
//   * the TUN sidecar core is built with AuxiliaryTunRouting::RelayToLocalProxy
//     (ClientConfigWriter::generateClientConfigs), i.e. it relays *into* that inbound, so the
//     inbound cannot be absent while TUN is on;
//   * A caller used to work around the guard by hardcoding `tunEnabled = false` -- a
//     caller lying to the service, which is what made the guard look load-bearing.
//
// So there is no longer any "TUN mode is rejected" behaviour to pin. Do not re-add that case: it
// would only be testable by re-adding the field.
//
// What is covered where
// ---------------------
// The success path is covered end to end by EndToEndSmokeTests, which starts a real sing-box core
// and asserts `availabilityResult.success`. The cases below are the fast, deterministic failure
// branches -- the ones that return before any socket work.
//
// Deliberately NOT covered here: the connect-then-wait path. `checkViaHttpProxy` retries
// `waitForConnected` for the full 30 s timeout, because it doubles as a "wait for the inbound to
// come up" readiness wait, so any test of it either takes 30 s or needs a responding server on a
// second thread. That cost is not worth paying for a branch the smoke test already reaches.
class ProxyAvailabilityCheckServiceTests : public QObject {
    Q_OBJECT

private slots:
    void failsImmediatelyForANonPositiveHttpPort();
    void failsImmediatelyWhenTheHttpPortOverflows();
    void reportsTheAvailabilityMessageWhenItFails();
    void injectedTimeoutBoundsTheWaitAgainstASilentProxy();
    void workerThreadReusesOneManagerAndFollowsTheProxyPort();
};

void ProxyAvailabilityCheckServiceTests::failsImmediatelyForANonPositiveHttpPort()
{
    ProxyAvailabilityCheckConfig config;
    config.httpPort = 0;

    ProxyAvailabilityCheckService service;

    QElapsedTimer timer;
    timer.start();
    const OperationResult result = service.check(config);
    const qint64 elapsedMs = timer.elapsed();

    QVERIFY(!result.success);
    QVERIFY(!result.message.isEmpty());
    // The point of the case is that it short-circuits: an invalid port must be rejected before any
    // socket is opened, otherwise the caller waits out the 30 s timeout for a config that can
    // never work.
    QVERIFY2(elapsedMs < 5000, qPrintable(QStringLiteral("took %1 ms").arg(elapsedMs)));
}

void ProxyAvailabilityCheckServiceTests::failsImmediatelyWhenTheHttpPortOverflows()
{
    ProxyAvailabilityCheckConfig config;
    // The service no longer derives `localPort + 1` itself, so the overflow is asserted on the
    // value it is actually given rather than through a base port that used to overflow.
    config.httpPort = 70000;

    ProxyAvailabilityCheckService service;

    QElapsedTimer timer;
    timer.start();
    const OperationResult result = service.check(config);
    const qint64 elapsedMs = timer.elapsed();

    QVERIFY(!result.success);
    QVERIFY(!result.message.isEmpty());
    QVERIFY2(elapsedMs < 5000, qPrintable(QStringLiteral("took %1 ms").arg(elapsedMs)));
}

void ProxyAvailabilityCheckServiceTests::reportsTheAvailabilityMessageWhenItFails()
{
    ProxyAvailabilityCheckConfig config;
    config.httpPort = 0;

    ProxyAvailabilityCheckService service;
    const OperationResult result = service.check(config);

    // The message is what the caller shows and logs, so it has to stay the availability sentence
    // and not drift into something a caller would have to parse.
    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("Availability check")));
}


// The timeout field exists so a test (and the memory soak) can drive the
// wait-for-a-response path in milliseconds; the production default stays 30 s.
// A silent "proxy" -- one that accepts the TCP connection and then says
// nothing -- is the state the health watch sees against a dead node, and this
// case pins both that the wait is bounded by the injected value and that the
// result is the availability failure rather than an exception-shaped error.
void ProxyAvailabilityCheckServiceTests::injectedTimeoutBoundsTheWaitAgainstASilentProxy()
{
    QTcpServer silentProxy;
    QVERIFY(silentProxy.listen(QHostAddress::LocalHost, 0));
    QList<QTcpSocket*> swallowed;
    QObject::connect(&silentProxy, &QTcpServer::newConnection, &silentProxy, [&]() {
        while (silentProxy.hasPendingConnections()) {
            QTcpSocket* socket = silentProxy.nextPendingConnection();
            swallowed.append(socket);
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
                socket->readAll(); // accept and swallow, never answer
            });
        }
    });

    ProxyAvailabilityCheckConfig config;
    config.httpPort = silentProxy.serverPort();
    config.speedPingTestUrl = QStringLiteral("http://www.google.com/generate_204");
    config.timeoutMs = 250;

    const ProxyAvailabilityCheckService service;
    QElapsedTimer timer;
    timer.start();
    const OperationResult result = service.check(config);
    const qint64 elapsedMs = timer.elapsed();

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("Availability check")));
    QVERIFY2(elapsedMs >= 200 && elapsedMs < 5000,
             qPrintable(QStringLiteral("took %1 ms").arg(elapsedMs)));

    for (QTcpSocket* socket : swallowed) {
        socket->abort();
        delete socket;
    }
}

namespace {

// An HTTP proxy that refuses every CONNECT with a 502 and closes: enough for the https branch to
// reach the proxy and fail fast, without TLS or a network.
class RefusingConnectProxy final {
public:
    bool start()
    {
        if (!server_.listen(QHostAddress::LocalHost, 0)) {
            return false;
        }
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this]() {
            while (server_.hasPendingConnections()) {
                QTcpSocket* socket = server_.nextPendingConnection();
                ++connections_;
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
                    const QByteArray request = socket->readAll();
                    if (request.contains("\r\n\r\n")) {
                        socket->write("HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        socket->disconnectFromHost();
                    }
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        return true;
    }

    int port() const { return server_.serverPort(); }
    int connections() const { return connections_; }

private:
    QTcpServer server_;
    int connections_ = 0;
};

} // namespace

// The health watch runs every check on one pooled thread. A manager per check used to start and
// join Qt's internal network thread each time; the manager is now kept per worker thread. This
// pins the reuse, that the proxy port is still taken from each check's config (a reused manager
// must not keep dialling the old inbound), and that the GUI thread keeps a per-call manager.
void ProxyAvailabilityCheckServiceTests::workerThreadReusesOneManagerAndFollowsTheProxyPort()
{
    RefusingConnectProxy firstProxy;
    RefusingConnectProxy secondProxy;
    QVERIFY(firstProxy.start());
    QVERIFY(secondProxy.start());

    QThreadPool pool;
    pool.setMaxThreadCount(1);
    pool.setExpiryTimeout(-1);

    const ProxyAvailabilityCheckService service;
    const auto runOnPool = [&pool, &service](int httpPort, const QNetworkAccessManager** managerOut) {
        std::atomic_bool done{false};
        bool success = true;
        pool.start([&service, httpPort, managerOut, &done, &success]() {
            ProxyAvailabilityCheckConfig config;
            config.httpPort = httpPort;
            config.speedPingTestUrl = QStringLiteral("https://www.google.com/generate_204");
            config.timeoutMs = 5000;
            success = service.check(config).success;
            *managerOut = ProxyAvailabilityCheckService::sharedManagerForCurrentThread();
            done = true;
        });
        // The proxies live on this thread, so it has to keep serving them while the check runs.
        QElapsedTimer timer;
        timer.start();
        while (!done && timer.elapsed() < 10000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        // Not waitForDone(): in Qt 5 that also joins the pool's threads, and the point here is
        // that the next check lands on the same, still-running thread -- as in the health watch.
        while (pool.activeThreadCount() > 0 && timer.elapsed() < 10000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        return done && !success;
    };

    const QNetworkAccessManager* firstManager = nullptr;
    const QNetworkAccessManager* secondManager = nullptr;
    const QNetworkAccessManager* thirdManager = nullptr;
    QVERIFY(runOnPool(firstProxy.port(), &firstManager));
    QVERIFY(runOnPool(firstProxy.port(), &secondManager));
    QVERIFY(firstManager != nullptr);
    QCOMPARE(secondManager, firstManager);
    QTRY_COMPARE(firstProxy.connections(), 2);

    QVERIFY(runOnPool(secondProxy.port(), &thirdManager));
    QCOMPARE(thirdManager, firstManager);
    QTRY_COMPARE(secondProxy.connections(), 1);
    QCOMPARE(firstProxy.connections(), 2);

    // The GUI thread never keeps one: its storage would outlive the application object.
    ProxyAvailabilityCheckConfig config;
    config.httpPort = firstProxy.port();
    config.speedPingTestUrl = QStringLiteral("https://www.google.com/generate_204");
    config.timeoutMs = 5000;
    QVERIFY(!service.check(config).success);
    QVERIFY(ProxyAvailabilityCheckService::sharedManagerForCurrentThread() == nullptr);
}

QTEST_MAIN(ProxyAvailabilityCheckServiceTests)

#include "ProxyAvailabilityCheckServiceTests.moc"
