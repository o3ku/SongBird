#pragma once

#include <optional>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QDateTime>
#include <QString>
#include <QVector>

// Pure parsers for the Clash-compatible control API that sing-box exposes as
// `experimental.clash_api` and mihomo as `external-controller`. Both cores
// answer the same three shapes this client consumes:
//
//   GET /proxies/<group>  {"name": ..., "now": "<selected outbound>", ...}
//   GET /traffic          {"up": <bytes/sec>, "down": <bytes/sec>}
//   GET /connections      {"uploadTotal": ..., "downloadTotal": ...,
//                          "connections": [...]}
//
// Kept I/O-free in their own header so they unit-test without a running core.
// Every parser returns std::nullopt for anything that is not exactly the
// documented shape: the caller treats that the same as a failed request and
// degrades silently, so a core that answers with an error document (or an
// HTML page from something else squatting on the port) never surfaces as a
// bogus selection or a zeroed traffic reading presented as real.
namespace CoreControlApiParsing {

struct TrafficRates {
    qint64 upBytesPerSecond = 0;
    qint64 downBytesPerSecond = 0;
};

// One live connection from the /connections detail array. Fields the two
// cores spell differently are normalised here: mihomo carries
// metadata.process and rulePayload, sing-box metadata.processPath and a
// free-form rule string; chains order also differs (mihomo group-first,
// sing-box leaf-first), so chainText is presented as reported.
struct ConnectionInfo {
    QString id;
    QString host;
    QString destination;
    QString source;
    QString network;
    QString process;
    QString rule;
    QString chainText;
    qint64 uploadBytes = 0;
    qint64 downloadBytes = 0;
    QDateTime startTime;
};

struct ConnectionsTotals {
    qint64 uploadTotalBytes = 0;
    qint64 downloadTotalBytes = 0;
    int connectionCount = 0;
};

// One /connections answer: the totals, plus the detail rows when they were
// asked for. The polling client reads both from a single JSON parse (see
// parseConnectionsSnapshot); `connections` is empty when details were not
// requested, which is not the same as "no live connections" -- the count
// in `totals` always says how many there are.
struct ConnectionsSnapshot {
    ConnectionsTotals totals;
    QVector<ConnectionInfo> connections;
};

namespace detail {

inline std::optional<QJsonObject> parseJsonObject(const QByteArray& payload)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return std::nullopt;
    }
    return document.object();
}

// Totals are cumulative byte counters and can outgrow a 32-bit int within a
// day of use; go through the variant so a value past 2^31 keeps its low bits
// instead of truncating. A negative or non-numeric value is malformed.
inline std::optional<qint64> readNonNegativeInt64(const QJsonObject& object, const QString& key)
{
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const qint64 parsed = value.toVariant().toLongLong();
    if (parsed < 0) {
        return std::nullopt;
    }
    return parsed;
}

} // namespace detail

// The outbound a selector group currently points at. An empty `now` (a group
// with nothing selected yet) is reported as no selection rather than as a
// selection whose name is empty.
inline std::optional<QString> parseProxyNow(const QByteArray& payload)
{
    const std::optional<QJsonObject> object = detail::parseJsonObject(payload);
    if (!object.has_value()) {
        return std::nullopt;
    }
    const QJsonValue now = object->value(QStringLiteral("now"));
    if (!now.isString() || now.toString().isEmpty()) {
        return std::nullopt;
    }
    return now.toString();
}

// One /traffic sample. The endpoint itself streams one such object per
// second, which is why the polling client derives rates from /connections
// instead; this parser exists for a caller that reads a single sample (and
// pins the wire shape in tests either way).
inline std::optional<TrafficRates> parseTraffic(const QByteArray& payload)
{
    const std::optional<QJsonObject> object = detail::parseJsonObject(payload);
    if (!object.has_value()) {
        return std::nullopt;
    }
    const std::optional<qint64> up =
        detail::readNonNegativeInt64(*object, QStringLiteral("up"));
    const std::optional<qint64> down =
        detail::readNonNegativeInt64(*object, QStringLiteral("down"));
    if (!up.has_value() || !down.has_value()) {
        return std::nullopt;
    }
    return TrafficRates{*up, *down};
}

