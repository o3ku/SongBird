#include "runtime/CoreVersionCache.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>

namespace {

struct CacheState {
    QMutex mutex;
    QHash<QString, QString> versionsByKey;
};

CacheState& cacheState()
{
    static CacheState state;
    return state;
}

// path|mtime|size. An empty key means the file cannot be identified, which is never cached.
QString binaryKey(const QString& program)
{
    if (program.trimmed().isEmpty()) {
        return {};
    }
    const QFileInfo info(program);
    if (!info.exists() || !info.isFile()) {
        return {};
    }
    return QStringLiteral("%1|%2|%3")
        .arg(info.absoluteFilePath())
        .arg(info.lastModified().toMSecsSinceEpoch())
        .arg(info.size());
}

} // namespace

namespace CoreVersionCache {

QString versionFor(const QString& program, const std::function<QString()>& probe)
{
    const QString key = binaryKey(program);
    if (!key.isEmpty()) {
        CacheState& state = cacheState();
        QMutexLocker locker(&state.mutex);
        const auto it = state.versionsByKey.constFind(key);
        if (it != state.versionsByKey.cend()) {
            return it.value();
        }
    }

    // Probed outside the lock: two threads missing at once both probe, which costs one extra
    // process start and never a wrong answer.
    const QString version = probe ? probe().trimmed() : QString();
    if (!key.isEmpty() && !version.isEmpty()) {
        CacheState& state = cacheState();
        QMutexLocker locker(&state.mutex);
        state.versionsByKey.insert(key, version);
    }
    return version;
}

void clear()
{
    CacheState& state = cacheState();
    QMutexLocker locker(&state.mutex);
    state.versionsByKey.clear();
}

} // namespace CoreVersionCache
