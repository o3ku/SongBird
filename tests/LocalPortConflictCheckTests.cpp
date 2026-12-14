#include <QtTest>

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

#include "appcore/CoreListenReadiness.h"
#include "common/LocalPortConflictCheck.h"

class LocalPortConflictCheckTests : public QObject {
    Q_OBJECT

private slots:
    void reportsFirstOccupiedPortInOrder();
    void derivesPortsFromOverrides();
    void skipsInvalidPortsInsteadOfReportingThem();
    void bindProbeSeesListeningPort();
    void bindProbeRejectsInvalidPorts();

    // The startup readiness wait (CoreListenReadiness) shares this target: it is the other half
    // of "is this loopback port in use", asked from the core's side.
    void readinessTrustsAListenerTableRowWithoutConnecting();
    void readinessConnectsOnEveryPollWithoutAListenerTable();
    void readinessFallsBackToConnectingWhileTheTableSaysNotYet();
    void readinessGivesUpAtTheTimeout();
    void readinessSeesARealListenerQuickly();
};

namespace {

// A scripted clock: every sleep advances it, every probe call is counted.
struct ScriptedReadiness {
    qint64 now = 0;
    int tableCalls = 0;
    int connectCalls = 0;
    int sleeps = 0;

    CoreListenReadiness::Probes probes(
        std::function<std::optional<bool>(int poll)> table,
        std::function<bool(int poll)> connectAnswer)
    {
        CoreListenReadiness::Probes probes;
        probes.listenerTable = [this, table](quint16) {
            const int poll = tableCalls++;
            return table ? table(poll) : std::optional<bool>{};
        };
        probes.connect = [this, connectAnswer](quint16, int timeoutMs) {
            ++connectCalls;
            now += timeoutMs;
            return connectAnswer ? connectAnswer(connectCalls) : false;
        };
        probes.sleep = [this](int ms) {
            ++sleeps;
            now += ms;
        };
        probes.elapsedMs = [this]() { return now; };
        return probes;
    }
};

} // namespace

void LocalPortConflictCheckTests::readinessTrustsAListenerTableRowWithoutConnecting()
{
    ScriptedReadiness script;
    const bool ready = CoreListenReadiness::waitUntilListening(10809, 8000,
        script.probes([](int poll) { return std::optional<bool>(poll >= 3); }, {}));
    QVERIFY(ready);
    QCOMPARE(script.connectCalls, 0);
    // Three misses at the 50 ms poll interval: the core is seen 150 ms after it starts listening
    // was possible, not up to 700 ms as with the old connect/sleep loop.
    QCOMPARE(script.sleeps, 3);
    QCOMPARE(script.now, qint64(3 * CoreListenReadiness::kPollIntervalMs));
}

void LocalPortConflictCheckTests::readinessConnectsOnEveryPollWithoutAListenerTable()
{
    ScriptedReadiness script;
    const bool ready = CoreListenReadiness::waitUntilListening(10809, 8000,
        script.probes({}, [](int call) { return call >= 4; }));
    QVERIFY(ready);
    QCOMPARE(script.connectCalls, 4);
    QCOMPARE(script.sleeps, 3);
}

void LocalPortConflictCheckTests::readinessFallsBackToConnectingWhileTheTableSaysNotYet()
{
    // A listener the IPv4 table does not show (or a table read that keeps failing) is still found,
    // by the periodic connect fallback.
    ScriptedReadiness script;
    const bool ready = CoreListenReadiness::waitUntilListening(10809, 8000,
        script.probes([](int) { return std::optional<bool>(false); }, [](int) { return true; }));
    QVERIFY(ready);
    QCOMPARE(script.connectCalls, 1);
    QCOMPARE(script.tableCalls, CoreListenReadiness::kConnectFallbackEveryPolls);
}

void LocalPortConflictCheckTests::readinessGivesUpAtTheTimeout()
{
    ScriptedReadiness script;
    QVERIFY(!CoreListenReadiness::waitUntilListening(10809, 1000,
        script.probes([](int) { return std::optional<bool>(false); }, {})));
    QVERIFY(script.now >= 1000);
    QVERIFY(script.now < 1000 + CoreListenReadiness::kPollIntervalMs + CoreListenReadiness::kConnectProbeTimeoutMs);

    QVERIFY(!CoreListenReadiness::waitUntilListening(0, 1000));
    QVERIFY(!CoreListenReadiness::waitUntilListening(10809, 0));
}

