#include "app/SingleInstanceBootstrap.h"

#include "common/InstanceKey.h"
#include "platform/SingleInstanceGuard.h"

namespace {

QString singleInstanceKeyForConfig(const QString& configPath)
{
    // The same key that scopes the core pid file (common/InstanceKey.h):
    // one derivation, so the guard and the pid file always agree on which
    // instance is which. The composed names are unchanged.
    const QString instanceKey = instanceKeyForConfigPath(configPath);
    if (instanceKey.isEmpty()) {
        return QStringLiteral("SongBird-single-instance");
    }
    return QStringLiteral("SongBird-single-instance-%1").arg(instanceKey);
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
