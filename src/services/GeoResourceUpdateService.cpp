#include "services/GeoResourceUpdateService.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QSaveFile>

#include <utility>

#include "common/GitHubMirrorHelper.h"
#include "common/GitHubReleaseParsing.h"
#include "common/GitHubUrls.h"
#include "common/JsonFile.h"
#include "common/ReleaseChecksum.h"
#include "common/SingBoxPaths.h"
#include "services/GeoResourceDownload.h"

namespace {

QString normalizeGeoName(const QString& geoName)
{
    return geoName.trimmed().toLower();
}

QString normalizeRuleSetTag(const QString& tag)
{
    return tag.trimmed().toLower();
}

// A geo file name is joined onto the target directory (and, for the source
// name, onto a download URL), so it must be a plain file name: no directory
// part, in either separator spelling, and not a dot entry. The requirements
// come from core descriptors today, but the service is the place that turns
// the name into a path, so the check lives here rather than in each caller.
bool isPlainGeoFileName(const QString& fileName)
{
    return !fileName.isEmpty()
        && fileName != QStringLiteral(".")
        && fileName != QStringLiteral("..")
        && !fileName.contains(QChar('/'))
        && !fileName.contains(QChar('\\'));
}

} // namespace

GeoResourceUpdateService::GeoResourceUpdateService(
    QString targetDirectory,
    DownloadHandler downloadHandler,
    ProgressHandler progressHandler)
    : targetDirectory_(std::move(targetDirectory))
    , downloadHandler_(std::move(downloadHandler))
    , progressHandler_(std::move(progressHandler))
{
}

OperationResult GeoResourceUpdateService::update(const QString& geoName) const
{
    const QString normalizedGeoName = normalizeGeoName(geoName);
    if (normalizedGeoName != QStringLiteral("geosite") && normalizedGeoName != QStringLiteral("geoip")) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Unsupported geo resource: %1.")
                .arg(geoName.trimmed()));
    }

    if (targetDirectory_.trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo target directory is unavailable."));
    }

    if (!QDir().mkpath(targetDirectory_)) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Failed to create the geo target directory."));
    }

    const QString fileName = QStringLiteral("%1.dat").arg(normalizedGeoName);
    return downloadAndSave(
        buildDownloadUrl(normalizedGeoName),
        fileName,
        QDir(targetDirectory_).filePath(fileName),
        v2rayRulesDatRepositoryPath(),
        fileName);
}

QStringList GeoResourceUpdateService::installedSingBoxRuleSetTags(const QString& targetDirectory)
{
    if (targetDirectory.trimmed().isEmpty()) {
        return {};
    }
    const QDir directory(QDir(targetDirectory).filePath(SingBoxPaths::ruleSetDirectoryName()));
    if (!directory.exists()) {
        return {};
    }
    QStringList tags;
    const QStringList files = directory.entryList({QStringLiteral("*.srs")}, QDir::Files, QDir::Name);
    for (const QString& file : files) {
        const QString tag = QFileInfo(file).completeBaseName().trimmed().toLower();
        if (SingBoxPaths::isValidRuleSetTag(tag)) {
            tags.append(tag);
        }
    }
    return tags;
}

OperationResult GeoResourceUpdateService::updateSingBoxRuleSet(const QString& tag) const
{
    const QString normalizedTag = normalizeRuleSetTag(tag);
    // The tag becomes both the download URL's last segment and the saved
    // file's name under rule-set/. The prefix alone is not a check:
    // `geosite-../../x` carries it and still walks out of both.
    if (!SingBoxPaths::isValidRuleSetTag(normalizedTag)) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Unsupported sing-box rule-set: %1.")
                .arg(tag.trimmed()));
    }

    if (targetDirectory_.trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo target directory is unavailable."));
    }

    const QString fileName = QStringLiteral("%1.srs").arg(normalizedTag);
    return downloadAndSave(
        buildSingBoxRuleSetDownloadUrl(normalizedTag),
        fileName,
        QDir(targetDirectory_).filePath(QStringLiteral("%1/%2").arg(SingBoxPaths::ruleSetDirectoryName(), fileName)),
        normalizedTag.startsWith(QStringLiteral("geosite-"))
            ? singGeositeRepositoryPath()
            : singGeoipRepositoryPath(),
        fileName);
}

OperationResult GeoResourceUpdateService::updateCoreGeoFile(
    const CoreGeoFileRequirement& requirement) const
{
    const QString fileName = requirement.fileName.trimmed();
    if (fileName.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo file name is unavailable."));
    }

    if (requirement.sourceFileName.trimmed().isEmpty()
        || requirement.repositoryPath.trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "No download source for geo file %1.")
                .arg(fileName));
    }

    if (!isPlainGeoFileName(fileName)
        || !isPlainGeoFileName(requirement.sourceFileName.trimmed())) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Unsupported geo file name: %1.")
                .arg(fileName));
    }

    return downloadAndSave(
        githubLatestReleaseDownloadUrl(requirement.repositoryPath, requirement.sourceFileName),
        fileName,
        QDir(targetDirectory_).filePath(fileName),
        requirement.repositoryPath,
        requirement.sourceFileName);
}

