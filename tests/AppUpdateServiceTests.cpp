#include <QtTest>

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>

#include "common/DownloadIntegrity.h"
#include "services/AppUpdateService.h"

namespace {

CoreAssetPlatform windowsPlatform()
{
    CoreAssetPlatform platform;
    platform.os = CoreAssetPlatform::Os::Windows;
    platform.sixtyFourBit = true;
    return platform;
}

CoreAssetPlatform macosPlatform()
{
    CoreAssetPlatform platform;
    platform.os = CoreAssetPlatform::Os::MacOS;
    platform.appleSilicon = true;
    platform.sixtyFourBit = true;
    return platform;
}

} // namespace

class AppUpdateServiceTests : public QObject {
    Q_OBJECT

private slots:
    void checkFindsNewerStableRelease();
    void checkSkipsPrereleaseWhenDisabled();
    void checkAllowsPrereleaseWhenEnabled();
    void checkReportsUpToDate();
    void checkFindsStableReleaseNewerThanTheInstalledPrerelease();
    void checkFindsNextPrereleaseForTheInstalledPrerelease();
    void assetSelectionFollowsTheTargetPlatform();
    void checkCarriesAssetDigestAndSize();
    void downloadRejectsPackageThatFailsDigestVerification();
    void downloadAcceptsPackageThatMatchesDigest();
};

