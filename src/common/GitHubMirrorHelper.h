#pragma once

#include <QList>
#include <QString>
#include <QUrl>

// GitHub mirrors, and which downloads may use them.
//
// The three mirrors are INTENTIONAL, not a leftover: in regions where github.com is
// unreachable or unusably slow, downloads fall back to them so updates still work at all.
// A mirror is still a man in the middle -- it serves whatever bytes it chooses -- so a
// mirror may only ever carry BYTES, never trust. The checksum that vouches for those bytes
// is anchored to the official GitHub channel instead (see ReleaseChecksum.h): release
// metadata is fetched official-first, and a checksum is only an official anchor when the
// metadata that named it arrived from github.com. When GitHub itself is unreachable the
// install falls back to a mirror-supplied checksum, which only proves the bytes are
// self-consistent with what the mirror said, and the install says so loudly. That
// availability-over-verification tradeoff is deliberate; see the CHANGELOG entry for fix 3.
inline QStringList githubMirrorPrefixes()
{
    return {
        QStringLiteral("https://ghfast.top/"),
        QStringLiteral("https://mirror.ghproxy.com/"),
        QStringLiteral("https://ghproxy.net/")
    };
}

inline bool isGitHubOriginUrl(const QUrl& url)
{
    const QString host = url.host().trimmed().toLower();
    return host == QStringLiteral("github.com")
        || host == QStringLiteral("api.github.com")
        || host.endsWith(QStringLiteral(".github.com"))
        || host.endsWith(QStringLiteral(".githubusercontent.com"));
}

// Candidate sources for a package download: mirrors first, origin last.
// The origin is unreachable or unusably slow on the networks this app is
// built for, and a package fetched from a mirror is verified afterwards
// against the official anchor (the SHA-256 digest from the release
// metadata, see DownloadIntegrity / ReleaseChecksum), never against the
// mirror that served it, so mirror-first does not weaken integrity.
inline QList<QUrl> buildGitHubMirrorCandidateUrls(const QUrl& url)
{
    QList<QUrl> result;
    if (!url.isValid() || url.scheme().trimmed().isEmpty()) {
        return result;
    }

    if (!isGitHubOriginUrl(url)) {
        result.append(url);
        return result;
    }

    const QString encodedUrl = url.toString(QUrl::FullyEncoded);
    for (const QString& prefix : githubMirrorPrefixes()) {
        result.append(QUrl(prefix + encodedUrl));
    }
    result.append(url);

    return result;
}

// Candidate sources for release *metadata*: origin first, mirrors only as a
// fallback. The metadata carries the asset digests that package verification
// anchors on, so a digest served by a mirror would only prove the package
// matches whatever the mirror chose to publish; no later check could tell
// it apart from GitHub's own. Metadata is small and the API host is
// reachable from far more networks than the download host, so origin-first
// costs little -- one metadata timeout where GitHub is unreachable, after
// which the mirrors answer as before. When only a mirror answers, callers
// flag the metadata as unanchored in the progress log.
inline QList<QUrl> buildGitHubOfficialFirstCandidateUrls(const QUrl& url)
{
    QList<QUrl> result;
    if (!url.isValid() || url.scheme().trimmed().isEmpty()) {
        return result;
    }

    if (!isGitHubOriginUrl(url)) {
        result.append(url);
        return result;
    }

    result.append(url);
    const QString encodedUrl = url.toString(QUrl::FullyEncoded);
    for (const QString& prefix : githubMirrorPrefixes()) {
        result.append(QUrl(prefix + encodedUrl));
    }

    return result;
}

// The same origin-first list under the name the metadata callers use: it is
// release metadata (and geo metadata) that must try the origin first, for
// the anchoring reason above. Both spellings stay so neither call site has
// to rename for the other's sake.
inline QList<QUrl> buildGitHubMetadataCandidateUrls(const QUrl& url)
{
    return buildGitHubOfficialFirstCandidateUrls(url);
}
