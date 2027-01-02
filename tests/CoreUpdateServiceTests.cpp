#include <QtTest>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPair>
#include <QTemporaryDir>

#include <algorithm>
#include <atomic>
#include <thread>

#include "common/DownloadIntegrity.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/CoreCatalog.h"
#include "services/CoreUpdatePackageDownload.h"
#include "runtime/core/ICoreBackend.h"
#include "services/CoreUpdateInstallFiles.h"
#include "services/CoreUpdateOperations.h"
#include "services/CoreUpdatePackageInstallation.h"
#include "services/CoreUpdateReleaseMetadata.h"
#include "services/CoreUpdateService.h"
#include "services/CoreUpdateVersion.h"

namespace {

// The four platforms the release-asset rules have to answer for. Spelled out here rather than
// derived from the host, because these tests exist precisely to cover the platforms the host is not:
// no CI job runs this suite on macOS, so a macOS naming rule can only ever be verified by asking for
// it explicitly.
CoreAssetPlatform windowsX64Platform()
{
    return CoreAssetPlatform{CoreAssetPlatform::Os::Windows, /*appleSilicon=*/false, /*sixtyFourBit=*/true};
}

CoreAssetPlatform windowsX86Platform()
{
    return CoreAssetPlatform{CoreAssetPlatform::Os::Windows, /*appleSilicon=*/false, /*sixtyFourBit=*/false};
}

CoreAssetPlatform macosArm64Platform()
{
    return CoreAssetPlatform{CoreAssetPlatform::Os::MacOS, /*appleSilicon=*/true, /*sixtyFourBit=*/true};
}

CoreAssetPlatform macosIntelPlatform()
{
    return CoreAssetPlatform{CoreAssetPlatform::Os::MacOS, /*appleSilicon=*/false, /*sixtyFourBit=*/true};
}

// Every asset a real release publishes for the platforms this app ships on, so the selection under
// test is the one a live release payload would produce rather than a list of one.
QList<CoreUpdateReleaseMetadata::GitHubReleaseAsset> releaseAssetsFor(CoreType coreType)
{
    QStringList names;
    switch (coreType) {
    case CoreType::Xray:
        names = QStringList{
            QStringLiteral("Xray-windows-64.zip"),
            QStringLiteral("Xray-windows-32.zip"),
            QStringLiteral("Xray-windows-arm64-v8a.zip"),
            QStringLiteral("Xray-macos-64.zip"),
            QStringLiteral("Xray-macos-64.zip.dgst"),
            QStringLiteral("Xray-macos-arm64-v8a.zip"),
        };
        break;
    case CoreType::SingBox:
        names = QStringList{
            QStringLiteral("sing-box-1.14.2-windows-amd64.zip"),
            QStringLiteral("sing-box-1.14.2-windows-386.zip"),
            QStringLiteral("sing-box-1.14.2-windows-arm64.zip"),
            QStringLiteral("sing-box-1.14.2-windows-amd64-legacy-windows-7.zip"),
            QStringLiteral("sing-box-1.14.2-darwin-amd64.tar.gz"),
            QStringLiteral("sing-box-1.14.2-darwin-amd64-legacy-macos-10.13.tar.gz"),
            QStringLiteral("sing-box-1.14.2-darwin-arm64.tar.gz"),
        };
        break;
    case CoreType::Mihomo:
        names = QStringList{
            QStringLiteral("mihomo-windows-amd64-v1-v1.19.25.zip"),
            QStringLiteral("mihomo-windows-amd64-compatible-v1.19.25.zip"),
            QStringLiteral("mihomo-windows-386-v1.19.25.zip"),
            QStringLiteral("mihomo-windows-arm64-v1.19.25.zip"),
            QStringLiteral("mihomo-darwin-amd64-v1.19.25.gz"),
            QStringLiteral("mihomo-darwin-amd64-v1-go122-v1.19.25.gz"),
            QStringLiteral("mihomo-darwin-amd64-compatible-v1.19.25.gz"),
            QStringLiteral("mihomo-darwin-arm64-v1.19.25.gz"),
        };
        break;
    default:
        break;
    }

    QList<CoreUpdateReleaseMetadata::GitHubReleaseAsset> assets;
    assets.reserve(names.size());
    for (const QString& name : names) {
        assets.append(CoreUpdateReleaseMetadata::GitHubReleaseAsset{
            name,
            QUrl(QStringLiteral("https://example.invalid/") + name)});
    }
    return assets;
}

// A GitHub releases payload carrying every asset a real release publishes, so a case that needs the
// update to get as far as downloading an asset does not also depend on which platform the suite runs
// on. The single-asset payload this replaces named the Windows zip, which scored only on macOS while
// the platform detection was broken; once detection was fixed the case failed there with no asset
// selected, which is the update stopping before the download it exists to interrupt.
QByteArray releasePayloadFor(CoreType coreType, const QString& tagName)
{
    QJsonArray assets;
    for (const CoreUpdateReleaseMetadata::GitHubReleaseAsset& asset : releaseAssetsFor(coreType)) {
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), asset.name);
        entry.insert(QStringLiteral("browser_download_url"), asset.downloadUrl.toString());
        assets.append(entry);
    }

    QJsonObject release;
    release.insert(QStringLiteral("tag_name"), tagName);
    release.insert(QStringLiteral("prerelease"), false);
    release.insert(QStringLiteral("assets"), assets);

    QJsonArray releases;
    releases.append(release);
    return QJsonDocument(releases).toJson(QJsonDocument::Compact);
}

