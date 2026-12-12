#pragma once

#include <functional>
#include <optional>

#include <QtGlobal>

// When the freshly started core is accepting connections on its local port.
//
// The startup path used to answer this with a loop of `connect(500 ms)` + `sleep(200 ms)`.
// On Windows a connect to a closed loopback port is not refused at once (the stack retries the
// SYN for about a second), so every miss cost the full 500 ms plus the sleep, and a core that
// started listening just after a probe was only noticed up to ~700 ms later. The loop below
// polls every 50 ms instead, and asks the OS listener table first: a LISTEN row is the answer
// without opening a socket, and reading the table costs microseconds. Where no table is
// available (every platform but Windows, or the call failed) a short connect probe is the
// answer, and on Windows the connect probe still runs every ~0.5 s as a fallback, so a core
// that binds somewhere the IPv4 table does not show is not reported as never listening.
namespace CoreListenReadiness {

constexpr int kPollIntervalMs = 50;
constexpr int kConnectProbeTimeoutMs = 100;
// While the listener table says "not yet", the connect fallback runs every this many polls.
constexpr int kConnectFallbackEveryPolls = 10;

struct Probes {
    // true/false when the OS listener table answered for the port, nullopt when no table is
    // available. Defaults to the real table (Windows) or nullopt (elsewhere).
    std::function<std::optional<bool>(quint16 port)> listenerTable;
    // Whether a loopback TCP connect to the port succeeds within the timeout.
    std::function<bool(quint16 port, int timeoutMs)> connect;
    std::function<void(int ms)> sleep;
    // Milliseconds since the wait began.
    std::function<qint64()> elapsedMs;
};

// The real probes: the Windows listener table, a QTcpSocket connect, QThread::msleep and a
// QElapsedTimer started by this call.
Probes systemProbes();

// True once the port is accepting connections, false when `timeoutMs` passes first. Blocking:
// call it on a worker thread.
bool waitUntilListening(int port, int timeoutMs, const Probes& probes);
bool waitUntilListening(int port, int timeoutMs);

} // namespace CoreListenReadiness
