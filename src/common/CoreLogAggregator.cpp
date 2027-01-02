#include "common/CoreLogAggregator.h"

#include <utility>

#include <QRegularExpression>

namespace {

struct Normalisation {
    QRegularExpression pattern;
    QString replacement;
};

const QList<Normalisation>& normalisations()
{
    // Order matters: the level timer and the connection bracket go first,
    // before the generic number-ish rules can mangle them into shapes the
    // specific rules no longer recognise.
    static const QList<Normalisation> rules = {
        // "ERROR[514383]" -- the core's seconds-since-start timer.
        {QRegularExpression(QStringLiteral("\\b(ERROR|WARN|WARNING|INFO|DEBUG|FATAL)\\[\\d+\\]")),
         QStringLiteral("\\1[t]")},
        // "[2674944646 5.0s]" / "[933118688 1.6s]" / "[606784629 0ms]" /
        // "[88699761 1m0s]" / "[2424982991 4m49s]" -- sing-box's connection
        // id and elapsed time. The elapsed part is compound once it passes
        // a minute (Go's Duration string), so the unit group repeats.
        {QRegularExpression(
             QStringLiteral("\\[\\d+ (?:\\d+(?:\\.\\d+)?(?:ms|s|m|h))+\\]")),
         QStringLiteral("[conn]")},
        // A loopback-to-loopback pair, "read tcp 127.0.0.1:10809->
        // 127.0.0.1:47819": the right side is the local client's ephemeral
        // port, as volatile as a source port. This must run before the IPv4
        // rule erases which addresses are loopback. An outbound pair keeps
        // its destination port (see below).
        {QRegularExpression(
             QStringLiteral("\\b127\\.0\\.0\\.1:\\d+->127\\.0\\.0\\.1:\\d+\\b")),
         QStringLiteral("<ip>-><ip>")},
        // A leading timestamp, for cores that print one (sing-box, mihomo).
        {QRegularExpression(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}[ T]\\d{2}:\\d{2}:\\d{2}")),
         QStringLiteral("<time>")},
        {QRegularExpression(
             QStringLiteral("\\b[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\\b")),
         QStringLiteral("<uuid>")},
        // IPv4 addresses; the port after one is kept, because "dial :3425"
        // and "dial :443" are different stories.
        {QRegularExpression(QStringLiteral("\\b(?:\\d{1,3}\\.){3}\\d{1,3}\\b")),
         QStringLiteral("<ip>")},
        // Ephemeral source ports: "process connection from <ip>:54321" and
        // the left side of "write tcp <ip>:54321-><ip>:443". The destination
        // port stays, for the same reason as above.
        {QRegularExpression(QStringLiteral("from <ip>:\\d+")), QStringLiteral("from <ip>")},
        {QRegularExpression(QStringLiteral("<ip>:\\d+->")), QStringLiteral("<ip>->")},
        // The right side of an inbound pair is the connecting client's
        // ephemeral port even when it is not loopback ("inbound/http[http]:
        // ... read tcp <ip>-><ip>:47819: use of closed network
        // connection"). Outbound pairs have no "inbound/" prefix, so their
        // destination port survives.
        {QRegularExpression(QStringLiteral("(inbound/.*read tcp <ip>-><ip>):\\d+")),
         QStringLiteral("\\1")},
        // Long hex runs: session ids, hashes, pinned certificates.
        {QRegularExpression(QStringLiteral("\\b[0-9a-fA-F]{16,}\\b")),
         QStringLiteral("<hex>")},
    };
    return rules;
}

} // namespace

CoreLogAggregator::CoreLogAggregator(Clock clock, int windowSeconds, int emitFirst, int maxFingerprints)
    : clock_(std::move(clock))
    , windowSeconds_(windowSeconds > 0 ? windowSeconds : 600)
    , emitFirst_(emitFirst > 0 ? emitFirst : 1)
    , maxFingerprints_(maxFingerprints > 0 ? maxFingerprints : 256)
{
}

QString CoreLogAggregator::fingerprint(const QString& line)
{
    QString result = line;
    for (const Normalisation& rule : normalisations()) {
        result.replace(rule.pattern, rule.replacement);
    }
    return result;
}

QDateTime CoreLogAggregator::now() const
{
    return clock_ ? clock_() : QDateTime::currentDateTime();
}

QList<CoreLogAggregator::Emission> CoreLogAggregator::flushExpired()
{
    QList<Emission> emissions;
    const QDateTime moment = now();
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->windowStart.addSecs(windowSeconds_) <= moment) {
            if (it->suppressed > 0) {
                emissions.append(Emission{
                    it->sourceTag, it->sampleLine, it->severity, it->suppressed});
            }
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }
    return emissions;
}

QList<CoreLogAggregator::Emission> CoreLogAggregator::flushAll()
{
    QList<Emission> emissions;
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->suppressed > 0) {
            emissions.append(Emission{
                it->sourceTag, it->sampleLine, it->severity, it->suppressed});
        }
    }
    entries_.clear();
    return emissions;
}

QList<CoreLogAggregator::Emission> CoreLogAggregator::offer(
    const QString& sourceTag,
    const QString& line,
    LogSeverity severity)
{
    QList<Emission> emissions = flushExpired();

    const QString key = sourceTag + QLatin1Char('\n')
        + QString::number(static_cast<int>(severity)) + QLatin1Char('\n')
        + fingerprint(line);

    auto it = entries_.find(key);
    if (it == entries_.end()) {
        if (entries_.size() >= maxFingerprints_) {
            // A core printing unbounded distinct lines is a different problem
            // than repetition; pass the line through rather than growing the
            // map or dropping it silently.
            emissions.append(Emission{sourceTag, line, severity, 0});
            return emissions;
        }
        Entry entry;
        entry.sourceTag = sourceTag;
        entry.sampleLine = line;
        entry.severity = severity;
        entry.windowStart = now();
        it = entries_.insert(key, entry);
    }

    if (it->emitted < emitFirst_) {
        ++it->emitted;
        emissions.append(Emission{sourceTag, line, severity, 0});
    } else {
        ++it->suppressed;
    }
    return emissions;
}