// Like releasePayloadFor, but every asset carries the same `digest`, so a case can say what
// the update should do when the downloaded bytes do or do not hash to it.
QByteArray releasePayloadWithDigestFor(CoreType coreType, const QString& tagName, const QString& digest)
{
    QJsonArray assets;
    for (const CoreUpdateReleaseMetadata::GitHubReleaseAsset& asset : releaseAssetsFor(coreType)) {
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), asset.name);
        entry.insert(QStringLiteral("browser_download_url"), asset.downloadUrl.toString());
        entry.insert(QStringLiteral("digest"), digest);
        assets.append(entry);
    }

    QJsonObject release;
    release.insert(QStringLiteral("tag_name"), tagName);
    release.insert(QStringLiteral("prerelease"), false);
    release.insert(QStringLiteral("assets"), assets);

    QJsonArray releases;
    releases.append(release);
    return QJsonDocument(releases).toJson(QJsonDocument::Compact);
}

} // namespace

class CoreUpdateServiceTests : public QObject {
    Q_OBJECT

private slots:
    void backendMetadataMatchesCatalog();
    void currentAssetPlatformMatchesTheBuildHost();
    void versionComparisonNormalizesTagsAndComparesNumericParts();
    void versionComparisonOrdersPrereleasesAgainstTheirRelease();
    void updateReturnsPromptlyWhenCancellationRequestedDuringDownload();
    void updateFallsBackToBuiltInSingBoxVersionWhenReleaseApiUnavailableAndNoCoreInstalled();
    void updateUsesBuiltInXrayBootstrapVersionWhenNoCoreInstalled();
    void updateInstallsPackageWhenApiDigestMatches();
    void updateInstallsPackageWhenMetadataComesFromAMirror();
    void updateRefusesPackageOnChecksumMismatch();
    void updateRefusesPackageOnMirrorMismatch();
    void updateRefusesPackageWhenReleaseHasNoChecksum();
    void updateGzipInstallUsesInjectedExtractorAndRespectsCancellation();
    void gzipInstallPreservesExistingFileOnFailure();
    void tarGzInstallExtractsIntoTheTargetDirectory();
    void copyExtractedFilesRollsBackEarlierFilesOnWriteFailure();
    void copyExtractedFilesAbortsBeforeOverwritingWhenBackupFails();
    void assetNamesFollowTheTargetPlatform();
    void extractionCommandsFollowTheTargetPlatform();
    void helperProcessReportsAFailedLaunch();
    void packageDownloadRejectsBytesThatFailDigestVerification();
};

void CoreUpdateServiceTests::backendMetadataMatchesCatalog()
{
    for (const CoreType coreType : catalogCoreTypes()) {
        const ICoreBackend* backend = coreBackend(coreType);
        QVERIFY2(backend != nullptr, qPrintable(QStringLiteral("Missing backend for %1").arg(coreTypeDisplayName(coreType))));
        QCOMPARE(backend->displayName(), catalogCoreDisplayName(coreType));
        QCOMPARE(backend->executableNames(), catalogCoreExecutableNames(coreType));
    }
}

void CoreUpdateServiceTests::currentAssetPlatformMatchesTheBuildHost()
{
    // The one case here that covers detection itself rather than a fixture. Every other test passes a
    // platform in, which is what makes the naming rules verifiable from any host -- and is also why a
    // detection that reports the wrong operating system used to break nothing visible. That is the bug
    // this guards: the function's translation unit pulled in no Qt header, so Q_OS_WIN and Q_OS_MACOS
    // were both undefined, os stayed Os::Other, and Other falls through to the Windows branch of every
    // backend. Windows hid the mistake by accident; macOS downloaded and installed the Windows core.
    //
    // Comparing against *this* file's compile-time facts is what gives the case teeth: the expectation
    // does not come from the function under test, and the two live in different translation units.
    const CoreAssetPlatform platform = currentAssetPlatform();

#if defined(Q_OS_WIN)
    QVERIFY2(platform.isWindows(), "A Windows build has to resolve Windows release assets");
    QVERIFY(!platform.isMacOS());
#elif defined(Q_OS_MACOS)
    QVERIFY2(platform.isMacOS(), "A macOS build has to resolve macOS release assets");
    QVERIFY(!platform.isWindows());
    // The slice the process runs as decides the architecture, so appleSilicon is deliberately not
    // asserted here -- an Intel build under Rosetta is a legitimate x86_64 process on ARM hardware.
    QVERIFY(platform.sixtyFourBit);
#else
    QSKIP("This host publishes no release assets, so detection has nothing to agree with");
#endif
}

void CoreUpdateServiceTests::versionComparisonNormalizesTagsAndComparesNumericParts()
{
    QCOMPARE(CoreUpdateVersion::normalizeTag(QStringLiteral("Version 1.2.3")), QStringLiteral("v1.2.3"));
    QCOMPARE(CoreUpdateVersion::normalizeTag(QStringLiteral("  V2.0.0  ")), QStringLiteral("v2.0.0"));

    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v1.10.0"), QStringLiteral("v1.9.9")));
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.0.0"), QStringLiteral("v1.99.99")));
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("V2.0.0"), QStringLiteral("version 1.99.99")));
    QVERIFY(!CoreUpdateVersion::isNewerThan(QStringLiteral("v1.2.0"), QStringLiteral("v1.2")));
    QVERIFY(!CoreUpdateVersion::isNewerThan(QStringLiteral("v1.2.3-beta"), QStringLiteral("v1.2.3")));
}

