#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextStream>

#include "common/AppPaths.h"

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
// inside its own runtime subdirectory (runtime/<instance key>/) and only
// ever reads, writes or cleans up its own file. The default instance keeps
// the historical core.pid in the runtime root -- including the legacy
// location, which only it folds away -- so an orphan an older build
// recorded is still reaped by the next default launch instead of being
// stranded by the scoping.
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

// This process's instance key, or empty for the default instance. The one
// derivation is AppPaths::instanceKey(), shared with the runtime directory
// the file lives in, so the two can never scope differently.
inline QString currentCorePidInstanceKey()
{
    return AppPaths::instanceKey();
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

// Pids recorded by every *other* instance sharing this runtime root: the
// unscoped file when this instance is scoped, and every scoped file that
// is not this instance's own -- in the root, where a build from before the
// per-instance runtime directories recorded them, and one level down, in
// each sibling's runtime/<instance key>/ subdirectory. Port-based cleanup
// consults this so it never terminates a sibling instance's live core just
// for listening on a port this instance also configured -- that is a port
// conflict to report, not an orphan to reap. A crashed sibling's orphan is
// likewise left for that configuration's next launch, which owns its
// cleanup.
//
// `directory` is the runtime root, not this instance's own runtime
// directory: from inside runtime/<key>/ the siblings would be invisible.
// Exclusion is by file name, which is unique per instance (core.pid for
// the default, core-<key>.pid otherwise), so this instance's record is
// left out wherever it sits -- including a pre-isolation copy of its own
// scoped file still in the root.
inline QSet<qint64> readOtherInstanceCorePidsIn(
    const QString& directory,
    const QString& ownInstanceKey)
{
    if (directory.trimmed().isEmpty()) {
        return {};
    }
    const QString ownFileName = corePidFileNameForInstanceKey(ownInstanceKey);
    const QStringList pidFilePatterns{
        QStringLiteral("core.pid"), QStringLiteral("core-*.pid")};
    QStringList paths;
    const auto collectFrom = [&paths, &ownFileName, &pidFilePatterns](
                                 const QString& candidateDirectory) {
        const QStringList candidates =
            QDir(candidateDirectory).entryList(pidFilePatterns, QDir::Files);
        for (const QString& candidate : candidates) {
            if (candidate.compare(ownFileName, Qt::CaseInsensitive) != 0) {
                paths.append(QDir(candidateDirectory).filePath(candidate));
            }
        }
    };
    collectFrom(directory);
    const QStringList subdirectories = QDir(directory).entryList(
        QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& subdirectory : subdirectories) {
        collectFrom(QDir(directory).filePath(subdirectory));
    }
    return readCorePidsFromPaths(paths);
}

inline QSet<qint64> readOtherInstanceCorePids()
{
    const QString ownInstanceKey = currentCorePidInstanceKey();
    QSet<qint64> pids = readOtherInstanceCorePidsIn(
        AppPaths::runtimeRootDirectory(), ownInstanceKey);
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
