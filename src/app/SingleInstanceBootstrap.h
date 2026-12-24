#pragma once

#include <memory>

#include <QString>

class SingleInstanceGuard;

class SingleInstanceBootstrap {
public:
    // The guard is per configuration file: two portable copies (or two
    // --config values) are independent installations and may run side by
    // side, while a second launch of the same configuration still folds
    // into the running instance.
    explicit SingleInstanceBootstrap(const QString& configPath = {});
    ~SingleInstanceBootstrap();

    bool tryAcquire();
    void release();

    static void releaseCurrentInstance();
    static bool reacquireCurrentInstance();

private:
    static SingleInstanceBootstrap* currentInstance_;
    QString key_;
    std::unique_ptr<SingleInstanceGuard> guard_;
};
