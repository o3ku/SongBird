#pragma once

#include <QHash>
#include <QRegularExpression>
#include <QString>

#include "common/UrlProbeLatency.h"

// The one parser for server-table test-result text, shared by the result
// column's colour band (ServerTableResultStyle) and the sort order
// (ServerFilterProxyModel). The two used to parse separately: the proxy knew
// the "<n> MB/s" bandwidth form and sorted it, while the colour band only knew
// "<n> ms" and painted every bandwidth result as a failure. Keeping the
// accepted forms in one place is what stops the next result form from being
// understood by one consumer and misread by the other.
namespace ServerTableResultMetric {

enum class Kind {
    // Nothing tested yet: an empty result.
    None,
    // A latency in milliseconds ("120 ms", "Accessible 34 ms").
    Latency,
    // A bandwidth in bytes per second, normalised from B/KB/MB/GB per second.
    Speed,
    // A result the parser cannot read ("Timeout", "Blocked", a raw error).
    Failure
};

struct Metric {
    Kind kind = Kind::None;
    // Milliseconds for Latency, bytes per second for Speed, unused otherwise.
    double value = 0.0;
};

inline Metric parse(const QString& testResult)
{
    const QString trimmed = testResult.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    double latencyMs = 0.0;
    if (UrlProbeLatency::tryParseLatencyMs(trimmed, latencyMs)) {
        return {Kind::Latency, latencyMs};
    }

    static const QRegularExpression expression(
        QStringLiteral("^([+-]?\\d+(?:\\.\\d+)?)\\s*([a-zA-Z/]+)$"));
    const QRegularExpressionMatch match = expression.match(trimmed);
    if (match.hasMatch()) {
        bool numberOk = false;
        const double rawNumber = match.captured(1).toDouble(&numberOk);
        static const QHash<QString, double> speedUnitMultipliers{
            {QStringLiteral("b/s"), 1.0},
            {QStringLiteral("kb/s"), 1024.0},
            {QStringLiteral("mb/s"), 1024.0 * 1024.0},
            {QStringLiteral("gb/s"), 1024.0 * 1024.0 * 1024.0}};
        const auto multiplierIt = speedUnitMultipliers.constFind(match.captured(2).toLower());
        if (numberOk && multiplierIt != speedUnitMultipliers.constEnd()) {
            return {Kind::Speed, rawNumber * multiplierIt.value()};
        }
    }

    return {Kind::Failure, 0.0};
}

} // namespace ServerTableResultMetric
