#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextStream>

#include "common/AppPaths.h"
#include "common/InstanceKey.h"

// The pid file lives in the runtime directory (local data), not beside the
// executable. Builds before that move wrote it to the legacy runtime
// directory; reads merge both locations so an orphan core recorded by an
// older build is still cleaned up, and the first write folds the legacy
// file into the new one and removes it, so the legacy location is consulted
// only until that first write.
//
// The file is per instance. Two --config values are two installations that
// may run side by side (the single-instance guard is keyed by the config
// path), and a single shared core.pid let the second instance's startup
// orphan cleanup terminate the first instance's live core and clear its
// record. So a non-default instance records into core-<instance key>.pid
// and only ever reads, writes or cleans up its own file. The default
// instance keeps the historical core.pid -- including the legacy location,
// which only it folds away -- so an orphan an older build recorded is
// still reaped by the next default launch instead of being stranded by
// the scoping.
inline QString corePidFileNameForInstanceKey(const QString& instanceKey)
{
    if (instanceKey.trimmed().isEmpty()) {
        return QStringLiteral("core.pid");
    }
    return QStringLiteral("core-%1.pid").arg(instanceKey.trimmed());
}

inline QString corePidFilePathIn(
    const QString& directory,
    const QString& instanceKey = QString())
{
    if (directory.trimmed().isEmpty()) {
        return {};
    }
    return QDir(directory).filePath(corePidFileNameForInstanceKey(instanceKey));
}

// This process's instance key, or empty for the default instance. Empty
// when no configuration was resolved (tests, tools): that is the default
// instance by definition and keeps the unscoped file.
inline QString currentCorePidInstanceKey()
{
    if (AppPaths::resolvedConfigIsDefault()
        || AppPaths::resolvedConfigPath().trimmed().isEmpty()) {
        return {};
    }
    return instanceKeyForConfigPath(AppPaths::resolvedConfigPath());
}

inline QString corePidFilePath()
{
    return corePidFilePathIn(
        AppPaths::runtimeDirectory(), currentCorePidInstanceKey());
}

inline QString legacyCorePidFilePath()
{
    return corePidFilePathIn(AppPaths::legacyRuntimeDirectory());
}

inline QSet<qint64> readCorePidsFromPaths(const QStringList& paths)
{
    QSet<qint64> pids;
    for (const QString& path : paths) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }

        QTextStream stream(&file);
        while (!stream.atEnd()) {
            const QString line = stream.readLine().trimmed();
            if (line.isEmpty()) {
                continue;
            }
            bool ok = false;
            const qint64 pid = line.toLongLong(&ok);
            if (ok && pid > 0) {
                pids.insert(pid);
            }
        }
    }
    return pids;
}

// Only this instance's records. The legacy location belongs to the default
// instance alone: a scoped instance merging it in would claim (and then
// fold away) pids that are the default instance's to clean up.
inline QSet<qint64> readCorePids()
{
    if (currentCorePidInstanceKey().isEmpty()) {
        return readCorePidsFromPaths({corePidFilePath(), legacyCorePidFilePath()});
    }
    return readCorePidsFromPaths(QStringList{corePidFilePath()});
}

// Pids recorded by every *other* instance sharing this runtime directory:
// the unscoped file when this instance is scoped, and every scoped file
// that is not this instance's own. Port-based cleanup consults this so it
// never terminates a sibling instance's live core just for listening on a
// port this instance also configured -- that is a port conflict to report,
// not an orphan to reap. A crashed sibling's orphan is likewise left for
// that configuration's next launch, which owns its cleanup.
inline QSet<qint64> readOtherInstanceCorePidsIn(
    const QString& directory,
    const QString& ownInstanceKey)
{
    if (directory.trimmed().isEmpty()) {
        return {};
    }
    const QString ownFileName = corePidFileNameForInstanceKey(ownInstanceKey);
    QStringList paths;
    const QStringList candidates = QDir(directory).entryList(
        QStringList{QStringLiteral("core.pid"), QStringLiteral("core-*.pid")},
        QDir::Files);
    for (const QString& candidate : candidates) {
        if (candidate.compare(ownFileName, Qt::CaseInsensitive) != 0) {
            paths.append(QDir(directory).filePath(candidate));
        }
    }
    return readCorePidsFromPaths(paths);
}

inline QSet<qint64> readOtherInstanceCorePids()
{
    const QString ownInstanceKey = currentCorePidInstanceKey();
    QSet<qint64> pids = readOtherInstanceCorePidsIn(
        AppPaths::runtimeDirectory(), ownInstanceKey);
    if (!ownInstanceKey.isEmpty()) {
        // The legacy file is the default instance's (or an older build's)
        // record, never this scoped instance's to act on.
        pids.unite(readCorePidsFromPaths(QStringList{legacyCorePidFilePath()}));
    }
    return pids;
}

inline void writeCorePidsToPath(const QString& path, const QSet<qint64>& pids)
{
    if (path.trimmed().isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return;
    }

    QTextStream stream(&file);
    for (qint64 pid : pids) {
        stream << pid << '\n';
    }
}

inline void writeCorePids(const QSet<qint64>& pids)
{
    const QString path = corePidFilePath();
    writeCorePidsToPath(path, pids);

    if (!currentCorePidInstanceKey().isEmpty()) {
        // A scoped instance never touches the legacy file: it is the
        // default instance's record to fold away, and removing it here
        // would strand (or claim) another instance's orphan.
        return;
    }
    // The merged set now lives in the new location; the legacy file has
    // served its one cleanup and must not be read again, or a pid recorded
    // there could be acted on twice after the process id is reused.
    const QString legacyPath = legacyCorePidFilePath();
    if (!path.isEmpty() && !legacyPath.isEmpty()
        && legacyPath.compare(path, Qt::CaseInsensitive) != 0) {
        QFile::remove(legacyPath);
    }
}

inline void recordCorePid(qint64 pid)
{
    if (pid <= 0) {
        return;
    }
    QSet<qint64> pids = readCorePids();
    pids.insert(pid);
    writeCorePids(pids);
}

inline void removeCorePid(qint64 pid)
{
    if (pid <= 0) {
        return;
    }
    QSet<qint64> pids = readCorePids();
    pids.remove(pid);
    writeCorePids(pids);
}
