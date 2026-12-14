#include "appcore/CoreListenReadiness.h"

#include <memory>

#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpSocket>
#include <QThread>

#include "appcore/CoreProcessCleanupService.h"

namespace CoreListenReadiness {

Probes systemProbes()
{
    auto timer = std::make_shared<QElapsedTimer>();
    timer->start();

    Probes probes;
    probes.listenerTable = [](quint16 port) {
        return CoreProcessCleanupService::isLoopbackTcpPortListening(port);
    };
    probes.connect = [](quint16 port, int timeoutMs) {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, port);
        if (!socket.waitForConnected(timeoutMs)) {
            return false;
        }
        // "Connected" is not the whole answer on the BSD stack. For a loopback connect that the
        // kernel refused, Qt's waitForConnected() on macOS still returns true -- the refused
        // socket comes back writable, the engine takes that for a connection, and the error only
        // shows on the first write -- but getpeername() fails, so the peer address stays null. A
        // real listener always yields a peer. Windows reports a refusal as a plain timeout inside
        // waitForConnected(), so the check costs nothing there.
        const bool hasPeer = !socket.peerAddress().isNull();
        socket.disconnectFromHost();
        return hasPeer;
    };
    probes.sleep = [](int ms) { QThread::msleep(static_cast<unsigned long>(ms)); };
    probes.elapsedMs = [timer]() { return timer->elapsed(); };
    return probes;
}

bool waitUntilListening(int port, int timeoutMs, const Probes& probes)
{
    if (port <= 0 || port > 65535 || timeoutMs <= 0) {
        return false;
    }

    const quint16 targetPort = static_cast<quint16>(port);
    int poll = 0;
    while (probes.elapsedMs() < timeoutMs) {
        const std::optional<bool> listed = probes.listenerTable
            ? probes.listenerTable(targetPort) : std::optional<bool>{};
        if (listed.has_value() && *listed) {
            return true;
        }

        // No table: the connect probe is the only signal, so it runs on every poll. A table that
        // says "not yet" is trusted between fallbacks, which keeps the loop from paying a
        // connect timeout on every 50 ms tick.
        const bool runConnectProbe = !listed.has_value() || ((poll + 1) % kConnectFallbackEveryPolls) == 0;
        if (runConnectProbe && probes.connect) {
            const qint64 remaining = timeoutMs - probes.elapsedMs();
            if (remaining <= 0) {
                break;
            }
            const int connectTimeout = static_cast<int>(qMin<qint64>(kConnectProbeTimeoutMs, remaining));
            if (probes.connect(targetPort, connectTimeout)) {
                return true;
            }
        }

        ++poll;
        if (probes.elapsedMs() >= timeoutMs) {
            break;
        }
        probes.sleep(kPollIntervalMs);
    }
    return false;
}

bool waitUntilListening(int port, int timeoutMs)
{
    return waitUntilListening(port, timeoutMs, systemProbes());
}

} // namespace CoreListenReadiness
