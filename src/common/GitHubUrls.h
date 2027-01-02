#pragma once

#include <QString>
#include <QUrl>

#include "common/SingBoxPaths.h"

inline QString githubRepositoryUrl(const QString& repositoryPath)
{
    return QStringLiteral("https://github.com/%1").arg(repositoryPath);
}

inline QString githubReleasesPageUrl(const QString& repositoryPath)
{
    return QStringLiteral("%1/releases").arg(githubRepositoryUrl(repositoryPath));
}

inline QUrl githubReleasesApiUrl(const QString& repositoryPath, int perPage)
{
    return QUrl(QStringLiteral("https://api.github.com/repos/%1/releases?per_page=%2")
                    .arg(repositoryPath)
                    .arg(perPage));
}

inline QUrl githubReleaseDownloadUrl(
    const QString& repositoryPath,
    const QString& releaseTag,
    const QString& assetName)
{
    return QUrl(QStringLiteral("%1/download/%2/%3")
                    .arg(githubReleasesPageUrl(repositoryPath))
                    .arg(releaseTag)
                    .arg(assetName));
}

// GitHub's "latest stable release" download form. The tag form
// (.../releases/download/latest/<asset>) only works for repositories that
// literally publish a `latest` tag (MetaCubeX/meta-rules-dat does;
// Loyalsoldier/v2ray-rules-dat and XTLS/Xray-core do not, so that form 404s
// for them -- issue #26). Callers that already fetched release metadata
// should prefer the asset's browser_download_url instead, which pins the
// file to the same release the checksum came from.
inline QUrl githubLatestReleaseDownloadUrl(const QString& repositoryPath, const QString& assetName)
{
    return QUrl(QStringLiteral("%1/latest/download/%2")
                    .arg(githubReleasesPageUrl(repositoryPath))
                    .arg(assetName));
}

inline QUrl githubRawContentUrl(const QString& repositoryPath, const QString& branch, const QString& path)
{
    return QUrl(QStringLiteral("https://raw.githubusercontent.com/%1/%2/%3")
                    .arg(repositoryPath)
                    .arg(branch)
                    .arg(path));
}

inline QString songbirdRepositoryPath()
{
    return QStringLiteral("o3ku/SongBird");
}

inline QString xrayRepositoryPath()
{
    return QStringLiteral("XTLS/Xray-core");
}

inline QString singBoxRepositoryPath()
{
    return QStringLiteral("SagerNet/sing-box");
}

inline QString v2rayRulesDatRepositoryPath()
{
    return QStringLiteral("Loyalsoldier/v2ray-rules-dat");
}

// The geodata mihomo fetches for itself when it finds none on disk. Its binaries point at this
// repository's `latest` release, so seeding from anywhere else would silently change the rules the
// core resolves.
inline QString metaRulesDatRepositoryPath()
{
    return QStringLiteral("MetaCubeX/meta-rules-dat");
}

inline QString singGeositeRepositoryPath()
{
    return QStringLiteral("SagerNet/sing-geosite");
}

inline QString singGeoipRepositoryPath()
{
    return QStringLiteral("SagerNet/sing-geoip");
}

inline QString songbirdProjectPageUrl()
{
    return githubRepositoryUrl(songbirdRepositoryPath());
}

inline QString songbirdReleasePageUrl()
{
    return githubReleasesPageUrl(songbirdRepositoryPath());
}

inline QUrl songbirdReleasesApiUrl()
{
    return githubReleasesApiUrl(songbirdRepositoryPath(), 10);
}

inline QUrl singRuleSetDownloadUrl(const QString& repositoryPath, const QString& tag)
{
    // The tag becomes a path segment of the raw-content URL. An invalid one
    // (SingBoxPaths::isValidRuleSetTag) names no published file, and letting
    // it through would let `../` walk out of the rule-set branch, so there
    // is no URL to build for it.
    if (!SingBoxPaths::isValidRuleSetTag(tag)) {
        return {};
    }
    return githubRawContentUrl(repositoryPath, QStringLiteral("rule-set"), QStringLiteral("%1.srs").arg(tag));
}
