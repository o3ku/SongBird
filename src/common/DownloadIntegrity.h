#pragma once

#include <QtGlobal>

#include <QByteArray>
#include <QCryptographicHash>
#include <QString>

// Integrity checks and size caps for everything this app downloads and then
// executes, installs, or parses as configuration.
//
// Update packages are fetched through third-party GitHub mirrors first (the
// origin is unreachable or unusably slow on the networks this app is built
// for), so the transport cannot be the trust anchor. The anchor is the
// SHA-256 digest GitHub publishes in the release metadata -- which is only
// worth anything when the metadata itself came from GitHub, so metadata
// requests try the origin first and mirrors only as a fallback (see
// buildGitHubMetadataCandidateUrls). A package whose bytes do not match the
// digest is discarded and the next source is tried; it is never installed.
//
// Releases old enough to carry no digest, and the built-in bootstrap core
// package, cannot be verified this way. Those downloads still proceed --
// refusing them would break first-run core setup -- but the caller reports
// the missing verification in the progress log instead of staying silent.
namespace DownloadIntegrity {

// Parses a GitHub asset `digest` field ("sha256:<64 hex>") into the bare
// lowercase hex digest. Anything else -- missing, another algorithm, a
// malformed value -- returns empty, which callers treat as "no digest
// published" rather than as a verification failure.
inline QString parseGitHubSha256Digest(const QString& digestField)
{
    const QString trimmed = digestField.trimmed();
    const QString prefix = QStringLiteral("sha256:");
    if (!trimmed.startsWith(prefix, Qt::CaseInsensitive)) {
        return {};
    }

    const QString hex = trimmed.mid(prefix.size()).trimmed().toLower();
    if (hex.size() != 64) {
        return {};
    }
    for (const QChar ch : hex) {
        if (!ch.isDigit() && (ch < QChar('a') || ch > QChar('f'))) {
            return {};
        }
    }
    return hex;
}

inline QString sha256Hex(const QByteArray& content)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
}

// True when `content` matches the expected digest and size. An empty digest
// or a non-positive size means that check was not published and is skipped;
// callers that require verification must check for an empty digest first.
inline bool verifyDownloadedBytes(
    const QByteArray& content,
    const QString& expectedSha256Hex,
    qint64 expectedSizeBytes)
{
    if (expectedSizeBytes > 0 && content.size() != expectedSizeBytes) {
        return false;
    }
    if (!expectedSha256Hex.isEmpty() && sha256Hex(content) != expectedSha256Hex) {
        return false;
    }
    return true;
}

} // namespace DownloadIntegrity

// Byte caps for downloads. Every download path also has a time limit, but a
// fast hostile or broken server can deliver gigabytes inside that window and
// the content is buffered whole in memory, so time alone does not bound
// memory. Caps sit far above legitimate sizes (a core archive is ~15-25 MB,
// geo data ~10-25 MB, a large subscription a few MB) and exist only to stop
// runaway responses.
namespace DownloadLimits {

// GitHub release-list JSON: dozens of releases with dozens of assets each.
constexpr qint64 kMetadataBytes = 8LL * 1024 * 1024;
constexpr qint64 kSubscriptionBytes = 16LL * 1024 * 1024;
constexpr qint64 kGeoResourceBytes = 64LL * 1024 * 1024;
// Core archives and the app update package.
constexpr qint64 kPackageBytes = 256LL * 1024 * 1024;

} // namespace DownloadLimits
