#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QString>
#include <QStringList>

#include "common/AppPaths.h"

// Removal of the generated core configurations when a session stops and on exit.
//
// The primary generated config carries the active node's credentials in
// plain text, so it must not outlive the session that wrote it: the next
// start regenerates it from the primary config. The auxiliary TUN config is
// generated the same way and goes with it. Everything else in the runtime
// directory stays -- the pid file is the orphan-cleanup record and the
// runtime state file holds the proxy snapshots a later start may still need
// to restore from.
//
// `preservedPaths` names files that must survive even though their name
// matches a generated pattern: a custom server whose source file the user
// pointed at a generated-looking path (e.g. copied a generated config into
// place as their own) owns that file, and deleting it would destroy their
// source, not our scratch. Comparison is by cleaned absolute path, case-
// insensitively, with the canonical form included when the file exists so
// a symlinked spelling is recognised too.
//
// The directory is a parameter so tests point it at a temporary directory
// instead of the real runtime directory. Returns the paths actually
// removed, for logging; a file that cannot be removed is left for the next
// stop or exit rather than failing shutdown.
namespace GeneratedRuntimeConfigCleanup {

inline QSet<QString> normalizedPreservedPaths(const QStringList& preservedPaths)
{
    QSet<QString> normalized;
    for (const QString& path : preservedPaths) {
        if (path.trimmed().isEmpty()) {
            continue;
        }
        const QFileInfo info(path.trimmed());
        normalized.insert(QDir::cleanPath(info.absoluteFilePath()).toLower());
        const QString canonical = info.canonicalFilePath();
        if (!canonical.isEmpty()) {
            normalized.insert(QDir::cleanPath(canonical).toLower());
        }
    }
    return normalized;
}

inline bool isPreservedPath(const QString& path, const QSet<QString>& preserved)
{
    if (preserved.isEmpty()) {
        return false;
    }
    const QFileInfo info(path);
    if (preserved.contains(QDir::cleanPath(info.absoluteFilePath()).toLower())) {
        return true;
    }
    const QString canonical = info.canonicalFilePath();
    return !canonical.isEmpty()
        && preserved.contains(QDir::cleanPath(canonical).toLower());
}

inline QStringList removeGeneratedConfigsIn(
    const QString& directory,
    const QStringList& preservedPaths = {})
{
    QStringList removed;
    if (directory.trimmed().isEmpty()) {
        return removed;
    }

    const QSet<QString> preserved = normalizedPreservedPaths(preservedPaths);
    const QDir dir(directory);
    const QStringList names = dir.entryList(
        {QStringLiteral("config.generated.*"),
         QStringLiteral("tun-singbox-compat.json")},
        QDir::Files);
    for (const QString& name : names) {
        const QString path = dir.filePath(name);
        if (isPreservedPath(path, preserved)) {
            continue;
        }
        if (QFile::remove(path)) {
            removed.append(path);
        }
    }
    return removed;
}

// The directories are parameters so the per-instance rule is testable
// against temporary directories; removeGeneratedConfigs() below is the
// stop/exit entry point that supplies the real ones.
inline QStringList removeGeneratedConfigsForInstance(
    const QString& runtimeDirectory,
    const QString& legacyDirectory,
    bool isDefaultInstance,
    const QStringList& preservedPaths = {})
{
    QStringList removed =
        removeGeneratedConfigsIn(runtimeDirectory, preservedPaths);
    if (!isDefaultInstance) {
        return removed;
    }
    if (legacyDirectory.compare(runtimeDirectory, Qt::CaseInsensitive) != 0) {
        removed.append(removeGeneratedConfigsIn(legacyDirectory, preservedPaths));
    }
    return removed;
}

// The stop/exit entry point: this instance's runtime directory, plus --
// for the default instance only -- the legacy one beside the executable,
// where an older build may have left a generated config with credentials
// that nothing else will ever remove. The legacy directory is the default
// instance's history: a --config instance sweeping it would delete the
// default instance's generated config out from under a running session,
// the exact cross-instance reach the per-instance runtime directories
// exist to prevent. Its own directory is runtime/<instance key>/, which
// the first call already covers.
inline QStringList removeGeneratedConfigs(const QStringList& preservedPaths = {})
{
    return removeGeneratedConfigsForInstance(
        AppPaths::runtimeDirectory(),
        AppPaths::legacyRuntimeDirectory(),
        AppPaths::instanceKey().isEmpty(),
        preservedPaths);
}

} // namespace GeneratedRuntimeConfigCleanup
