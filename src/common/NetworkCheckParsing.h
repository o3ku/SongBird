#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

// Parsers for the two text envelopes the network check reads. Kept apart from the coordinator so
// a test drives them with canned bytes: the wire formats are the parts that break quietly when a
// provider changes its output, and they are the parts with no Qt networking in them.

namespace NetworkCheckParsing {

// `https://www.cloudflare.com/cdn-cgi/trace` answers with `key=value` lines: ip, loc, colo, http,
// tls, warp, gateway. Only the first three are interesting, but all of them are returned so a
// pasted report can show what the edge said.
inline QMap<QString, QString> parseTrace(const QByteArray& payload)
{
    QMap<QString, QString> values;
    const QList<QByteArray> lines = payload.split('\n');
    for (const QByteArray& rawLine : lines) {
        const QByteArray line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const int separator = line.indexOf('=');
        if (separator <= 0) {
            continue;
        }
        const QString key = QString::fromLatin1(line.left(separator)).trimmed();
        const QString value = QString::fromLatin1(line.mid(separator + 1)).trimmed();
        // A line that carries no value answers nothing; keeping it would let an empty `ip=` read
        // as "the edge said the address is empty" instead of "the edge did not say".
        if (key.isEmpty() || value.isEmpty()) {
            continue;
        }
        values.insert(key, value);
    }
    return values;
}

// Akamai's `whoami.ds.akahelp.net` TXT record is a flat list of strings that pair up:
//   "ip"  "<the address the authority saw>"
//   "ecs" "<the client subnet the resolver advertised, address/scope/length>"
// Anything else in the list is ignored rather than guessed at.
struct AkahelpAnswer {
    QString ip;
    QString ecs;
};

inline AkahelpAnswer parseAkahelpTxt(const QStringList& values)
{
    AkahelpAnswer answer;
    for (int index = 0; index + 1 < values.size(); index += 2) {
        const QString key = values.at(index).trimmed().toLower();
        const QString value = values.at(index + 1).trimmed();
        if (key == QLatin1String("ip") && answer.ip.isEmpty()) {
            answer.ip = value;
        } else if (key == QLatin1String("ecs") && answer.ecs.isEmpty()) {
            answer.ecs = value;
        }
    }
    return answer;
}

// The ECS value arrives as `address/scope/length` (e.g. `202.78.172.0/24/24`). The address alone
// is what a person compares against the two measured IPs, so the prefix lengths are dropped.
inline QString ecsNetwork(const QString& ecs)
{
    const QString trimmed = ecs.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const int separator = trimmed.indexOf(QLatin1Char('/'));
    return separator < 0 ? trimmed : trimmed.left(separator);
}

} // namespace NetworkCheckParsing
