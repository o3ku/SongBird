#pragma once

#include <QString>

// Decodes credentials a former build protected at rest.
//
// Builds up to 2.13 stored proxy credentials (node UUIDs and passwords, WireGuard
// private keys, the local inbound password) through this interface: protect() turned a
// plaintext credential into a form only the machine and user account that created it can
// read. The config travels with a synced portable folder across machines, so that made
// every credential unreadable on the next machine; credentials are stored in plain text
// now and nothing calls protect(). The store stays for one job: unprotect() decodes the
// protected values a file from such a build still holds, once, on load.
//
// A platform without a store reports available() == false and the value is left as stored.
class ISecretStore {
public:
    virtual ~ISecretStore() = default;

    // True when protect()/unprotect() can work on this machine.
    virtual bool available() const = 0;

    // Returns the stored form of `plaintext`, or an empty string when it
    // cannot be protected. An empty plaintext is not protected at all and
    // returns empty, so callers must not treat an empty result as a failure
    // for an empty input.
    virtual QString protect(const QString& plaintext) const = 0;

    // Reverses protect(). Returns an empty string when `stored` is not a
    // protected value or cannot be decrypted; a protected value never
    // decrypts to empty, so an empty result always means failure here.
    virtual QString unprotect(const QString& stored) const = 0;
};

namespace SecretStoreFormat {

// The stored form is `enc:v1:<platform payload>`. The version lets a future
// format change tell old values apart instead of feeding them to the wrong
// decoder; the payload itself is opaque to every reader but the store.
inline QString protectedPrefix()
{
    return QStringLiteral("enc:v1:");
}

inline bool isProtectedValue(const QString& value)
{
    return value.startsWith(protectedPrefix());
}

inline QString stripProtectedPrefix(const QString& value)
{
    return value.mid(protectedPrefix().size());
}

} // namespace SecretStoreFormat
