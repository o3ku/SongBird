#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QString>

#include "common/InstanceKey.h"

// The application's on-disk layout: installation, per-user data and the
// machine-local runtime state.
//
// Everything the application derives from its own location or the platform's data
// directories resolves through here. Keeping it in one place means which files move
// with the executable, which follow the user and which are regenerable runtime state
// can be read off a single header instead of being recovered by grepping for
// `applicationDirPath()`, and a test that has to stay out of the real directories has
// exactly one thing to look at.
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

// The roaming per-user data directory. Logs and the shutdown record used
// to live here; they moved to localDataDirectory() below, and this remains
// as a migration source. Deliberately built from
// GenericDataLocation plus a literal "SongBird" instead of AppDataLocation: the latter
// composes <organization>/<application>, and with both names set to "SongBird" that
// produced AppData/Roaming/SongBird/SongBird -- a doubled directory that also coupled
// the on-disk layout to two identity strings in main.cpp. GenericDataLocation is the
// parent (Roaming on Windows, ~/.local/share on Linux, Application Support on macOS),
// so the result is exactly one SongBird level on every platform. Empty when the
// platform cannot name a data directory, which leaves callers disabled rather than
// writing somewhere arbitrary.
inline QString appDataDirectory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.trimmed().isEmpty()) {
        return {};
    }

    return QDir(base).filePath(QStringLiteral("SongBird"));
}

// The local (non-roaming) per-user data directory: logs and the shutdown
// record live here so they stay out of the roaming profile sync on
// Windows (AppData/Local/SongBird, one level). AppLocalDataLocation
// composes <organization>/<application> like AppDataLocation does, which
// with both names "SongBird" doubles the level again, so the composed
// levels are stripped back to the platform local root and one literal
// "SongBird" is appended. On Linux/macOS the local and
// generic locations coincide, so this resolves to the same directory as
// appDataDirectory() there. Falls back to appDataDirectory() when the
// platform cannot name a local directory, rather than disabling logging.
inline QString localDataDirectory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (base.trimmed().isEmpty()) {
        return appDataDirectory();
    }

    // AppLocalDataLocation is <local>/<organization>/<application> when an
    // organization name is set, <local>/<application> otherwise. Either way
    // the single-level directory is the platform local root plus a literal
    // "SongBird" -- deriving it from the application name instead put test
    // binaries (organization "SongBird", application "SongBirdTests") under
    // <local>/SongBird/SongBirdTests/SongBird.
    //
    // The levels are stripped lexically, never with QDir::cdUp(): cdUp()
    // only succeeds when the directory already exists on disk, so on a
    // fresh machine (or a CI runner) where <local>/<organization>/
    // <application> has never been created it failed and the fallback
    // appended "SongBird" below the un-stripped path -- exactly the doubled
    // layout this function exists to avoid, and only until something
    // created the directory and the answer changed under the caller.
    QString localRoot = QDir::cleanPath(base);
    const int levelsToLocalRoot =
        QCoreApplication::organizationName().trimmed().isEmpty() ? 1 : 2;
    for (int level = 0; level < levelsToLocalRoot; ++level) {
        const int separator = localRoot.lastIndexOf(QLatin1Char('/'));
        if (separator <= 0) {
            return QDir(base).filePath(QStringLiteral("SongBird"));
        }
        localRoot.truncate(separator);
    }
    return QDir(localRoot).filePath(QStringLiteral("SongBird"));
}

// Defined below, with the storage main() records into; declared here
// because instanceKey() and runtimeDirectory() are derived from them.
inline QString resolvedConfigPath();
inline bool resolvedConfigIsDefault();

// This process's instance key, or empty for the default instance. Empty
// when no configuration was resolved (tests, tools): that is the default
// instance by definition and keeps every historical unscoped path. The
// single derivation every per-instance path goes through, so the runtime
// directory, the core pid file and the logs can never disagree about which
// instance this process is.
inline QString instanceKey()
{
    if (resolvedConfigIsDefault() || resolvedConfigPath().trimmed().isEmpty()) {
        return {};
    }
    return instanceKeyForConfigPath(resolvedConfigPath());
}

// The unscoped runtime root: `<localData>/runtime`. The default instance's
// runtime directory is this directory itself; a --config instance gets the
// subdirectory named by its instance key (see runtimeDirectory()). The
// root stays nameable on its own because port-based cleanup has to see the
// pid files of every instance, siblings included.
inline QString runtimeRootDirectory()
{
    const QString local = localDataDirectory();
    if (local.trimmed().isEmpty()) {
        return {};
    }
    return QDir(local).filePath(QStringLiteral("runtime"));
}

