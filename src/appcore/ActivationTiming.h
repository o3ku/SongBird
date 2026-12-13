#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QString>
#include <QStringList>

// Per-stage elapsed time of one proxy activation, for the log.
//
// The startup path had no timing at all, so "starting a node is slow" could only be argued from
// estimates. The session starts this clock when a fresh activation begins, marks every phase it
// enters (and a few in-phase moments), and writes one line when the activation ends -- reaching
// Proxying or giving up -- so a single grep for `activation-timing` gives the cumulative time at
// which each stage was reached. One line per activation keeps the information panel quiet; the
// marks themselves are a QElapsedTimer read and a list append.
//
// Pure apart from the timer: `markAt` and `formatSummary` take the numbers as arguments, so the
// format is unit-tested without a clock.
class ActivationTiming {
public:
    struct Mark {
        QString stage;
        qint64 elapsedMs = 0;
    };

    void start()
    {
        marks_.clear();
        timer_.start();
    }

    bool running() const { return timer_.isValid(); }

    void reset()
    {
        marks_.clear();
        timer_.invalidate();
    }

    // Records `stage` at the current elapsed time. Ignored while not running.
    void mark(const QString& stage)
    {
        if (running()) {
            markAt(stage, timer_.elapsed());
        }
    }

    void markAt(const QString& stage, qint64 elapsedMs) { marks_.append(Mark{stage, elapsedMs}); }

    const QList<Mark>& marks() const { return marks_; }

    // `activation-timing | id=<tag> | stage=+12ms next=+40ms ... | total=1234ms`. Machine
    // fields rather than prose: the line is grepped and compared across runs, not read as a
    // sentence, so it is assembled from key=value parts and never translated.
    static QString formatSummary(const QString& activationTag, const QList<Mark>& marks)
    {
        QStringList stages;
        qint64 total = 0;
        for (const Mark& mark : marks) {
            stages << QStringLiteral("%1=+%2ms").arg(mark.stage).arg(mark.elapsedMs);
            total = qMax(total, mark.elapsedMs);
        }
        QStringList parts;
        parts << QStringLiteral("activation-timing") << activationTag;
        if (!stages.isEmpty()) {
            parts << stages.join(QLatin1Char(' '));
        }
        parts << QStringLiteral("total=%1ms").arg(total);
        return parts.join(QStringLiteral(" | "));
    }

    QString summary(const QString& activationTag) const { return formatSummary(activationTag, marks_); }

private:
    QElapsedTimer timer_;
    QList<Mark> marks_;
};
