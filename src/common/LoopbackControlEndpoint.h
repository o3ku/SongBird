#pragma once

#include <QList>
#include <QString>
#include <QUrl>

// A fresh loopback endpoint for a core's local control API (sing-box
// clash_api / mihomo external-controller): an OS-assigned free port plus a
// random bearer secret.
//
// Generated per core launch and never persisted. The port is not reserved
// -- the probe socket is closed before the core binds, so another process
// can win the race in between. Two mitigations keep that from mattering:
// the polling client trusts no response until the endpoint proves it
// enforces the secret (a wrong-secret probe must be rejected, which a
// squatter without the secret cannot do), and a core that dies -- the
// bind failure included -- is crash-restarted on a regenerated endpoint
// rather than the possibly-squatted one. Callers must not reuse an
// endpoint across a failed start for the same reason.
//
// Lives in common/ so both the config writers (which embed port and secret)
// and the composition root (which hands them to the API client) can name it
// without crossing the backend layering boundary.
namespace LoopbackControlEndpoint {

struct Endpoint {
    int port = 0;
    QString secret;

    bool isValid() const
    {
        return port > 0 && port <= 65535 && !secret.isEmpty();
    }

    QUrl baseUrl() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(port));
    }
};

// Binds 127.0.0.1:0, reads back the assigned port, and closes. Returns 0
// when no port could be probed. Ports in `excludedPorts` (the local proxy
// ports, a location-probe port, ...) are re-rolled rather than returned,
// so the control API can never be handed a port another inbound is about
// to claim.
int findFreeLoopbackPort(const QList<int>& excludedPorts = {});

// Lowercase hex from the system CSPRNG; 32 bytes (64 hex chars) by default.
// Not a QUuid: its version/variant bits would waste entropy and its shape
// invites treating the secret as an identifier worth logging.
QString generateSecret(int byteCount = 32);

// Both halves together. Returns an invalid Endpoint when no free port
// could be probed; the caller decides whether that disables the control
// API or fails the launch.
Endpoint generate(const QList<int>& excludedPorts = {});

} // namespace LoopbackControlEndpoint