namespace detail {

// Cumulative totals plus the live connection count. `connections` is null
// (not an empty array) when nothing is connected on some core versions, so
// null reads as zero while a missing or wrongly-typed key is malformed.
inline std::optional<ConnectionsTotals> connectionsTotals(const QJsonObject& object)
{
    const std::optional<qint64> uploadTotal =
        readNonNegativeInt64(object, QStringLiteral("uploadTotal"));
    const std::optional<qint64> downloadTotal =
        readNonNegativeInt64(object, QStringLiteral("downloadTotal"));
    if (!uploadTotal.has_value() || !downloadTotal.has_value()) {
        return std::nullopt;
    }

    const QJsonValue connections = object.value(QStringLiteral("connections"));
    int connectionCount = 0;
    if (connections.isArray()) {
        connectionCount = connections.toArray().size();
    } else if (!connections.isNull()) {
        return std::nullopt;
    }
    return ConnectionsTotals{*uploadTotal, *downloadTotal, connectionCount};
}

// The detail array behind the totals. A malformed entry is skipped rather
// than failing the whole snapshot: one odd connection must not blank the
// table. A missing/wrongly-typed array is malformed; null reads as empty,
// matching connectionsTotals.
inline std::optional<QVector<ConnectionInfo>> connectionDetails(const QJsonObject& object)
{
    const QJsonValue connections = object.value(QStringLiteral("connections"));
    if (connections.isNull()) {
        return QVector<ConnectionInfo>{};
    }
    if (!connections.isArray()) {
        return std::nullopt;
    }
    QVector<ConnectionInfo> result;
    for (const QJsonValue& entry : connections.toArray()) {
        if (!entry.isObject()) {
            continue;
        }
        const QJsonObject item = entry.toObject();
        const QJsonObject metadata = item.value(QStringLiteral("metadata")).toObject();
        ConnectionInfo info;
        info.id = item.value(QStringLiteral("id")).toString();
        info.host = metadata.value(QStringLiteral("host")).toString();
        const QString destinationIp =
            metadata.value(QStringLiteral("destinationIP")).toString();
        const QJsonValue destinationPort = metadata.value(QStringLiteral("destinationPort"));
        const QString portText = destinationPort.isString()
            ? destinationPort.toString()
            : QString::number(destinationPort.toInt());
        info.destination = destinationIp.isEmpty()
            ? QString()
            : (portText == QStringLiteral("0") || portText.isEmpty()
                   ? destinationIp
                   : destinationIp + QLatin1Char(':') + portText);
        const QString sourceIp = metadata.value(QStringLiteral("sourceIP")).toString();
        const QJsonValue sourcePort = metadata.value(QStringLiteral("sourcePort"));
        const QString sourcePortText = sourcePort.isString()
            ? sourcePort.toString()
            : QString::number(sourcePort.toInt());
        info.source = sourceIp.isEmpty()
            ? QString()
            : (sourcePortText == QStringLiteral("0") || sourcePortText.isEmpty()
                   ? sourceIp
                   : sourceIp + QLatin1Char(':') + sourcePortText);
        info.network = metadata.value(QStringLiteral("network")).toString();
        info.process = metadata.value(QStringLiteral("process")).toString();
        if (info.process.isEmpty()) {
            info.process = metadata.value(QStringLiteral("processPath")).toString();
        }
        info.rule = item.value(QStringLiteral("rule")).toString();
        const QString rulePayload = item.value(QStringLiteral("rulePayload")).toString();
        if (!rulePayload.isEmpty() && !info.rule.contains(rulePayload)) {
            info.rule = info.rule.isEmpty() ? rulePayload
                                            : info.rule + QStringLiteral(" ") + rulePayload;
        }
        QStringList chain;
        for (const QJsonValue& hop : item.value(QStringLiteral("chains")).toArray()) {
            if (hop.isString() && !hop.toString().isEmpty()) {
                chain.append(hop.toString());
            }
        }
        info.chainText = chain.join(QStringLiteral(" \u2192 "));
        info.uploadBytes = readNonNegativeInt64(item, QStringLiteral("upload"))
                               .value_or(0);
        info.downloadBytes = readNonNegativeInt64(item, QStringLiteral("download"))
                                 .value_or(0);
        info.startTime = QDateTime::fromString(
            item.value(QStringLiteral("start")).toString(), Qt::ISODateWithMs);
        if (!info.startTime.isValid()) {
            info.startTime = QDateTime::fromString(
                item.value(QStringLiteral("start")).toString(), Qt::ISODate);
        }
        result.append(info);
    }
    return result;
}

} // namespace detail

// One /connections answer from one JSON parse. The poll used to parse the
// same body twice -- once for the totals that drive the traffic rate, once
// for the detail rows behind the connections table -- at 1 Hz, on a body
// that grows with the live connection count. `includeDetails` false skips
// building the detail rows entirely (the document still parses: the totals
// and the count live in it), which is what the client does while nobody is
// looking at the table.
inline std::optional<ConnectionsSnapshot> parseConnectionsSnapshot(
    const QByteArray& payload,
    bool includeDetails)
{
    const std::optional<QJsonObject> object = detail::parseJsonObject(payload);
    if (!object.has_value()) {
        return std::nullopt;
    }
    const std::optional<ConnectionsTotals> totals =
        detail::connectionsTotals(*object);
    if (!totals.has_value()) {
        return std::nullopt;
    }
    ConnectionsSnapshot snapshot;
    snapshot.totals = *totals;
    if (includeDetails) {
        const std::optional<QVector<ConnectionInfo>> details =
            detail::connectionDetails(*object);
        if (!details.has_value()) {
            return std::nullopt;
        }
        snapshot.connections = *details;
    }
    return snapshot;
}

inline std::optional<ConnectionsTotals> parseConnections(const QByteArray& payload)
{
    const std::optional<ConnectionsSnapshot> snapshot =
        parseConnectionsSnapshot(payload, false);
    if (!snapshot.has_value()) {
        return std::nullopt;
    }
    return snapshot->totals;
}

inline std::optional<QVector<ConnectionInfo>> parseConnectionDetails(const QByteArray& payload)
{
    const std::optional<QJsonObject> object = detail::parseJsonObject(payload);
    if (!object.has_value()) {
        return std::nullopt;
    }
    return detail::connectionDetails(*object);
}

} // namespace CoreControlApiParsing

Q_DECLARE_METATYPE(CoreControlApiParsing::ConnectionInfo)
Q_DECLARE_METATYPE(QVector<CoreControlApiParsing::ConnectionInfo>)
