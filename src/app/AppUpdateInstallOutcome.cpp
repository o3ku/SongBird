#include "app/AppUpdateInstallOutcome.h"

#include <QDateTime>
#include <QStringList>

#include "services/CoreUpdateVersion.h"

namespace {

// The install script logs "<ISO-8601 timestamp> <message>" per line (PowerShell
// Get-Date -Format o, e.g. 2026-12-14T15:00:00.1234567+08:00). Qt's ISO parser wants at
// most millisecond precision, so extra fractional digits are trimmed before parsing.
// Returns -1 for a line that does not start with a parseable timestamp.
qint64 logLineTimestampMs(const QString& line)
{
    const int spaceIndex = line.indexOf(QLatin1Char(' '));
    if (spaceIndex <= 0) {
        return -1;
    }
    QString stamp = line.left(spaceIndex);
    const int dotIndex = stamp.indexOf(QLatin1Char('.'));
    if (dotIndex >= 0) {
        int digitEnd = dotIndex + 1;
        while (digitEnd < stamp.size() && stamp.at(digitEnd).isDigit()) {
            ++digitEnd;
        }
        if (digitEnd - dotIndex - 1 > 3) {
            stamp.remove(dotIndex + 4, digitEnd - dotIndex - 4);
        }
    }
    const QDateTime parsed = QDateTime::fromString(stamp, Qt::ISODateWithMs);
    return parsed.isValid() ? parsed.toMSecsSinceEpoch() : -1;
}

} // namespace

AppUpdateInstallOutcome::Result AppUpdateInstallOutcome::evaluate(
    const QString& currentVersion,
    const QString& pendingVersion,
    qint64 pendingStartedAtMs,
    const QString& installLogText,
    qint64 nowMs)
{
    Result result;
    if (pendingVersion.trimmed().isEmpty()) {
        return result;
    }

    if (!CoreUpdateVersion::isNewerThan(pendingVersion, currentVersion)) {
        result.status = Status::Applied;
        return result;
    }

    // A marker without a launch time cannot be matched against the log, and keeping it
    // would re-report on every start; treat it as a failed attempt with no detail.
    if (pendingStartedAtMs <= 0) {
        result.status = Status::Failed;
        return result;
    }

    // Only lines from this attempt count: the log is append-only across updates, so an
    // old failure or an old success must not be attributed to the pending one.
    const QString failureMarker = QStringLiteral("Update failed:");
    const QString appliedMarker = QStringLiteral("Starting updated SongBird.");
    for (const QString& rawLine : installLogText.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        const int failureIndex = line.indexOf(failureMarker);
        const int appliedIndex = line.indexOf(appliedMarker);
        if (failureIndex < 0 && appliedIndex < 0) {
            continue;
        }
        if (logLineTimestampMs(line) < pendingStartedAtMs) {
            continue;
        }
        if (failureIndex >= 0) {
            result.status = Status::Failed;
            result.failureDetail = line.mid(failureIndex + failureMarker.size()).trimmed();
            return result;
        }
        // The first verdict line of the attempt is the verdict. The script writes this one
        // only after the new executable has been moved into place, so the install landed even
        // if the process reading this is still the old version: the user relaunched the old
        // executable by hand inside the grace window (the single-instance guard is released
        // before quitting for the update, so that is possible), and the script then swapped
        // the file underneath it. A failure line after this one can only be Start-Process
        // failing to launch the new executable -- the files are already swapped -- which is
        // not an install failure, so it is not looked for.
        result.status = Status::Applied;
        return result;
    }

    // A marker stamped in the future means the clock moved backwards after it was
    // recorded. No verdict line was found above, and waiting out the grace window
    // would keep it Pending until the clock catches up -- days, for a big rollback --
    // so resolve it as failed now and let the caller clear it.
    if (pendingStartedAtMs > nowMs) {
        result.status = Status::Failed;
        return result;
    }

    result.status = nowMs - pendingStartedAtMs < kInstallGraceMs ? Status::Pending
                                                                  : Status::Failed;
    return result;
}
