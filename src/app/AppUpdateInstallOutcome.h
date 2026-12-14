#pragma once

#include <QString>

// Decides what a pending app-update marker means on the start after the install script
// was launched. Pure value logic over the running version and the install log text, so
// the outcome rules are testable without a tray, a script, or a second process.
namespace AppUpdateInstallOutcome {

enum class Status {
    // No pending marker: nothing to report.
    None,
    // The install landed: the running version is the pending one (or newer), or the log
    // carries this attempt's "Starting updated SongBird." line, which the script writes only
    // after the new executable is in place -- the process reading it may still be the old
    // version if the user relaunched the old executable by hand while the script waited.
    // Clear the marker silently.
    Applied,
    // The version is still the old one and the install is known not to have landed:
    // either the log carries an "Update failed:" line from this attempt, or the attempt
    // is old enough that no script can still be working on it. Report once, then clear.
    Failed,
    // The version is still the old one but the script may still be running (it waits
    // for the old process to exit, and the user may have relaunched the old executable
    // by hand meanwhile). Keep the marker and ask again shortly; reporting now could
    // announce a failure for an install that is about to succeed.
    Pending
};

struct Result {
    Status status = Status::None;
    // The install script's own failure detail, when the log carried one.
    QString failureDetail;
};

// How long an install attempt may plausibly still be in flight. The script waits up to
// 30 s for the old process, then swaps files and relaunches; two minutes covers a slow
// disk and an elevation prompt the user is still looking at.
inline constexpr qint64 kInstallGraceMs = 120000;

Result evaluate(
    const QString& currentVersion,
    const QString& pendingVersion,
    qint64 pendingStartedAtMs,
    const QString& installLogText,
    qint64 nowMs);

} // namespace AppUpdateInstallOutcome
