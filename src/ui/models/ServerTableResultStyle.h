#pragma once

#include <QString>

#include "ui/models/ServerTableResultMetric.h"

// Maps a server table test-result string onto a colour band so the "Result"
// column can show latency at a glance instead of as bare text.
//
// The classification is deliberately pure and I/O free: it reads the shared
// result parser (ServerTableResultMetric, the same one the sort order uses)
// and falls back to a failure band for a result that parser cannot interpret
// ("Timeout", "Blocked", a raw error string), so the table stays honest about
// it. A bandwidth result ("12.3 MB/s") is a successful test with no latency
// band to grade it against, so it gets no colour rather than the failure red
// it used to fall into.
namespace ServerTableResultStyle {

enum class Severity {
    None,
    Fast,
    Medium,
    Slow,
    Failure
};

// Band edges in milliseconds. A latency below kFastLatencyMs is green, below
// kSlowLatencyMs is yellow, and anything slower is red.
inline constexpr double kFastLatencyMs = 300.0;
inline constexpr double kSlowLatencyMs = 800.0;

inline Severity classify(const QString& testResult)
{
    const ServerTableResultMetric::Metric metric = ServerTableResultMetric::parse(testResult);
    switch (metric.kind) {
    case ServerTableResultMetric::Kind::None:
    case ServerTableResultMetric::Kind::Speed:
        return Severity::None;
    case ServerTableResultMetric::Kind::Failure:
        return Severity::Failure;
    case ServerTableResultMetric::Kind::Latency:
        break;
    }

    if (metric.value < kFastLatencyMs) {
        return Severity::Fast;
    }
    if (metric.value < kSlowLatencyMs) {
        return Severity::Medium;
    }

    return Severity::Slow;
}

} // namespace ServerTableResultStyle