GeoResourceUpdateService::ExpectedGeoDigest GeoResourceUpdateService::expectedDigestForGeoFile(
    const QString& repositoryPath,
    const QString& sourceFileName) const
{
    QByteArray payload;
    QUrl answeredFrom;
    // Quiet: the metadata fetch is a precondition for the download, not a download source the
    // user is choosing between. Official first: the digest is only an anchor when GitHub
    // itself reported it -- a mirror could report any digest for the file it serves.
    const OperationResult fetchResult = GeoResourceDownload::downloadBytes(
        githubReleasesApiUrl(repositoryPath, 5),
        QStringLiteral("release metadata"),
        &payload,
        downloadHandler_,
        {},
        /*officialFirst=*/true,
        &answeredFrom);
    if (!fetchResult.success || payload.isEmpty()) {
        return {};
    }

    const GitHubReleaseParsing::ParseResult parsed = GitHubReleaseParsing::parseGitHubReleaseList(payload);
    if (parsed.status != GitHubReleaseParsing::ParseStatus::Ok) {
        return {};
    }
    // Only stable releases count, so prereleases and drafts are skipped here
    // too -- a prerelease could name a different asset set.
    for (const GitHubReleaseParsing::Release& release : parsed.releases) {
        if (release.draft || release.prerelease || release.tagName.isEmpty()) {
            continue;
        }
        for (const GitHubReleaseParsing::ReleaseAsset& asset : release.assets) {
            if (asset.name == sourceFileName) {
                ExpectedGeoDigest digest;
                digest.hex = ReleaseChecksum::digestToHex(asset.digest);
                digest.fromOfficial = isGitHubOriginUrl(answeredFrom);
                digest.metadataFetched = true;
                digest.downloadUrl = asset.downloadUrl;
                return digest;
            }
        }
    }
    // The metadata arrived and parsed, but no listed stable release names this file:
    // upstream publishes no checksum for it (sing-geosite publishes no .srs assets,
    // only the .db databases and their checksum files). That is a fact about the
    // release, not a failed fetch, so callers may treat it as unverifiable-by-design
    // instead of refusing outright.
    ExpectedGeoDigest noChecksum;
    noChecksum.metadataFetched = true;
    return noChecksum;
}

