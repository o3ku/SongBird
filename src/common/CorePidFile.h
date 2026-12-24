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
inline QString corePidFilePathIn(const QString& directory)
{
    if (directory.trimmed().isEmpty()) {
        return {};
    }
    return QDir(directory).filePath(QStringLiteral("core.pid"));
}

inline QString corePidFilePath()
{
    return corePidFilePathIn(AppPaths::runtimeDirectory());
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

inline QSet<qint64> readCorePids()
{
    return readCorePidsFromPaths({corePidFilePath(), legacyCorePidFilePath()});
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
