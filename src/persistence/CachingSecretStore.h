#pragma once

#include <memory>
#include <utility>

#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QString>

#include "platform/ISecretStore.h"

// Remembers the platform store's answers for the life of the repository.
//
// Every save protected every credential again (one DPAPI/Keychain call per node `id`), and the
// "is the file already up to date" check decrypted every stored credential again, so a config
// with a few hundred nodes paid two platform calls per node on each save, even when nothing had
// changed. A credential that was protected or decrypted once in this process is answered from
// memory instead: the same plaintext reuses the ciphertext it was last stored as, and a stored
// value this process already decrypted (or produced) maps straight back to its plaintext.
//
// Reusing a ciphertext is what an unchanged file already does; the stored form stays valid for
// the same machine and user. The plaintext held here is the plaintext the in-memory Config
// already holds. Only successful answers are cached, so a failure is retried on the next call.
// The cache is bounded: past kMaxEntries it is dropped and rebuilt from the next calls.
class CachingSecretStore final : public ISecretStore {
public:
    static constexpr int kMaxEntries = 8192;

    explicit CachingSecretStore(std::unique_ptr<const ISecretStore> inner)
        : inner_(std::move(inner))
    {
    }

    bool available() const override { return inner_ != nullptr && inner_->available(); }

    QString protect(const QString& plaintext) const override
    {
        if (inner_ == nullptr || plaintext.isEmpty()) {
            return inner_ != nullptr ? inner_->protect(plaintext) : QString();
        }
        {
            QMutexLocker locker(&mutex_);
            const auto it = storedByPlaintext_.constFind(plaintext);
            if (it != storedByPlaintext_.cend()) {
                return it.value();
            }
        }
        const QString stored = inner_->protect(plaintext);
        if (!stored.isEmpty()) {
            remember(plaintext, stored);
        }
        return stored;
    }

    QString unprotect(const QString& stored) const override
    {
        if (inner_ == nullptr || stored.isEmpty()) {
            return inner_ != nullptr ? inner_->unprotect(stored) : QString();
        }
        {
            QMutexLocker locker(&mutex_);
            const auto it = plaintextByStored_.constFind(stored);
            if (it != plaintextByStored_.cend()) {
                return it.value();
            }
        }
        const QString plaintext = inner_->unprotect(stored);
        if (!plaintext.isEmpty()) {
            remember(plaintext, stored);
        }
        return plaintext;
    }

private:
    void remember(const QString& plaintext, const QString& stored) const
    {
        QMutexLocker locker(&mutex_);
        if (storedByPlaintext_.size() >= kMaxEntries || plaintextByStored_.size() >= kMaxEntries) {
            storedByPlaintext_.clear();
            plaintextByStored_.clear();
        }
        storedByPlaintext_.insert(plaintext, stored);
        plaintextByStored_.insert(stored, plaintext);
    }

    std::unique_ptr<const ISecretStore> inner_;
    mutable QMutex mutex_;
    mutable QHash<QString, QString> storedByPlaintext_;
    mutable QHash<QString, QString> plaintextByStored_;
};
