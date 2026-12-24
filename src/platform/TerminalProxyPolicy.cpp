#include "platform/TerminalProxyPolicy.h"

#include "platform/ITerminalProxyService.h"

#include <QUrl>

namespace {

// The loopback host used in the URL. 127.0.0.1 rather than localhost: a resolver that maps
// localhost to ::1 first would reach a listener bound only to IPv4 and fail, and the failure would
// look like "the proxy is broken" rather than "the URL used the wrong loopback".
constexpr const char* kLoopbackHost = "127.0.0.1";

} // namespace

namespace TerminalProxyPolicy {

QString proxyUrl(int httpPort)
{
    if (httpPort <= 0 || httpPort > 65535) {
        return {};
    }
    return QStringLiteral("http://%1:%2")
        .arg(QString::fromLatin1(kLoopbackHost))
        .arg(httpPort);
}

QString defaultNoProxy()
{
    // Comma-separated, no spaces: curl, git and Python's requests all split on commas, and a space
    // after the comma becomes part of the next entry in at least one of them.
    return QStringLiteral("localhost,127.0.0.1,::1,10.0.0.0/8,172.16.0.0/12,192.168.0.0/16");
}

bool shouldRestoreOnShutdown(const TerminalProxySnapshot& snapshot)
{
    if (!snapshot.valid) {
        return false;
    }

    // A snapshot pointing at our own value (any port: the port may have been changed since the
    // session that captured it) means that session was already ours -- the crashed-session case.
    // Restoring it would re-apply a dead endpoint, so the caller clears instead. All three
    // variables are checked: enable() writes the same URL to each, so any one of them carrying
    // our value marks the snapshot as ours.
    const std::optional<QString>* values[] = {
        &snapshot.httpProxy, &snapshot.httpsProxy, &snapshot.allProxy};
    for (const std::optional<QString>* value : values) {
        if (value->has_value() && isOurValue(**value)) {
            return false;
        }
    }

    return true;
}

bool isOurValue(const QString& value)
{
    // Compare through QUrl so a trailing slash or a different case in the scheme still matches: the
    // point is to recognise our own value, and a strict string compare would miss the spellings a
    // user or another tool could have normalised it to. The port is deliberately not compared
    // against the configured one (see the header): any valid port on 127.0.0.1 in the exact shape
    // proxyUrl() writes is ours to clean up.
    const QUrl actual(value.trimmed());
    if (!actual.isValid()) {
        return false;
    }
    return actual.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0
        && actual.host().compare(QString::fromLatin1(kLoopbackHost), Qt::CaseInsensitive) == 0
        && actual.port() > 0
        && actual.userInfo().isEmpty()
        && (actual.path().isEmpty() || actual.path() == QStringLiteral("/"))
        && !actual.hasQuery()
        && !actual.hasFragment();
}

} // namespace TerminalProxyPolicy