// Regenerable runtime state: generated core configurations (which carry node
// credentials), the auxiliary TUN config, the core pid file and the runtime
// state file (proxy snapshots, test results). It lives under the local data
// directory, never beside the executable: a portable install may sit in a
// synced or read-only folder, and deleting this directory must cost nothing
// but a regenerated config and a retest. Resources are not runtime state and
// do not move here: geo databases stay with the core that reads them and
// sing-box rule sets stay under applicationDirectory() (SingBoxPaths).
// Empty when the platform cannot name a local directory; callers fail closed
// rather than falling back to the executable directory.
//
// Per instance: two --config values are two installations that may run side
// by side, and one shared runtime directory let each overwrite the other's
// generated config (credentials included), sing-box cache and runtime state
// -- same-named configs in different directories collided outright. A
// non-default instance therefore works in `runtime/<instance key>/`, while
// the default instance keeps `runtime/` itself, byte for byte the path it
// has always used, so nothing an existing install recorded moves or needs
// migrating.
inline QString runtimeDirectory()
{
    const QString root = runtimeRootDirectory();
    const QString key = instanceKey();
    if (root.trimmed().isEmpty() || key.isEmpty()) {
        return root;
    }
    return QDir(root).filePath(key);
}

// A core log file as named in the generated configuration. The default
// instance keeps the historical bare file name, which the core resolves
// against its working directory beside the executable. A --config
// instance gets the same name inside its own runtime directory: the bare
// name is one file both instances' cores append to, interleaving two
// sessions' output into a log neither can be diagnosed from. Falls back
// to the bare name when no runtime directory could be named -- a shared
// log beats no log, and that state already fails generated-config
// resolution before a core starts.
inline QString instanceCoreLogFilePath(const QString& fileName)
{
    if (instanceKey().isEmpty()) {
        return fileName;
    }
    const QString runtime = runtimeDirectory();
    return runtime.trimmed().isEmpty()
        ? fileName
        : QDir(runtime).filePath(fileName);
}

// Where runtimeDirectory() used to resolve, beside the executable. Nothing
// new is written here and its contents are not migrated (they regenerate);
// it is read only so an orphan core.pid left by an older build is still
// cleaned up once, and so a credential-bearing generated config an older
// build left behind can be removed on exit.
inline QString legacyRuntimeDirectory()
{
    return QDir(applicationDirectory()).filePath(QStringLiteral("runtime"));
}

// Where appDataDirectory() used to resolve before the doubled level was removed:
// AppDataLocation with organization and application both "SongBird". Only the
// one-time migration in AppDataMigration reads this; nothing new is written here.
inline QString legacyAppDataDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

// The configuration file this process resolved at startup (--config, a
// songbird.json in the working directory, or beside the executable).
// Recorded once by main() so relaunch paths that cannot see the original
// arguments -- autostart registration, the app-update script -- can pin the
// same file with an explicit --config instead of silently landing on a
// different one when the working directory differs.
inline QString& resolvedConfigPathStorage()
{
    static QString path;
    return path;
}

inline void setResolvedConfigPath(const QString& path)
{
    resolvedConfigPathStorage() = path;
}

inline QString resolvedConfigPath()
{
    return resolvedConfigPathStorage();
}

// Whether the resolved configuration is the default one (beside the
// executable, or the working-directory songbird.json a plain launch picks
// up) rather than a --config naming some other file. Recorded once by
// main() alongside the path itself: only the default instance owns the
// historical unscoped runtime directory and files (core.pid and its legacy
// location included), so a second instance with its own --config neither
// cleans up the first instance's core nor folds its pid file away. An
// explicit --config that
// names the default file is the default instance -- same file, same
// single-instance key, same owner.
inline bool& resolvedConfigIsDefaultStorage()
{
    static bool isDefault = false;
    return isDefault;
}

inline void setResolvedConfigIsDefault(bool isDefault)
{
    resolvedConfigIsDefaultStorage() = isDefault;
}

inline bool resolvedConfigIsDefault()
{
    return resolvedConfigIsDefaultStorage();
}

// The hidden relaunch marker that carries "this pinned --config is the
// default instance" across a relaunch. It exists because the pinned path
// alone cannot always say so in the new process: a default instance that
// resolved the working-directory songbird.json is relaunched from a
// different working directory (admin elevation, autostart, app update),
// where the default resolves beside the executable instead -- comparing the
// pinned path against that default then demoted the default instance to a
// --config instance with its own runtime directory. The process that
// resolved the configuration knows whether it was the default; it says so
// explicitly instead of leaving the next process to re-derive it from a
// working directory it never saw. Declared here, with the state it
// describes, so every relaunch path (including the platform autostart
// services, which cannot include the app layer's argument helpers) spells
// it the same way.
inline QString configIsDefaultArgument()
{
    return QStringLiteral("--config-is-default");
}

} // namespace AppPaths