// The tag suffix used to be discarded before comparing, which made every prerelease of a version
// compare equal to that version and to its sibling prereleases. That is what let an installed
// 2.5.0-beta1 sit on "up to date" while 2.5.0-beta2 and then 2.5.0 were published.
void CoreUpdateServiceTests::versionComparisonOrdersPrereleasesAgainstTheirRelease()
{
    QVERIFY(CoreUpdateVersion::isPrerelease(QStringLiteral("2.5.0-beta1")));
    QVERIFY(CoreUpdateVersion::isPrerelease(QStringLiteral("v2.5.0-beta.1")));
    QVERIFY(!CoreUpdateVersion::isPrerelease(QStringLiteral("v2.5.0")));
    QVERIFY(!CoreUpdateVersion::isPrerelease(QStringLiteral("2.5.0+build7")));

    // The release is newer than the prerelease it leads up to.
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0"), QStringLiteral("2.5.0-beta1")));
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0"), QStringLiteral("v2.5.0-beta2")));
    QVERIFY(!CoreUpdateVersion::isNewerThan(QStringLiteral("2.5.0-beta1"), QStringLiteral("v2.5.0")));

    // Sibling prereleases of the same triple are ordered by their identifiers.
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0-beta2"), QStringLiteral("2.5.0-beta1")));
    QVERIFY(!CoreUpdateVersion::isNewerThan(QStringLiteral("2.5.0-beta1"), QStringLiteral("v2.5.0-beta2")));
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0-beta10"), QStringLiteral("v2.5.0-beta2")));
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0-rc.1"), QStringLiteral("v2.5.0-beta.9")));
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0-beta.1"), QStringLiteral("v2.5.0-beta")));

    // A higher triple still wins regardless of the suffix, and build metadata is ignored.
    QVERIFY(CoreUpdateVersion::isNewerThan(QStringLiteral("v2.6.0-beta1"), QStringLiteral("v2.5.0")));
    QVERIFY(!CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0+build7"), QStringLiteral("v2.5.0")));
    QVERIFY(!CoreUpdateVersion::isNewerThan(QStringLiteral("v2.5.0"), QStringLiteral("v2.5.0+build7")));
}

void CoreUpdateServiceTests::updateReturnsPromptlyWhenCancellationRequestedDuringDownload()
{
    std::atomic_bool cancelled = false;
    int downloadAttempts = 0;
    // Every platform's asset, so the case reaches the download on whichever platform it runs on. The
    // Windows-only payload it used to carry scored no asset at all on macOS once detection was fixed.
    const QByteArray releasePayload = releasePayloadFor(CoreType::SingBox, QStringLiteral("v1.14.2"));

    CoreUpdateService service(
        [&](const QUrl& url, QByteArray* content) {
            ++downloadAttempts;
            if (url.host() == QStringLiteral("api.github.com")
                || url.path().contains(QStringLiteral("/repos/"))) {
                *content = releasePayload;
                return OperationResult::ok();
            }

            while (!cancelled.load()) {
                QTest::qSleep(10);
            }

            // Report it the way the real downloader does. Returning a plain failure instead made
            // this case depend on the download loop: the loop only reports cancellation when a
            // candidate returns it, so a plain failure would come back as an ordinary download
            // failure rather than the cancelled result this case asserts.
            return CoreUpdateOperations::cancelledResult();
        },
        [](const QString&, const QString&) {
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    QElapsedTimer timer;
    timer.start();

    std::thread cancellationThread([&cancelled]() {
        QTest::qSleep(50);
        cancelled.store(true);
    });

    CoreUpdateService::UpdateOptions options;
    options.cancelCheck = [&cancelled]() {
        return cancelled.load();
    };
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);
    cancellationThread.join();

    QVERIFY(!result.success);
    QVERIFY2(result.cancelled,
             qPrintable(QStringLiteral("message=%1 downloadAttempts=%2")
                            .arg(result.message)
                            .arg(downloadAttempts)));
    QVERIFY(timer.elapsed() < 1500);
    QVERIFY(downloadAttempts >= 2);
}

void CoreUpdateServiceTests::updateFallsBackToBuiltInSingBoxVersionWhenReleaseApiUnavailableAndNoCoreInstalled()
{
    const ICoreBackend* backend = coreBackend(CoreType::SingBox);
    QVERIFY(backend != nullptr);

    // The asset this run expects is the one the running platform's own policy names, so the case
    // says the same thing everywhere instead of only on the platform that publishes .exe files.
    const CoreUpdateReleaseMetadata::GitHubRelease builtIn =
        CoreUpdateReleaseMetadata::buildBuiltInFallbackRelease(*backend, currentAssetPlatform());
    QVERIFY(!builtIn.tagName.isEmpty());
    QCOMPARE(builtIn.assets.size(), 1);
    const QString builtInAssetUrl = builtIn.assets.constFirst().downloadUrl.toString(QUrl::FullyEncoded);

    QStringList requestedUrls;

    CoreUpdateService service(
        [&](const QUrl& url, QByteArray* content) {
            requestedUrls.append(url.toString(QUrl::FullyEncoded));
            if (url.toString().contains(QStringLiteral("api.github.com/repos/SagerNet/sing-box/releases"))) {
                return OperationResult::fail(QStringLiteral("GitHub API unavailable"));
            }
            if (url.toString(QUrl::FullyEncoded) == builtInAssetUrl) {
                *content = QByteArray("dummy-package");
                return OperationResult::ok();
            }
            return OperationResult::fail(QStringLiteral("Unexpected URL"));
        },
        [](const QString&, const QString&) {
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(requestedUrls.contains(QStringLiteral("https://api.github.com/repos/SagerNet/sing-box/releases?per_page=20")));
    QVERIFY(std::any_of(
        requestedUrls.cbegin(),
        requestedUrls.cend(),
        [&builtInAssetUrl](const QString& url) {
            return url == builtInAssetUrl;
        }));
    QVERIFY(result.message.contains(builtIn.tagName));
}

void CoreUpdateServiceTests::updateUsesBuiltInXrayBootstrapVersionWhenNoCoreInstalled()
{
    const ICoreBackend* backend = coreBackend(CoreType::Xray);
    QVERIFY(backend != nullptr);

    const CoreUpdateReleaseMetadata::GitHubRelease builtIn =
        CoreUpdateReleaseMetadata::buildBuiltInFallbackRelease(*backend, currentAssetPlatform());
    QVERIFY(!builtIn.tagName.isEmpty());
    QCOMPARE(builtIn.assets.size(), 1);
    const QString builtInAssetUrl = builtIn.assets.constFirst().downloadUrl.toString(QUrl::FullyEncoded);

    QStringList requestedUrls;

    CoreUpdateService service(
        [&](const QUrl& url, QByteArray* content) {
            requestedUrls.append(url.toString(QUrl::FullyEncoded));
            if (url.toString(QUrl::FullyEncoded) == builtInAssetUrl) {
                *content = QByteArray("dummy-package");
                return OperationResult::ok();
            }
            return OperationResult::fail(QStringLiteral("Unexpected URL"));
        },
        [](const QString&, const QString&) {
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::Xray,
        config,
        targetDirectory.path(),
        options);

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(std::any_of(
        requestedUrls.cbegin(),
        requestedUrls.cend(),
        [&builtInAssetUrl](const QString& url) {
            return url == builtInAssetUrl;
        }));
    QVERIFY(result.message.contains(builtIn.tagName));
    QVERIFY(!std::any_of(
        requestedUrls.cbegin(),
        requestedUrls.cend(),
        [](const QString& url) {
            return url.contains(QStringLiteral("/releases/latest/download/"));
        }));
}

void CoreUpdateServiceTests::updateInstallsPackageWhenApiDigestMatches()
{
    // SHA-256 of "dummy-package", the bytes the fake serves for the package URL.
    const QByteArray releasePayload = releasePayloadWithDigestFor(
        CoreType::SingBox,
        QStringLiteral("v1.14.2"),
        QStringLiteral("sha256:73f9efcc02e48d777d943d6098d728697b846ddf3a637b04f4b6b10d553eca36"));

    CoreUpdateService service(
        [&releasePayload](const QUrl& url, QByteArray* content) {
            if (url.host() == QStringLiteral("api.github.com")) {
                *content = releasePayload;
                return OperationResult::ok();
            }
            *content = QByteArray("dummy-package");
            return OperationResult::ok();
        },
        [](const QString&, const QString&) {
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("v1.14.2")));
}

void CoreUpdateServiceTests::updateInstallsPackageWhenMetadataComesFromAMirror()
{
    // SHA-256 of "dummy-package", the bytes the fake serves for the package URL -- but
    // the official channel is unreachable, so the metadata arrives through a mirror.
    // The official pass cannot use the mirror's digest; the degraded mirror pass verifies
    // it instead, and the result says so loudly rather than presenting a mirror-verified
    // core as if GitHub had vouched for it.
    const QByteArray releasePayload = releasePayloadWithDigestFor(
        CoreType::SingBox,
        QStringLiteral("v1.14.2"),
        QStringLiteral("sha256:73f9efcc02e48d777d943d6098d728697b846ddf3a637b04f4b6b10d553eca36"));

    CoreUpdateService service(
        [&releasePayload](const QUrl& url, QByteArray* content) {
            if (url.host() == QStringLiteral("api.github.com")) {
                return OperationResult::fail(QStringLiteral("network unreachable"));
            }
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releasePayload;
                return OperationResult::ok();
            }
            *content = QByteArray("dummy-package");
            return OperationResult::ok();
        },
        [](const QString&, const QString&) {
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(result.message.contains(QStringLiteral("v1.14.2")));
    QVERIFY(result.message.contains(QStringLiteral("mirror")));
    QVERIFY(result.message.contains(QStringLiteral("GitHub was unreachable")));
}

void CoreUpdateServiceTests::updateRefusesPackageOnChecksumMismatch()
{
    // SHA-256 of "something-else": the release claims a hash the downloaded bytes do not
    // have, so the package must be refused before the install step runs.
    const QByteArray releasePayload = releasePayloadWithDigestFor(
        CoreType::SingBox,
        QStringLiteral("v1.14.2"),
        QStringLiteral("sha256:3160fbd511a071c87828ece647a54c6aa5a1e1563b7a89d89875af7a63ad327a"));

    bool installAttempted = false;
    CoreUpdateService service(
        [&releasePayload](const QUrl& url, QByteArray* content) {
            if (url.host() == QStringLiteral("api.github.com")) {
                *content = releasePayload;
                return OperationResult::ok();
            }
            *content = QByteArray("dummy-package");
            return OperationResult::ok();
        },
        [&installAttempted](const QString&, const QString&) {
            installAttempted = true;
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("SHA-256")));
    QVERIFY(!installAttempted);
}

void CoreUpdateServiceTests::updateRefusesPackageOnMirrorMismatch()
{
    // The official channel is unreachable and the mirror's digest does not match the
    // bytes it served: the degraded pass fails closed like the official one.
    const QByteArray releasePayload = releasePayloadWithDigestFor(
        CoreType::SingBox,
        QStringLiteral("v1.14.2"),
        QStringLiteral("sha256:3160fbd511a071c87828ece647a54c6aa5a1e1563b7a89d89875af7a63ad327a"));

    bool installAttempted = false;
    CoreUpdateService service(
        [&releasePayload](const QUrl& url, QByteArray* content) {
            if (url.host() == QStringLiteral("api.github.com")) {
                return OperationResult::fail(QStringLiteral("network unreachable"));
            }
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releasePayload;
                return OperationResult::ok();
            }
            *content = QByteArray("dummy-package");
            return OperationResult::ok();
        },
        [&installAttempted](const QString&, const QString&) {
            installAttempted = true;
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("SHA-256")));
    QVERIFY(!installAttempted);
}

void CoreUpdateServiceTests::updateRefusesPackageWhenReleaseHasNoChecksum()
{
    // The payload names no digest and no checksum asset, and the fake serves package bytes
    // for every checksum URL too, so no hash can be established from any source: the update
    // is refused rather than installed unverified.
    const QByteArray releasePayload = releasePayloadFor(CoreType::SingBox, QStringLiteral("v1.14.2"));

    bool installAttempted = false;
    CoreUpdateService service(
        [&releasePayload](const QUrl& url, QByteArray* content) {
            if (url.host() == QStringLiteral("api.github.com")) {
                *content = releasePayload;
                return OperationResult::ok();
            }
            *content = QByteArray("dummy-package");
            return OperationResult::ok();
        },
        [&installAttempted](const QString&, const QString&) {
            installAttempted = true;
            return OperationResult::ok();
        });

    CoreUpdateConfig config;
    config.checkPreReleaseUpdate = false;
    config.ignoreGeoUpdateCore = true;

    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateService::UpdateOptions options;
    options.skipLocalVersionCheck = true;

    const OperationResult result = service.update(
        CoreType::SingBox,
        config,
        targetDirectory.path(),
        options);

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("cannot be verified")));
    QVERIFY(!installAttempted);
}

void CoreUpdateServiceTests::updateGzipInstallUsesInjectedExtractorAndRespectsCancellation()
{
    // The .gz install path must route through the injected ArchiveExtractor seam, just like .zip
    // does, instead of always shelling out to the platform's own tool.
    //
    // The mihomo gzip names carry the platform and microarchitecture rather than the executable
    // name, so the installed file name is a mapping and not a suffix strip; both platform spellings
    // are covered because the mapping has a branch for each.
    const QList<QPair<QString, QString>> assetNames{
        {QStringLiteral("mihomo-windows-amd64-v1-v1.19.25.gz"), QStringLiteral("mihomo.exe")},
        {QStringLiteral("mihomo-darwin-arm64-v1.19.25.gz"), QStringLiteral("mihomo")},
    };

    for (const QPair<QString, QString>& expected : assetNames) {
        bool extractorInvoked = false;
        QString extractorSourcePath;
        QString extractorTargetPath;

        CoreUpdateReleaseMetadata::GitHubReleaseAsset asset;
        asset.name = expected.first;

        QTemporaryDir targetDirectory;
        QVERIFY(targetDirectory.isValid());

        const CoreUpdateService::ArchiveExtractor extractor =
            [&](const QString& sourcePath, const QString& targetPath) {
                extractorInvoked = true;
                extractorSourcePath = sourcePath;
                extractorTargetPath = targetPath;
                return OperationResult::ok();
            };

        const OperationResult result = CoreUpdatePackageInstallation::installPackage(
            targetDirectory.path(),
            asset,
            QByteArray("dummy-gzip-bytes"),
            /*ignoreGeoUpdateCore=*/true,
            extractor,
            /*cancelCheck=*/{},
            /*progressHandler=*/{});

        QVERIFY2(result.success, qPrintable(result.message));
        QVERIFY(extractorInvoked);
        QVERIFY(extractorSourcePath.endsWith(asset.name));
        QVERIFY2(
            extractorTargetPath.endsWith(expected.second),
            qPrintable(extractorTargetPath));

        // A cancellation reported by the gzip extraction must propagate as cancelled rather than
        // being flattened into a generic install failure.
        const CoreUpdateService::ArchiveExtractor cancellingExtractor =
            [](const QString&, const QString&) {
                return OperationResult::cancel(QStringLiteral("Gzip extraction was canceled."));
            };

        const OperationResult cancelledResult = CoreUpdatePackageInstallation::installPackage(
            targetDirectory.path(),
            asset,
            QByteArray("dummy-gzip-bytes"),
            /*ignoreGeoUpdateCore=*/true,
            cancellingExtractor,
            /*cancelCheck=*/{},
            /*progressHandler=*/{});

        QVERIFY(!cancelledResult.success);
        QVERIFY(cancelledResult.cancelled);
    }
}

void CoreUpdateServiceTests::gzipInstallPreservesExistingFileOnFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString archivePath = directory.filePath(QStringLiteral("core.gz"));
    const QString targetPath = directory.filePath(QStringLiteral("core"));
    QFile archive(archivePath);
    QVERIFY(archive.open(QIODevice::WriteOnly));
    QCOMPARE(archive.write(QByteArray("not-gzip")), qint64(8));
    archive.close();
    QFile target(targetPath);
    QVERIFY(target.open(QIODevice::WriteOnly));
    QCOMPARE(target.write("old-core"), qint64(8));
    target.close();

    const OperationResult failed = CoreUpdateOperations::decompressGzip(archivePath, targetPath, {});
    QVERIFY(!failed.success);
    QVERIFY(target.open(QIODevice::ReadOnly));
    QCOMPARE(target.readAll(), QByteArray("old-core"));
    target.close();

    QVERIFY(archive.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const QByteArray compressed = QByteArray::fromBase64("H4sIAAAAAAAC/8tLLddNzi9KBQA9gnIcCAAAAA==");
    QCOMPARE(archive.write(compressed), qint64(compressed.size()));
    archive.close();
    const OperationResult succeeded = CoreUpdateOperations::decompressGzip(archivePath, targetPath, {});
    QVERIFY2(succeeded.success, qPrintable(succeeded.message));
    QVERIFY(target.open(QIODevice::ReadOnly));
    QCOMPARE(target.readAll(), QByteArray("new-core"));
}

void CoreUpdateServiceTests::tarGzInstallExtractsIntoTheTargetDirectory()
{
    // sing-box publishes .tar.gz on macOS, and ".tar.gz" ends with ".gz" -- so the tarball branch
    // has to be reached before the bare-gzip one, or the archive is decompressed into a single file
    // named after itself instead of being unpacked.
    QTemporaryDir targetDirectory;
    QVERIFY(targetDirectory.isValid());

    CoreUpdateReleaseMetadata::GitHubReleaseAsset asset;
    asset.name = QStringLiteral("sing-box-1.14.2-darwin-arm64.tar.gz");

    bool extractorInvoked = false;
    const CoreUpdateService::ArchiveExtractor extractor =
        [&](const QString&, const QString& extractionDirectory) {
            extractorInvoked = true;

            // What tar -xzf produces for this release: one top-level directory holding the core.
            const QString nested = QDir(extractionDirectory).filePath(QStringLiteral("sing-box-1.14.2-darwin-arm64"));
            if (!QDir().mkpath(nested)) {
                return OperationResult::fail(QStringLiteral("could not stage the archive contents"));
            }

            QFile staged(QDir(nested).filePath(QStringLiteral("sing-box")));
            if (!staged.open(QIODevice::WriteOnly)) {
                return OperationResult::fail(QStringLiteral("could not stage the core"));
            }
            staged.write(QByteArray("dummy-core"));
            staged.close();
            QFile::setPermissions(
                staged.fileName(),
                QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            return OperationResult::ok();
        };

    const OperationResult result = CoreUpdatePackageInstallation::installPackage(
        targetDirectory.path(),
        asset,
        QByteArray("dummy-tar-gz-bytes"),
        /*ignoreGeoUpdateCore=*/true,
        extractor,
        /*cancelCheck=*/{},
        /*progressHandler=*/{});

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(extractorInvoked);

    // The archive's single top-level directory is flattened away.
    const QString installedCore = QDir(targetDirectory.path()).filePath(QStringLiteral("sing-box"));
    QVERIFY2(QFileInfo::exists(installedCore), qPrintable(installedCore));

#if !defined(Q_OS_WIN)
    // And the executable bit survives the copy. Without it macOS refuses to start the core at all,
    // which is the whole reason the copy preserves it. Windows has no such bit to preserve, so
    // there is nothing to assert there.
    QVERIFY(QFile(installedCore).permissions().testFlag(QFileDevice::ExeOwner));
#endif
}

namespace {

bool writeTestFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

QByteArray readTestFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

void CoreUpdateServiceTests::copyExtractedFilesRollsBackEarlierFilesOnWriteFailure()
{
    // A package is several files and each write is atomic on its own, so
    // without a rollback a failure part-way left a mixed install: some files
    // new, the rest old. Entries install in relative-path order, so aaa.txt
    // (overwritten) and bbb.txt (new) land before zzz/inner.txt fails --
    // its target parent is a regular file, so the directory cannot be made.
    QTemporaryDir extractionDirectory;
    QTemporaryDir targetDirectory;
    QVERIFY(extractionDirectory.isValid());
    QVERIFY(targetDirectory.isValid());
    QVERIFY(writeTestFile(extractionDirectory.filePath(QStringLiteral("aaa.txt")), "new-aaa"));
    QVERIFY(writeTestFile(extractionDirectory.filePath(QStringLiteral("bbb.txt")), "new-bbb"));
    QVERIFY(QDir().mkpath(extractionDirectory.filePath(QStringLiteral("zzz"))));
    QVERIFY(writeTestFile(
        QDir(extractionDirectory.path()).filePath(QStringLiteral("zzz/inner.txt")), "new-inner"));

    QVERIFY(writeTestFile(targetDirectory.filePath(QStringLiteral("aaa.txt")), "old-aaa"));
    QVERIFY(writeTestFile(targetDirectory.filePath(QStringLiteral("zzz")), "not-a-directory"));

    const OperationResult result = CoreUpdateInstallFiles::copyExtractedFiles(
        extractionDirectory.path(), targetDirectory.path(), /*ignoreGeoFiles=*/false);

    QVERIFY(!result.success);
    // The overwritten file is back to its previous bytes, the newly created
    // one is gone, and the file that blocked the install is untouched.
    QCOMPARE(readTestFile(targetDirectory.filePath(QStringLiteral("aaa.txt"))), QByteArray("old-aaa"));
    QVERIFY(!QFileInfo::exists(targetDirectory.filePath(QStringLiteral("bbb.txt"))));
    QCOMPARE(readTestFile(targetDirectory.filePath(QStringLiteral("zzz"))), QByteArray("not-a-directory"));
}

void CoreUpdateServiceTests::copyExtractedFilesAbortsBeforeOverwritingWhenBackupFails()
{
    // The rollback is only as good as its backups: if a target that would be
    // overwritten cannot be backed up (here it is a directory), the install
    // aborts before writing anything rather than proceeding without a way
    // back.
    QTemporaryDir extractionDirectory;
    QTemporaryDir targetDirectory;
    QVERIFY(extractionDirectory.isValid());
    QVERIFY(targetDirectory.isValid());
    QVERIFY(writeTestFile(extractionDirectory.filePath(QStringLiteral("aaa.txt")), "new-aaa"));
    QVERIFY(writeTestFile(extractionDirectory.filePath(QStringLiteral("bbb.txt")), "new-bbb"));

    QVERIFY(writeTestFile(targetDirectory.filePath(QStringLiteral("aaa.txt")), "old-aaa"));
    QVERIFY(QDir().mkpath(targetDirectory.filePath(QStringLiteral("bbb.txt"))));

    const OperationResult result = CoreUpdateInstallFiles::copyExtractedFiles(
        extractionDirectory.path(), targetDirectory.path(), /*ignoreGeoFiles=*/false);

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("back up")));
    QCOMPARE(readTestFile(targetDirectory.filePath(QStringLiteral("aaa.txt"))), QByteArray("old-aaa"));
}

void CoreUpdateServiceTests::assetNamesFollowTheTargetPlatform()
{
    // The asset naming rules are the one part of the update path a test cannot reach by running on
    // the machine under test -- no CI job runs this suite on macOS -- so every platform the app
    // ships on is asked for explicitly, from whichever host is running.
    struct Case {
        CoreType coreType;
        CoreAssetPlatform platform;
        QString expectedAssetName;
    };

    const QList<Case> cases{
        {CoreType::Xray, windowsX64Platform(), QStringLiteral("Xray-windows-64.zip")},
        {CoreType::Xray, windowsX86Platform(), QStringLiteral("Xray-windows-32.zip")},
        {CoreType::Xray, macosArm64Platform(), QStringLiteral("Xray-macos-arm64-v8a.zip")},
        {CoreType::Xray, macosIntelPlatform(), QStringLiteral("Xray-macos-64.zip")},

        {CoreType::SingBox, windowsX64Platform(), QStringLiteral("sing-box-1.14.2-windows-amd64.zip")},
        {CoreType::SingBox, windowsX86Platform(), QStringLiteral("sing-box-1.14.2-windows-386.zip")},
        {CoreType::SingBox, macosArm64Platform(), QStringLiteral("sing-box-1.14.2-darwin-arm64.tar.gz")},
        {CoreType::SingBox, macosIntelPlatform(), QStringLiteral("sing-box-1.14.2-darwin-amd64.tar.gz")},

        {CoreType::Mihomo, windowsX64Platform(), QStringLiteral("mihomo-windows-amd64-v1-v1.19.25.zip")},
        {CoreType::Mihomo, windowsX86Platform(), QStringLiteral("mihomo-windows-386-v1.19.25.zip")},
        {CoreType::Mihomo, macosArm64Platform(), QStringLiteral("mihomo-darwin-arm64-v1.19.25.gz")},
        {CoreType::Mihomo, macosIntelPlatform(), QStringLiteral("mihomo-darwin-amd64-v1.19.25.gz")},
    };

    for (const Case& testCase : cases) {
        const ICoreBackend* backend = coreBackend(testCase.coreType);
        QVERIFY2(backend != nullptr, qPrintable(catalogCoreDisplayName(testCase.coreType)));

        const CoreUpdateAssetPolicy policy = backend->updateAssetPolicy(testCase.platform);
        const QString policyAssetName = testCase.platform.sixtyFourBit
            ? policy.builtInFallbackAssetName64
            : policy.builtInFallbackAssetName32;
        QCOMPARE(policyAssetName, testCase.expectedAssetName);

        // The bootstrap release the policy builds has to point at that same asset, since the URL it
        // carries is what the download then uses when GitHub's release lookup is unavailable.
        const CoreUpdateReleaseMetadata::GitHubRelease fallback =
            CoreUpdateReleaseMetadata::buildBuiltInFallbackRelease(*backend, testCase.platform);
        QCOMPARE(fallback.assets.size(), 1);
        QCOMPARE(fallback.assets.constFirst().name, testCase.expectedAssetName);
        QVERIFY(fallback.assets.constFirst().downloadUrl.toString().endsWith(testCase.expectedAssetName));

        // And the scoring has to pick it out of a list that also holds every other platform's
        // asset, which is the decision a real release payload drives.
        const QList<CoreUpdateReleaseMetadata::GitHubReleaseAsset> assets = releaseAssetsFor(testCase.coreType);
        const CoreUpdateReleaseMetadata::GitHubReleaseAsset* selected =
            CoreUpdateReleaseMetadata::selectBestReleaseAsset(*backend, assets, testCase.platform);
        QVERIFY2(selected != nullptr, qPrintable(testCase.expectedAssetName));
        QCOMPARE(selected->name, testCase.expectedAssetName);
    }

    // The scoring has to reject a release that carries only the other platforms' assets rather than
    // silently falling back to one of them.
    for (const CoreType coreType : {CoreType::Xray, CoreType::SingBox, CoreType::Mihomo}) {
        const ICoreBackend* backend = coreBackend(coreType);
        QVERIFY(backend != nullptr);

        QList<CoreUpdateReleaseMetadata::GitHubReleaseAsset> windowsOnly;
        QList<CoreUpdateReleaseMetadata::GitHubReleaseAsset> macosOnly;
        for (const CoreUpdateReleaseMetadata::GitHubReleaseAsset& asset : releaseAssetsFor(coreType)) {
            const QString normalized = asset.name.toLower();
            if (normalized.contains(QStringLiteral("windows"))) {
                windowsOnly.append(asset);
            } else if (normalized.contains(QStringLiteral("macos")) || normalized.contains(QStringLiteral("darwin"))) {
                macosOnly.append(asset);
            }
        }

        QVERIFY(!windowsOnly.isEmpty());
        QVERIFY(!macosOnly.isEmpty());
        QVERIFY(CoreUpdateReleaseMetadata::selectBestReleaseAsset(*backend, windowsOnly, macosArm64Platform()) == nullptr);
        QVERIFY(CoreUpdateReleaseMetadata::selectBestReleaseAsset(*backend, macosOnly, windowsX64Platform()) == nullptr);
    }
}

void CoreUpdateServiceTests::extractionCommandsFollowTheTargetPlatform()
{
    // The commands are data so that the ones a platform other than the running one would use can be
    // asserted here. That is the only coverage the macOS extraction path can get while the suite
    // runs on Windows.
    const QString archivePath = QStringLiteral("/tmp/pkg.zip");
    const QString directory = QStringLiteral("/tmp/out");

    const CoreUpdateOperations::HelperCommand windowsZip =
        CoreUpdateOperations::archiveExtractionCommand(windowsX64Platform(), archivePath, directory);
    QCOMPARE(windowsZip.program, QStringLiteral("powershell"));
    QVERIFY(windowsZip.arguments.contains(QStringLiteral("-Command")));
    QVERIFY(windowsZip.standardOutputFile.isEmpty());

    // ditto rather than unzip: it is the one that restores the permission bits inside the tree, and
    // the core's executable bit is exactly what the extraction has to preserve.
    const CoreUpdateOperations::HelperCommand macosZip =
        CoreUpdateOperations::archiveExtractionCommand(macosArm64Platform(), archivePath, directory);
    QCOMPARE(macosZip.program, QStringLiteral("/usr/bin/ditto"));
    QCOMPARE(
        macosZip.arguments,
        QStringList({QStringLiteral("-x"), QStringLiteral("-k"), archivePath, directory}));
    QVERIFY(macosZip.standardOutputFile.isEmpty());

    const QString tarPath = QStringLiteral("/tmp/pkg.tar.gz");
    const CoreUpdateOperations::HelperCommand macosTar =
        CoreUpdateOperations::tarGzExtractionCommand(macosArm64Platform(), tarPath, directory);
    QCOMPARE(macosTar.program, QStringLiteral("/usr/bin/tar"));
    QCOMPARE(
        macosTar.arguments,
        QStringList({QStringLiteral("-xzf"), tarPath, QStringLiteral("-C"), directory}));

    // The gzip payload is the core itself, so stdout has to be redirected into a file rather than
    // left to land in the parent's own stream.
    const QString gzipPath = QStringLiteral("/tmp/core.gz");
    const QString outputPath = QStringLiteral("/tmp/core");
    const CoreUpdateOperations::HelperCommand macosGzip =
        CoreUpdateOperations::gzipDecompressionCommand(macosArm64Platform(), gzipPath, outputPath);
    QCOMPARE(macosGzip.program, QStringLiteral("/usr/bin/gzip"));
    QCOMPARE(macosGzip.arguments, QStringList({QStringLiteral("-dc"), gzipPath}));
    QCOMPARE(macosGzip.standardOutputFile, outputPath);

    // The Windows form writes its own output file, so the staging path is embedded in the command
    // and there is nothing to redirect.
    const CoreUpdateOperations::HelperCommand windowsGzip =
        CoreUpdateOperations::gzipDecompressionCommand(windowsX64Platform(), gzipPath, outputPath);
    QCOMPARE(windowsGzip.program, QStringLiteral("powershell"));
    QVERIFY(windowsGzip.standardOutputFile.isEmpty());

    // The fixtures above pin what each platform would run; this pins what the running platform
    // actually gets, which is the half a wrong answer from currentAssetPlatform() breaks. When the
    // detection reported Other everywhere, Windows was handed /usr/bin/ditto for a .zip, so a core
    // update failed on the very platform the suite runs on -- which is how that bug reached the
    // Windows beta as well as the macOS one.
    const CoreUpdateOperations::HelperCommand hostZip =
        CoreUpdateOperations::archiveExtractionCommand(currentAssetPlatform(), archivePath, directory);
#if defined(Q_OS_WIN)
    QCOMPARE(hostZip.program, QStringLiteral("powershell"));
#elif defined(Q_OS_MACOS)
    QCOMPARE(hostZip.program, QStringLiteral("/usr/bin/ditto"));
#else
    Q_UNUSED(hostZip);
#endif
}

void CoreUpdateServiceTests::helperProcessReportsAFailedLaunch()
{
    // The runner's launch-failure branch is what turns "the platform has no such tool" into a
    // message instead of a silent success, so it is worth pinning independently of the extraction
    // paths that use it.
    const CoreUpdateOperations::HelperProcessOutcome outcome = CoreUpdateOperations::runHelperProcess(
        CoreUpdateOperations::HelperCommand{QStringLiteral("songbird-no-such-helper-program"), {}, {}},
        5000,
        /*cancelCheck=*/{});

    QVERIFY(outcome.status == CoreUpdateOperations::HelperProcessOutcome::Status::StartFailed);
    QVERIFY(!outcome.errorText.isEmpty());
}

void CoreUpdateServiceTests::packageDownloadRejectsBytesThatFailDigestVerification()
{
    const QByteArray genuine = QByteArrayLiteral("genuine core archive");
    CoreUpdateReleaseMetadata::GitHubReleaseAsset asset;
    asset.name = QStringLiteral("core.zip");
    asset.downloadUrl = QUrl(QStringLiteral(
        "https://github.com/example/core/releases/download/v1.0.0/core.zip"));
    asset.sha256Digest = DownloadIntegrity::sha256Hex(genuine);
    asset.sizeBytes = genuine.size();

    int attempts = 0;
    const auto tamperedHandler = [&attempts](const QUrl&, QByteArray* content) {
        ++attempts;
        *content = QByteArrayLiteral("tampered core archive");
        return OperationResult::ok();
    };
    const CoreUpdatePackageDownload::PackageDownloadResult rejected =
        CoreUpdatePackageDownload::downloadPackage(
            QStringLiteral("Core"), asset, tamperedHandler, {}, {});
    QVERIFY(rejected.hasError);
    QVERIFY(rejected.error.message.contains(QStringLiteral("SHA-256")));
    QVERIFY(attempts > 1);

    const auto genuineHandler = [&genuine](const QUrl&, QByteArray* content) {
        *content = genuine;
        return OperationResult::ok();
    };
    const CoreUpdatePackageDownload::PackageDownloadResult accepted =
        CoreUpdatePackageDownload::downloadPackage(
            QStringLiteral("Core"), asset, genuineHandler, {}, {});
    QVERIFY(!accepted.hasError);
    QCOMPARE(accepted.packageBytes, genuine);
}

QTEST_MAIN(CoreUpdateServiceTests)

#include "CoreUpdateServiceTests.moc"
