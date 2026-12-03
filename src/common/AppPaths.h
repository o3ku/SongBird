#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QString>

// Paths that belong to the installation, and the one machine-local directory
// that belongs to the user on this machine.
//
// Everything the application derives from its own location resolves through here. Keeping it in one
// place means the set of files that move with the executable can be read off a single header instead
// of being recovered by grepping for `applicationDirPath()`, and a test that has to stay out of the
// real installation directory has exactly one thing to look at.
//
// These are the *defaults*. Code that a test has to be able to redirect takes the directory as a
// parameter rather than calling in here (see `validateCoreGeoFilesBeforeStart`), because a mutable
// global would leak from one test case into the next.
namespace AppPaths {

// The directory the executable runs from. This is the one place the app asks Qt for it.
inline QString applicationDirectory()
{
    return QCoreApplication::applicationDirPath();
}

// Machine-local application data. This directory is never synced (OneDrive) and never roams to
// another machine, so machine-local state -- generated runtime files, the core pid file and the
// session state file -- belongs here instead of next to the executable. On Windows this is the
// Local (non-roaming) %LOCALAPPDATA% path, unlike QStandardPaths::AppDataLocation which roams;
// on other platforms it is the same value as AppDataLocation. Empty when the platform cannot
// name such a directory.
inline QString localDataDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation).trimmed();
}

// Generated core configurations, the core pid file and the auxiliary TUN config live here.
inline QString runtimeDirectory()
{
    const QString base = localDataDirectory();
    if (base.isEmpty()) {
        // No machine-local directory on this platform: fall back to the historical location next
        // to the executable so the cores still start.
        return QDir(applicationDirectory()).filePath(QStringLiteral("runtime"));
    }
    return QDir(base).filePath(QStringLiteral("runtime"));
}

} // namespace AppPaths
