#include "common/LoopbackControlEndpoint.h"

#include <QByteArray>
#include <QHostAddress>
#include <QRandomGenerator>
#include <QTcpServer>

namespace LoopbackControlEndpoint {

int findFreeLoopbackPort(const QList<int>& excludedPorts)
{
    // Bounded like SpeedTestPortReservation: the OS hands out a fresh
    // ephemeral port per probe, so only a pathological excluded set (or a
    // host out of ephemeral ports) can exhaust the attempts.
    for (int attempt = 0; attempt < 64; ++attempt) {
        QTcpServer probe;
        if (!probe.listen(QHostAddress::LocalHost, 0)) {
            continue;
        }
        const int port = probe.serverPort();
        probe.close();
        if (port <= 0 || excludedPorts.contains(port)) {
            continue;
        }
        return port;
    }
    return 0;
}

QString generateSecret(int byteCount)
{
    if (byteCount <= 0) {
        return QString();
    }
    QByteArray bytes;
    bytes.resize(byteCount);
    QRandomGenerator* generator = QRandomGenerator::system();
    int offset = 0;
    while (offset < byteCount) {
        const quint64 chunk = generator->generate64();
        const int take = qMin(8, byteCount - offset);
        for (int i = 0; i < take; ++i) {
            bytes[offset + i] = static_cast<char>((chunk >> (i * 8)) & 0xff);
        }
        offset += take;
    }
    return QString::fromLatin1(bytes.toHex());
}

Endpoint generate(const QList<int>& excludedPorts)
{
    Endpoint endpoint;
    endpoint.port = findFreeLoopbackPort(excludedPorts);
    if (endpoint.port <= 0) {
        return Endpoint();
    }
    endpoint.secret = generateSecret();
    return endpoint;
}

} // namespace LoopbackControlEndpoint
