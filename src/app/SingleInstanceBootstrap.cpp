#include "app/SingleInstanceBootstrap.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>

#include "platform/SingleInstanceGuard.h"

namespace {

QString singleInstanceKeyForConfig(const QString& configPath)
{
    if (configPath.trimmed().isEmpty()) {
        return QStringLiteral("SongBird-single-instance");
    }
    const QString normalized = QDir::cleanPath(
        QFileInfo(configPath).absoluteFilePath()).toLower();
    const QByteArray digest = QCryptographicHash::hash(
        normalized.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QStringLiteral("SongBird-single-instance-%1")
        .arg(QString::fromLatin1(digest.left(16)));
}

} // namespace

SingleInstanceBootstrap* SingleInstanceBootstrap::currentInstance_ = nullptr;

SingleInstanceBootstrap::SingleInstanceBootstrap(const QString& configPath)
    : key_(singleInstanceKeyForConfig(configPath))
    , guard_(std::make_unique<SingleInstanceGuard>(key_))
{
    currentInstance_ = this;
}

SingleInstanceBootstrap::~SingleInstanceBootstrap()
{
    if (currentInstance_ == this) {
        currentInstance_ = nullptr;
    }
}

bool SingleInstanceBootstrap::tryAcquire()
{
    return guard_ != nullptr && guard_->tryAcquire();
}

void SingleInstanceBootstrap::release()
{
    guard_.reset();
}

void SingleInstanceBootstrap::releaseCurrentInstance()
{
    if (currentInstance_ != nullptr) {
        currentInstance_->release();
    }
}

bool SingleInstanceBootstrap::reacquireCurrentInstance()
{
    if (currentInstance_ == nullptr) {
        return false;
    }

    if (currentInstance_->guard_ == nullptr) {
        currentInstance_->guard_ = std::make_unique<SingleInstanceGuard>(currentInstance_->key_);
    }
    return currentInstance_->tryAcquire();
}
