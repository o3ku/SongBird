#pragma once

#include <functional>

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>

#include "common/LogSeverity.h"

// Collapses a core's repeated log lines before they reach the panel and the log
// file.
//
// A misbehaving route or an external program dialling through the core can make
// it print the same ERROR thousands of times an hour -- measured on a real
// machine: 55,960 lines in 31 hours, 99.998% of them core ERRORs, three quarters
// one repeated direct-dial timeout. Forwarded verbatim, that flood evicts every
// useful line from the 500-line panel within minutes and rotates the log file's
// whole retention window away, so the log stops being a diagnostic tool exactly
// when it is needed.
//
// Lines are fingerprinted with their volatile parts normalised away (core timer,
// connection id, IP addresses, UUIDs), so "dial tcp 1.2.3.4:3425: i/o timeout"
// and the same line for 5.6.7.8 are one fingerprint. Within a window the first
// occurrence passes through verbatim -- the panel still shows the real line,
// matching the core's own log -- and the rest are counted. The default window
// is ten minutes: the commonest noise (a local program connecting to the HTTP
// inbound and disconnecting without a request) repeats every one to five
// minutes, so a one-minute window expired between repeats and never counted
// anything. When the window expires, one summary emission reports how many
// were suppressed, carrying the
// first line as its sample. Expiry is checked on every offer, so summaries
// surface as soon as any later core line arrives; no timer is needed.
//
// Deliberately not a QObject and not a singleton, for the same reasons as
// LogFileWriter: the composition root owns one, and the clock is injectable so
// window behaviour is testable without waiting ten minutes.
class CoreLogAggregator {
public:
    struct Emission {
        QString sourceTag;
        // The line to show. For a summary this is the window's first line,
        // kept as the sample the count refers to.
        QString line;
        LogSeverity severity = LogSeverity::Info;
        // 0 for a verbatim line; >0 for a summary of that many suppressed repeats.
        int suppressedCount = 0;
    };

    using Clock = std::function<QDateTime()>;

    explicit CoreLogAggregator(
        Clock clock = {},
        int windowSeconds = 600,
        int emitFirst = 1,
        int maxFingerprints = 256);

    // Offers one core line; returns the emissions to display now (expired
    // summaries first, then this line if it passes). An empty return means the
    // line was counted as a repeat.
    QList<Emission> offer(const QString& sourceTag, const QString& line, LogSeverity severity);

    // Summaries for every window that has expired by now. offer() calls this
    // first; it is public so a shutdown path can flush without a new line.
    QList<Emission> flushExpired();

    // Summaries for every open window, expired or not. The shutdown path
    // calls this so the last window's suppressed count is not lost.
    QList<Emission> flushAll();

    // The normalised form two lines are compared by. Public so tests can pin
    // exactly which parts of a line are volatile.
    static QString fingerprint(const QString& line);

private:
    struct Entry {
        QString sourceTag;
        QString sampleLine;
        LogSeverity severity = LogSeverity::Info;
        QDateTime windowStart;
        int emitted = 0;
        int suppressed = 0;
    };

    QDateTime now() const;

    Clock clock_;
    int windowSeconds_ = 600;
    int emitFirst_ = 1;
    int maxFingerprints_ = 256;
    QMap<QString, Entry> entries_;
};