OperationResult GeoResourceUpdateService::downloadAndSave(
    const QUrl& url,
    const QString& fileName,
    const QString& targetPath,
    const QString& repositoryPath,
    const QString& sourceFileName) const
{
    if (targetDirectory_.trimmed().isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Geo target directory is unavailable."));
    }

    if (!QDir().mkpath(targetDirectory_)) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Failed to create the geo target directory."));
    }

    // The expected checksum is fetched before the file. A release that names no checksum
    // for the file at all does not fail here: sing-geosite publishes no .srs assets, so
    // a rule-set can never be verified against the release, and refusing would leave a
    // fresh sing-box install with no rule-set and no way to start. That case downloads
    // first and warns loudly instead (see below). A metadata fetch that failed outright
    // still fails fast, exactly as before: an unreachable API says nothing about
    // whether a checksum exists, so it must not be read as "no checksum published".
    QString expectedDigest;
    bool digestFromOfficial = false;
    bool unverifiableByDesign = false;
    QUrl pinnedDownloadUrl;
    QString digestError;
    if (repositoryPath.trimmed().isEmpty()) {
        digestError = QCoreApplication::translate(
            "GeoResourceUpdateService", "No repository is known for geo file %1.").arg(fileName);
    } else {
        const ExpectedGeoDigest expected = expectedDigestForGeoFile(repositoryPath, sourceFileName);
        expectedDigest = expected.hex;
        digestFromOfficial = expected.fromOfficial;
        pinnedDownloadUrl = expected.downloadUrl;
        if (expectedDigest.isEmpty() && !expected.metadataFetched) {
            digestError = QCoreApplication::translate(
                "GeoResourceUpdateService",
                "No SHA-256 checksum is available for %1 in the latest %2 release.")
                .arg(sourceFileName)
                .arg(repositoryPath);
        } else if (expectedDigest.isEmpty()) {
            unverifiableByDesign = true;
        }
    }
    if (!digestError.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate(
                "GeoResourceUpdateService",
                "Geo file %1 cannot be verified: %2 The file was not saved.")
                .arg(fileName)
                .arg(digestError));
    }

    reportProgress(
        QCoreApplication::translate("GeoResourceUpdateService", "Downloading %1...")
            .arg(fileName));

    // Prefer the URL from the release metadata: it names the exact release
    // the checksum came from. The caller-built URL is only the fallback for
    // the unverifiable-by-design path, where no release asset exists (the
    // sing-box .srs rule-sets served from a raw branch).
    const QUrl downloadUrl = pinnedDownloadUrl.isValid() ? pinnedDownloadUrl : url;
    QByteArray content;
    const OperationResult downloadResult = GeoResourceDownload::downloadBytes(
        downloadUrl,
        fileName,
        &content,
        downloadHandler_,
        progressHandler_);
    if (!downloadResult.success) {
        return downloadResult;
    }

    if (content.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Downloaded %1 is empty.")
                .arg(fileName));
    }

    if (unverifiableByDesign) {
        // No checksum exists to check against, so there is nothing a mismatch could
        // mean: the file is saved unverified, and the warning says so loudly, mirroring
        // the core update's bootstrap case (CoreUpdateService). The download still came
        // over TLS, and the source it came from is named in the progress log; the
        // residual risk is a compromised source, which no local check can rule out
        // without metadata.
        reportProgress(
            QCoreApplication::translate("GeoResourceUpdateService", "Warning: no SHA-256 checksum is published for %1, so the downloaded file could not be verified. Saving it anyway because the release publishes no checksum for this file; keep it only if you trust the source it was downloaded from.")
                .arg(fileName));
    } else if (!ReleaseChecksum::matchesSha256(content, expectedDigest)) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "SHA-256 checksum mismatch for geo file %1: the downloaded file does not match the checksum published for %2 (expected %3, got %4). The file was not saved.")
                .arg(fileName)
                .arg(sourceFileName)
                .arg(expectedDigest)
                .arg(ReleaseChecksum::sha256Hex(content)));
    } else if (!digestFromOfficial) {
        // A digest that arrived through a mirror only proves the file agrees with the mirror,
        // not with GitHub: a geodata file the core trusts blindly is a routing decision made by
        // whoever served the bytes, so the install says so loudly instead of silently.
        reportProgress(
            QCoreApplication::translate("GeoResourceUpdateService", "Warning: GitHub was unreachable, so %1 was verified against a checksum from a download mirror only. A mirror can serve any bytes it chooses, so keep the file only if you trust the mirror that served it.")
                .arg(fileName));
    }

    reportProgress(
        QCoreApplication::translate("GeoResourceUpdateService", "Saving %1...")
            .arg(QDir::toNativeSeparators(targetPath)));
    const QFileInfo targetInfo(targetPath);
    if (!targetInfo.dir().exists() && !QDir().mkpath(targetInfo.dir().absolutePath())) {
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Failed to create the geo file directory."));
    }

    const JsonFile::WriteResult written = JsonFile::writeFileAtomically(targetPath, content);
    if (!written.ok) {
        const QString path = QDir::toNativeSeparators(targetPath);
        switch (written.stage) {
        case JsonFile::WriteFailureStage::Open:
            return OperationResult::fail(
                QCoreApplication::translate("GeoResourceUpdateService", "Failed to open %1 for writing.").arg(path));
        case JsonFile::WriteFailureStage::Write:
            return OperationResult::fail(
                QCoreApplication::translate("GeoResourceUpdateService", "Failed to write %1.").arg(path));
        case JsonFile::WriteFailureStage::Commit:
            return OperationResult::fail(
                QCoreApplication::translate("GeoResourceUpdateService", "Failed to save %1.").arg(path));
        case JsonFile::WriteFailureStage::None:
            break;
        }
        return OperationResult::fail(
            QCoreApplication::translate("GeoResourceUpdateService", "Failed to save %1.").arg(path));
    }

    QString updatedMessage =
        QCoreApplication::translate("GeoResourceUpdateService", "Updated %1.")
            .arg(QDir::toNativeSeparators(targetPath));
    if (unverifiableByDesign) {
        updatedMessage += QStringLiteral(" ") + QCoreApplication::translate(
            "GeoResourceUpdateService",
            "Warning: no SHA-256 checksum is published for this file, so it could not be verified.");
    } else if (!digestFromOfficial) {
        updatedMessage += QStringLiteral(" ") + QCoreApplication::translate(
            "GeoResourceUpdateService",
            "Warning: GitHub was unreachable, so this file was verified against a checksum from a download mirror only.");
    }

    return OperationResult::ok(updatedMessage);
}

void GeoResourceUpdateService::reportProgress(const QString& message) const
{
    if (progressHandler_ && !message.trimmed().isEmpty()) {
        progressHandler_(message);
    }
}

QUrl GeoResourceUpdateService::buildDownloadUrl(const QString& geoName)
{
    return githubLatestReleaseDownloadUrl(
        v2rayRulesDatRepositoryPath(),
        QStringLiteral("%1.dat").arg(normalizeGeoName(geoName)));
}

QUrl GeoResourceUpdateService::buildSingBoxRuleSetDownloadUrl(const QString& tag)
{
    const QString normalizedTag = normalizeRuleSetTag(tag);
    if (!SingBoxPaths::isValidRuleSetTag(normalizedTag)) {
        return {};
    }
    if (normalizedTag.startsWith(QStringLiteral("geosite-"))) {
        return singRuleSetDownloadUrl(singGeositeRepositoryPath(), normalizedTag);
    }
    if (normalizedTag.startsWith(QStringLiteral("geoip-"))) {
        return singRuleSetDownloadUrl(singGeoipRepositoryPath(), normalizedTag);
    }
    return {};
}
