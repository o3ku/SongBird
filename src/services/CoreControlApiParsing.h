#pragma once

#include <optional>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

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

struct ConnectionsTotals {
    qint64 uploadTotalBytes = 0;
    qint64 downloadTotalBytes = 0;
    int connectionCount = 0;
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

// Cumulative totals plus the live connection count. `connections` is null
// (not an empty array) when nothing is connected on some core versions, so
// null reads as zero while a missing or wrongly-typed key is malformed.
inline std::optional<ConnectionsTotals> parseConnections(const QByteArray& payload)
{
    const std::optional<QJsonObject> object = detail::parseJsonObject(payload);
    if (!object.has_value()) {
        return std::nullopt;
    }
    const std::optional<qint64> uploadTotal =
        detail::readNonNegativeInt64(*object, QStringLiteral("uploadTotal"));
    const std::optional<qint64> downloadTotal =
        detail::readNonNegativeInt64(*object, QStringLiteral("downloadTotal"));
    if (!uploadTotal.has_value() || !downloadTotal.has_value()) {
        return std::nullopt;
    }

    const QJsonValue connections = object->value(QStringLiteral("connections"));
    int connectionCount = 0;
    if (connections.isArray()) {
        connectionCount = connections.toArray().size();
    } else if (!connections.isNull()) {
        return std::nullopt;
    }
    return ConnectionsTotals{*uploadTotal, *downloadTotal, connectionCount};
}

} // namespace CoreControlApiParsing
