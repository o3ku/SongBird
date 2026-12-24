#pragma once

#include <QList>
#include <QString>
#include <QUrl>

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
// built for, and a package fetched from a mirror is verified against the
// SHA-256 digest from the release metadata before it is installed (see
// DownloadIntegrity), so mirror-first does not weaken integrity.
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
// matches whatever the mirror chose to publish. Metadata is small and the
// API host is reachable from far more networks than the download host, so
// origin-first costs little; when only a mirror answers, callers flag the
// metadata as unanchored in the progress log.
inline QList<QUrl> buildGitHubMetadataCandidateUrls(const QUrl& url)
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
