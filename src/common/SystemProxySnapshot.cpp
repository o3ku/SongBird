#include "common/SystemProxySnapshot.h"

#include <QStringList>

// The registry holds either a bare "host:port" or the per-scheme form
// "http=host:port;https=host:port;ftp=host:port". Each entry is compared
// exactly: a substring test would call 127.0.0.1:10808 self-referential
// when our port is 1080, and clearing another client's snapshot on that
// basis destroys a configuration that was never ours.
bool systemProxySnapshotMentionsServer(const SystemProxySnapshot& snapshot, const QString& server)
{
    if (!snapshot.enabled || !snapshot.server.has_value()) {
        return false;
    }
    const QString needle = server.trimmed();
    if (needle.isEmpty()) {
        return false;
    }
    const QStringList entries = snapshot.server->split(QLatin1Char(';'));
    for (const QString& entry : entries) {
        QString endpoint = entry.trimmed();
        const int equals = endpoint.indexOf(QLatin1Char('='));
        if (equals >= 0) {
            endpoint = endpoint.mid(equals + 1).trimmed();
        }
        if (endpoint.compare(needle, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

SystemProxySnapshot sanitizeSelfReferentialSnapshot(
    const SystemProxySnapshot& snapshot,
    const QString& ourServer)
{
    if (!systemProxySnapshotMentionsServer(snapshot, ourServer)) {
        return snapshot;
    }

    // Keep `valid` so the caller still restores something; only the values change. Restoring a
    // snapshot that says "proxy was off and none of these keys existed" turns the proxy off and
    // deletes our own leftovers, which is precisely the wanted outcome.
    SystemProxySnapshot cleared;
    cleared.valid = snapshot.valid;
    cleared.enabled = false;
    return cleared;
}