void LocalPortConflictCheckTests::readinessSeesARealListenerQuickly()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QElapsedTimer timer;
    timer.start();
    QVERIFY(CoreListenReadiness::waitUntilListening(server.serverPort(), 5000));
    QVERIFY2(timer.elapsed() < 1000, qPrintable(QString::number(timer.elapsed())));

    // A closed port answers the connect probe with "refused" -- but not on every platform, and
    // not at once. Right after QTcpServer::close() the BSD stack (macOS) can still complete a
    // loopback connect to the port for a moment, so the port that *was* listening is the wrong
    // A closed port answers the connect probe with "refused" -- but not on every platform, and
    // not at once. Right after QTcpServer::close() the BSD stack (macOS) can still complete a
    // loopback connect to the port for a moment, so the port that *was* listening is the wrong
    // witness for "not listening". A port this process never listened on is the honest one: an
    // outbound loopback connection gets its local port from the kernel's ephemeral range, nothing
    // is listening there, and closing the socket leaves no listener behind to half-accept.
    int neverListenedPort = 0;
    {
        QTcpServer sink;
        QVERIFY(sink.listen(QHostAddress::LocalHost, 0));
        QTcpSocket outbound;
        outbound.connectToHost(QHostAddress::LocalHost, sink.serverPort());
        QVERIFY(outbound.waitForConnected(1000));
        neverListenedPort = outbound.localPort();
        outbound.disconnectFromHost();
        sink.close();
    }
    QVERIFY(neverListenedPort > 0);
    QVERIFY(!CoreListenReadiness::waitUntilListening(neverListenedPort, 300));
}

void LocalPortConflictCheckTests::reportsFirstOccupiedPortInOrder()
{
    // An unset localPort still resolves to the ports the core would actually bind.
    Config config;
    config.localPort = 0;
    const QList<LocalPortConflictCheck::Port> ports = LocalPortConflictCheck::localInboundPorts(config);
    QCOMPARE(ports.size(), 3);
    QCOMPARE(ports.at(0).port, 10808);
    QCOMPARE(ports.at(0).role, LocalPortConflictCheck::Role::Socks);
    QCOMPARE(ports.at(1).port, 10809);
    QCOMPARE(ports.at(1).role, LocalPortConflictCheck::Role::Http);
    QCOMPARE(ports.at(2).port, 10911);
    QCOMPARE(ports.at(2).role, LocalPortConflictCheck::Role::LocationProbe);

    // The SOCKS port is reported first even when a later port is also taken.
    const LocalPortConflictCheck::Port occupied = LocalPortConflictCheck::firstOccupiedPort(
        ports, [](int port) { return port != 10808 && port != 10809; });
    QCOMPARE(occupied.port, 10808);
    QCOMPARE(occupied.role, LocalPortConflictCheck::Role::Socks);

    // With the SOCKS port free the HTTP port is next, not the probe.
    const LocalPortConflictCheck::Port httpOccupied = LocalPortConflictCheck::firstOccupiedPort(
        ports, [](int port) { return port != 10809; });
    QCOMPARE(httpOccupied.port, 10809);
    QCOMPARE(httpOccupied.role, LocalPortConflictCheck::Role::Http);

    // All free reports port 0, never a role.
    const LocalPortConflictCheck::Port none = LocalPortConflictCheck::firstOccupiedPort(
        ports, [](int) { return true; });
    QCOMPARE(none.port, 0);
}

void LocalPortConflictCheckTests::derivesPortsFromOverrides()
{
    Config config;
    config.localPort = 10808;
    config.localHttpPort = 18080;
    config.localLocationProbePort = 18081;
    const QList<LocalPortConflictCheck::Port> ports = LocalPortConflictCheck::localInboundPorts(config);
    QCOMPARE(ports.at(0).port, 10808);
    QCOMPARE(ports.at(1).port, 18080);
    QCOMPARE(ports.at(2).port, 18081);

    const LocalPortConflictCheck::Port occupied = LocalPortConflictCheck::firstOccupiedPort(
        ports, [](int port) { return port != 18081; });
    QCOMPARE(occupied.port, 18081);
    QCOMPARE(occupied.role, LocalPortConflictCheck::Role::LocationProbe);
}

void LocalPortConflictCheckTests::skipsInvalidPortsInsteadOfReportingThem()
{
    // A hand-built list can hold ports the derivation never produces (0, out of range). They
    // are skipped, never reported as a conflict for a port that does not exist.
    const QList<LocalPortConflictCheck::Port> ports{
        {0, LocalPortConflictCheck::Role::Socks},
        {70000, LocalPortConflictCheck::Role::Http},
        {10809, LocalPortConflictCheck::Role::LocationProbe},
    };
    const LocalPortConflictCheck::Port occupied = LocalPortConflictCheck::firstOccupiedPort(
        ports, [](int) { return false; });
    QCOMPARE(occupied.port, 10809);
    QCOMPARE(occupied.role, LocalPortConflictCheck::Role::LocationProbe);
}

void LocalPortConflictCheckTests::bindProbeSeesListeningPort()
{
    QTcpServer listener;
    QVERIFY(listener.listen(QHostAddress::LocalHost, 0));
    const int occupiedPort = listener.serverPort();
    QVERIFY(occupiedPort > 0);

    QVERIFY(!LocalPortConflictCheck::isLocalTcpPortFree(occupiedPort));

    listener.close();
    QVERIFY(LocalPortConflictCheck::isLocalTcpPortFree(occupiedPort));
}

void LocalPortConflictCheckTests::bindProbeRejectsInvalidPorts()
{
    QVERIFY(!LocalPortConflictCheck::isLocalTcpPortFree(0));
    QVERIFY(!LocalPortConflictCheck::isLocalTcpPortFree(-1));
    QVERIFY(!LocalPortConflictCheck::isLocalTcpPortFree(65536));
}

QTEST_MAIN(LocalPortConflictCheckTests)

#include "LocalPortConflictCheckTests.moc"
