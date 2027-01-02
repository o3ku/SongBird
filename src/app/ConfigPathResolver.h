#pragma once

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>

#include "common/AppPaths.h"

inline QString resolveDefaultConfigPath()
{
    const QString currentDirectoryPath = QDir::current().filePath(QStringLiteral("songbird.json"));
    if (QFileInfo::exists(currentDirectoryPath)) {
        return currentDirectoryPath;
    }

    return QDir(AppPaths::applicationDirectory()).filePath(QStringLiteral("songbird.json"));
}

inline bool configArgumentsMarkDefault(const QStringList& arguments)
{
    return arguments.contains(AppPaths::configIsDefaultArgument());
}

// One spelling of a configuration path for comparison: backslashes become
// slashes (a --config typed or pinned on Windows arrives as
// "D:\cfg\songbird.json" while the default resolves with slashes), a
// relative path is absolutised against the launch working directory, "." and
// ".." segments are cleaned away, and the result is case-folded only where
// the filesystem is case-insensitive (Windows) -- on a case-sensitive
// filesystem SongBird.json is a different file and must stay a different
// instance. Pure and parameterised so the Windows spellings are testable on
// any platform: QFileInfo would treat a drive-letter path as relative on
// POSIX and glue the working directory in front of it.
inline QString normalizeConfigPathForComparison(
    const QString& path,
    const QString& currentDirectory,
    bool caseInsensitivePaths)
{
    QString normalized = path.trimmed();
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (normalized.isEmpty()) {
        return {};
    }

    const bool drivePrefixed = normalized.size() >= 2
        && normalized.at(0).isLetter()
        && normalized.at(1) == QLatin1Char(':');
    if (!drivePrefixed && !normalized.startsWith(QLatin1Char('/'))) {
        QString base = currentDirectory.trimmed();
        base.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (base.isEmpty()) {
            base = QDir::currentPath();
        }
        normalized = base + QLatin1Char('/') + normalized;
    }

    normalized = QDir::cleanPath(normalized);
    return caseInsensitivePaths ? normalized.toLower() : normalized;
}

inline bool configPathsReferToSameFile(
    const QString& first,
    const QString& second,
    const QString& currentDirectory,
    bool caseInsensitivePaths)
{
    const QString normalizedFirst =
        normalizeConfigPathForComparison(first, currentDirectory, caseInsensitivePaths);
    const QString normalizedSecond =
        normalizeConfigPathForComparison(second, currentDirectory, caseInsensitivePaths);
    return !normalizedFirst.isEmpty() && normalizedFirst == normalizedSecond;
}

// Whether this launch is the default instance: either a relaunch pinned the
// configuration and marked it as the default (see
// AppPaths::configIsDefaultArgument), or the requested path names the
// default file under any spelling -- an explicit --config naming the
// default file is still the default.
inline bool resolveConfigIsDefault(
    const QStringList& arguments,
    const QString& requestedConfigPath,
    const QString& defaultConfigPath,
    const QString& currentDirectory,
    bool caseInsensitivePaths)
{
    return configArgumentsMarkDefault(arguments)
        || configPathsReferToSameFile(
               requestedConfigPath, defaultConfigPath, currentDirectory, caseInsensitivePaths);
}

inline QString resolveRequestedConfigPath(const QStringList& arguments)
{
    for (int index = 1; index < arguments.size(); ++index) {
        const QString argument = arguments.at(index);
        QString requested;
        if (argument == QStringLiteral("--config") && index + 1 < arguments.size()) {
            requested = arguments.at(index + 1);
        } else if (argument.startsWith(QStringLiteral("--config="))) {
            requested = argument.mid(QStringLiteral("--config=").size());
        } else {
            continue;
        }

        // An empty value (--config=, or --config followed by another flag's
        // empty string) used to resolve to an empty path: the config then
        // loaded as defaults and every save silently failed. Treat it as
        // "not requested" and fall through to the default instead.
        if (requested.trimmed().isEmpty()) {
            continue;
        }

        // A Windows drive-letter path is absolute even when this build runs
        // elsewhere (a relaunch argument composed on Windows, or a test):
        // QFileInfo on POSIX would treat "D:/cfg/custom.json" as relative
        // and glue the working directory in front of it.
        if (requested.size() >= 3 && requested.at(1) == QLatin1Char(':')
            && (requested.at(2) == QLatin1Char('/') || requested.at(2) == QLatin1Char('\\'))
            && requested.at(0).isLetter()) {
            return requested;
        }

        // Absolutise now, while the working directory is still the one the
        // user launched from. A relative path kept as-is would re-resolve
        // against whatever the working directory happens to be at each later
        // save -- and state/backups/guiConfigs all derive from this path, so
        // the whole data set would drift with it.
        return QFileInfo(requested).absoluteFilePath();
    }

    return resolveDefaultConfigPath();
}

// Relaunch arguments that pin the resolved configuration file. A relaunch
// (admin elevation, autostart, app update) does not inherit the working
// directory the config was resolved from, so without an explicit --config a
// working-directory config silently becomes the executable-directory one.
// An explicit --config the user already passed is left alone. When the
// resolved configuration is the default instance, the marker rides along
// (see AppPaths::configIsDefaultArgument) -- also when the user passed
// --config themselves, because naming the working-directory default
// explicitly is exactly the case the next process cannot recognise as the
// default. A
// marker left over from an earlier relaunch is removed when this instance
// is not the default, so the arguments never claim both.
inline QStringList ensureConfigArgument(
    QStringList arguments,
    const QString& resolvedConfigPath,
    bool resolvedConfigIsDefault = false)
{
    if (!resolvedConfigIsDefault) {
        arguments.removeAll(AppPaths::configIsDefaultArgument());
    }
    if (resolvedConfigPath.trimmed().isEmpty()) {
        return arguments;
    }

    bool hasConfigArgument = false;
    for (const QString& argument : arguments) {
        if (argument == QStringLiteral("--config")
            || argument.startsWith(QStringLiteral("--config="))) {
            hasConfigArgument = true;
            break;
        }
    }
    if (!hasConfigArgument) {
        arguments.append(QStringLiteral("--config=%1").arg(resolvedConfigPath));
    }
    if (resolvedConfigIsDefault && !configArgumentsMarkDefault(arguments)) {
        arguments.append(AppPaths::configIsDefaultArgument());
    }
    return arguments;
}
