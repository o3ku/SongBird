#pragma once

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QString>

// The identity of one running installation: the configuration file it
// resolved at startup. Two --config values are two instances that may run
// side by side (the single-instance guard is keyed this way), so anything
// one instance must not touch on behalf of another -- its runtime
// directory, the core pid file, its logs -- is scoped by the same key. One
// derivation, shared, so the guard and the paths can never disagree about
// which instance is which.
//
// Empty for an empty path: no configuration resolved means the default
// instance, which keeps the historical unscoped names.
inline QString instanceKeyForConfigPath(const QString& configPath)
{
    if (configPath.trimmed().isEmpty()) {
        return {};
    }
    const QString normalized = QDir::cleanPath(
        QFileInfo(configPath).absoluteFilePath()).toLower();
    const QByteArray digest = QCryptographicHash::hash(
        normalized.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QString::fromLatin1(digest.left(16));
}
