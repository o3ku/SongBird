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
// An explicit --config the user already passed is left alone.
inline QStringList ensureConfigArgument(QStringList arguments, const QString& resolvedConfigPath)
{
    if (resolvedConfigPath.trimmed().isEmpty()) {
        return arguments;
    }
    for (const QString& argument : arguments) {
        if (argument == QStringLiteral("--config")
            || argument.startsWith(QStringLiteral("--config="))) {
            return arguments;
        }
    }
    arguments.append(QStringLiteral("--config=%1").arg(resolvedConfigPath));
    return arguments;
}