void AppUpdateServiceTests::checkFindsNewerStableRelease()
{
    QString requestedUrl;
    AppUpdateService service([&requestedUrl](const QUrl& url, QByteArray* content) {
        requestedUrl = url.toString(QUrl::FullyEncoded);
        *content = R"([{"tag_name":"v1.2.0","name":"SongBird 1.2.0","html_url":"https://github.com/o3ku/songbird/releases/tag/v1.2.0","draft":false,"prerelease":false}])";
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    const OperationResult op =
        service.checkForUpdate(QStringLiteral("1.1.0"), false, windowsPlatform(), &result);

    QVERIFY(op.success);
    QVERIFY(result.updateAvailable);
    QCOMPARE(result.currentVersion, QStringLiteral("1.1.0"));
    QCOMPARE(result.latestVersion, QStringLiteral("v1.2.0"));
    QCOMPARE(result.releaseName, QStringLiteral("SongBird 1.2.0"));
    QCOMPARE(result.releaseUrl.toString(), QStringLiteral("https://github.com/o3ku/songbird/releases/tag/v1.2.0"));
    QVERIFY(requestedUrl.contains(QStringLiteral("api.github.com/repos/o3ku/SongBird/releases")));
}

void AppUpdateServiceTests::checkSkipsPrereleaseWhenDisabled()
{
    AppUpdateService service([](const QUrl&, QByteArray* content) {
        *content =
            R"([)"
            R"({"tag_name":"v2.0.0-beta.1","draft":false,"prerelease":true},)"
            R"({"tag_name":"v1.9.0","draft":false,"prerelease":false})"
            R"(])";
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    const OperationResult op =
        service.checkForUpdate(QStringLiteral("1.8.0"), false, windowsPlatform(), &result);

    QVERIFY(op.success);
    QVERIFY(result.updateAvailable);
    QCOMPARE(result.latestVersion, QStringLiteral("v1.9.0"));
}

void AppUpdateServiceTests::checkAllowsPrereleaseWhenEnabled()
{
    AppUpdateService service([](const QUrl&, QByteArray* content) {
        *content =
            R"([)"
            R"({"tag_name":"v2.0.0-beta.1","draft":false,"prerelease":true},)"
            R"({"tag_name":"v1.9.0","draft":false,"prerelease":false})"
            R"(])";
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    const OperationResult op =
        service.checkForUpdate(QStringLiteral("1.8.0"), true, windowsPlatform(), &result);

    QVERIFY(op.success);
    QVERIFY(result.updateAvailable);
    QCOMPARE(result.latestVersion, QStringLiteral("v2.0.0-beta.1"));
}

void AppUpdateServiceTests::checkReportsUpToDate()
{
    AppUpdateService service([](const QUrl&, QByteArray* content) {
        *content = R"([{"tag_name":"v1.2.0","draft":false,"prerelease":false}])";
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    const OperationResult op =
        service.checkForUpdate(QStringLiteral("1.2.0"), false, windowsPlatform(), &result);

    QVERIFY(op.success);
    QVERIFY(!result.updateAvailable);
    QCOMPARE(result.latestVersion, QStringLiteral("v1.2.0"));
    QVERIFY(op.message.contains(QStringLiteral("up to date")));
}

// A beta has to be able to see the release it exists to test. Comparing the tags while ignoring
// the prerelease suffix made `2.5.0` look equal to `2.5.0-beta1`, so every beta user would have
// been told "up to date" on the day 2.5.0 shipped.
void AppUpdateServiceTests::checkFindsStableReleaseNewerThanTheInstalledPrerelease()
{
    AppUpdateService service([](const QUrl&, QByteArray* content) {
        *content =
            R"([)"
            R"({"tag_name":"v2.5.0","draft":false,"prerelease":false},)"
            R"({"tag_name":"v2.5.0-beta2","draft":false,"prerelease":true},)"
            R"({"tag_name":"v2.4.5","draft":false,"prerelease":false})"
            R"(])";
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    const OperationResult op =
        service.checkForUpdate(QStringLiteral("2.5.0-beta1"), false, windowsPlatform(), &result);

    QVERIFY(op.success);
    QVERIFY(result.updateAvailable);
    QCOMPARE(result.latestVersion, QStringLiteral("v2.5.0"));
}

// Same triple, different prerelease: `2.5.0-beta2` is newer than `2.5.0-beta1`.
void AppUpdateServiceTests::checkFindsNextPrereleaseForTheInstalledPrerelease()
{
    AppUpdateService service([](const QUrl&, QByteArray* content) {
        *content =
            R"([)"
            R"({"tag_name":"v2.5.0-beta2","draft":false,"prerelease":true,"assets":[)"
            R"({"name":"songbird.exe","browser_download_url":"https://example.invalid/songbird.exe"}]},)"
            R"({"tag_name":"v2.5.0-beta1","draft":false,"prerelease":true},)"
            R"({"tag_name":"v2.4.5","draft":false,"prerelease":false})"
            R"(])";
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    const OperationResult op =
        service.checkForUpdate(QStringLiteral("2.5.0-beta1"), true, windowsPlatform(), &result);

    QVERIFY(op.success);
    QVERIFY(result.updateAvailable);
    QCOMPARE(result.latestVersion, QStringLiteral("v2.5.0-beta2"));
    QCOMPARE(result.assetName, QStringLiteral("songbird.exe"));
}

// Scoring only `.exe` handed a macOS user the Windows build of the very same release, because
// nothing about `songbird.exe` says "Windows" to the old name heuristics.
void AppUpdateServiceTests::assetSelectionFollowsTheTargetPlatform()
{
    const QByteArray payload =
        R"([{"tag_name":"v2.5.0","draft":false,"prerelease":false,"assets":[)"
        R"({"name":"SongBird-macos-universal.dmg","browser_download_url":"https://example.invalid/SongBird-macos-universal.dmg"},)"
        R"({"name":"songbird.exe","browser_download_url":"https://example.invalid/songbird.exe"}]}])";
    AppUpdateService service([&payload](const QUrl&, QByteArray* content) {
        *content = payload;
        return OperationResult::ok();
    });

    AppUpdateCheckResult macResult;
    QVERIFY(service.checkForUpdate(QStringLiteral("2.4.5"), false, macosPlatform(), &macResult).success);
    QVERIFY(macResult.updateAvailable);
    QCOMPARE(macResult.assetName, QStringLiteral("SongBird-macos-universal.dmg"));
    QCOMPARE(macResult.assetDownloadUrl.toString(),
             QStringLiteral("https://example.invalid/SongBird-macos-universal.dmg"));

    AppUpdateCheckResult windowsResult;
    QVERIFY(service.checkForUpdate(QStringLiteral("2.4.5"), false, windowsPlatform(), &windowsResult).success);
    QVERIFY(windowsResult.updateAvailable);
    QCOMPARE(windowsResult.assetName, QStringLiteral("songbird.exe"));

    // A Windows-only release leaves a macOS user with no asset; the coordinator then offers the
    // release page instead of downloading an executable this platform cannot run.
    const QByteArray windowsOnlyPayload =
        R"([{"tag_name":"v2.5.0","draft":false,"prerelease":false,"assets":[)"
        R"({"name":"songbird.exe","browser_download_url":"https://example.invalid/songbird.exe"}]}])";
    AppUpdateService windowsOnlyService([&windowsOnlyPayload](const QUrl&, QByteArray* content) {
        *content = windowsOnlyPayload;
        return OperationResult::ok();
    });

    AppUpdateCheckResult noAssetResult;
    QVERIFY(windowsOnlyService.checkForUpdate(QStringLiteral("2.4.5"), false, macosPlatform(), &noAssetResult).success);
    QVERIFY(noAssetResult.updateAvailable);
    QVERIFY(noAssetResult.assetName.isEmpty());
    QVERIFY(!noAssetResult.assetDownloadUrl.isValid());
}

void AppUpdateServiceTests::checkCarriesAssetDigestAndSize()
{
    const QString hex = QStringLiteral(
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const QByteArray payload = QStringLiteral(
        "[{\"tag_name\":\"v2.5.0\",\"draft\":false,\"prerelease\":false,\"assets\":["
        "{\"name\":\"songbird.exe\","
        "\"browser_download_url\":\"https://github.com/o3ku/SongBird/releases/download/v2.5.0/songbird.exe\","
        "\"digest\":\"sha256:%1\",\"size\":4242}]}]").arg(hex).toUtf8();
    AppUpdateService service([&payload](const QUrl&, QByteArray* content) {
        *content = payload;
        return OperationResult::ok();
    });

    AppUpdateCheckResult result;
    QVERIFY(service.checkForUpdate(QStringLiteral("2.4.5"), false, windowsPlatform(), &result).success);
    QCOMPARE(result.assetSha256Digest, hex);
    QCOMPARE(result.assetSizeBytes, qint64(4242));
    QVERIFY(!result.metadataFromMirror);
}

void AppUpdateServiceTests::downloadRejectsPackageThatFailsDigestVerification()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    int attempts = 0;
    AppUpdateService service([&attempts](const QUrl&, QByteArray* content) {
        ++attempts;
        *content = QByteArrayLiteral("tampered package");
        return OperationResult::ok();
    });

    const QByteArray genuine = QByteArrayLiteral("genuine package");
    QString savedPath;
    const OperationResult op = service.downloadUpdate(
        QUrl(QStringLiteral("https://github.com/o3ku/SongBird/releases/download/v2.5.0/songbird.exe")),
        QStringLiteral("songbird.exe"),
        directory.path(),
        &savedPath,
        DownloadIntegrity::sha256Hex(genuine),
        genuine.size());

    QVERIFY(!op.success);
    QVERIFY(op.message.contains(QStringLiteral("SHA-256")));
    QVERIFY(attempts > 1);
    QVERIFY(!QFileInfo::exists(QDir(directory.path()).filePath(QStringLiteral("songbird.exe"))));
}

void AppUpdateServiceTests::downloadAcceptsPackageThatMatchesDigest()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray genuine = QByteArrayLiteral("genuine package");
    AppUpdateService service([&genuine](const QUrl&, QByteArray* content) {
        *content = genuine;
        return OperationResult::ok();
    });

    QString savedPath;
    const OperationResult op = service.downloadUpdate(
        QUrl(QStringLiteral("https://github.com/o3ku/SongBird/releases/download/v2.5.0/songbird.exe")),
        QStringLiteral("songbird.exe"),
        directory.path(),
        &savedPath,
        DownloadIntegrity::sha256Hex(genuine),
        genuine.size());

    QVERIFY2(op.success, qPrintable(op.message));
    QVERIFY(QFileInfo::exists(savedPath));
}

QTEST_MAIN(AppUpdateServiceTests)

#include "AppUpdateServiceTests.moc"
