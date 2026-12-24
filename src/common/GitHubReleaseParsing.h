#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

namespace GitHubReleaseParsing {

struct ReleaseAsset {
    QString name;
    QUrl downloadUrl;
    // Bare lowercase SHA-256 hex from the asset's `digest` field, or empty
    // when the release publishes none. See DownloadIntegrity.
    QString sha256Digest;
    qint64 sizeBytes = 0;
};

struct Release {
    QString tagName;
    QString name;
    QUrl htmlUrl;
    bool prerelease = false;
    bool draft = false;
    QList<ReleaseAsset> assets;
};

enum class ParseStatus {
    Ok,
    ParseError,
    NotArray,
};

struct ParseResult {
    ParseStatus status = ParseStatus::ParseError;
    QString parseError;
    QString objectMessage;
    QList<Release> releases;
};

// Shared GitHub releases JSON walker for the app-update and core-update
// metadata parsers. Filtering (drafts/prereleases/empty tags) and user-facing
// error text stay with the callers because each owns a distinct translation
// context.
ParseResult parseGitHubReleaseList(const QByteArray& payload);

} // namespace GitHubReleaseParsing
