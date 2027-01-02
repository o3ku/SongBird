#pragma once

#include <QDir>
#include <QString>

// What a missing sing-box rule-set file means, decided from the one fact that tells the cases
// apart.
//
// A plain build ships no rule-set files, so "the profile names a tag and <app>/rule-set/<tag>.srs
// is absent" is the normal first-activation state there: the startup fetches it. The offline
// bundle, though, ships every tag the built-in profiles use -- so the same absence on a machine
// where the bundle was unpacked means the unpack was incomplete, or a file was lost afterwards.
// Reading that as "needs a download" gave the user a 180-second wait per missing file on a
// machine that is offline precisely because it is using the bundle, ending in "Geo download source
// unreachable." -- which says nothing about the actual problem.
//
// Pure: the directory is a parameter, so a test can describe an offline install without touching
// the application directory. Same discipline as the other *Policy.h / *Decision.h headers.
namespace OfflineBundlePolicy {

// True when the application directory carries the mark of an offline-bundle install: the
// rule-set directory exists. The plain build never creates it before its first download, and
// the download writes into it, so after a successful download the two installs look alike --
// which is fine, because from then on the files are there and this is not consulted again.
inline bool looksLikeOfflineInstall(const QString& ruleSetDirectory)
{
    return !ruleSetDirectory.trimmed().isEmpty() && QDir(ruleSetDirectory).exists();
}

} // namespace OfflineBundlePolicy
