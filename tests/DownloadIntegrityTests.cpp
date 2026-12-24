#include <QtTest>

#include <QByteArray>
#include <QString>
#include <QUrl>

#include "common/DownloadIntegrity.h"
#include "common/GitHubMirrorHelper.h"
#include "common/GitHubReleaseParsing.h"

class DownloadIntegrityTests : public QObject {
    Q_OBJECT

private slots:
    void parsesGitHubSha256DigestField();
    void rejectsMalformedDigestFields();
    void verifiesBytesAgainstDigestAndSize();
    void releaseParsingCarriesDigestAndSize();
    void metadataCandidatesTryOriginFirst();
    void packageCandidatesTryMirrorsFirst();
};

void DownloadIntegrityTests::parsesGitHubSha256DigestField()
{
    const QString hex = QStringLiteral(
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    QCOMPARE(DownloadIntegrity::parseGitHubSha256Digest(QStringLiteral("sha256:") + hex), hex);
    QCOMPARE(
        DownloadIntegrity::parseGitHubSha256Digest(QStringLiteral("SHA256:") + hex.toUpper()), hex);
}

void DownloadIntegrityTests::rejectsMalformedDigestFields()
{
    QVERIFY(DownloadIntegrity::parseGitHubSha256Digest(QString()).isEmpty());
    QVERIFY(DownloadIntegrity::parseGitHubSha256Digest(QStringLiteral("sha512:abcd")).isEmpty());
    QVERIFY(DownloadIntegrity::parseGitHubSha256Digest(QStringLiteral("sha256:xyz")).isEmpty());
    QVERIFY(DownloadIntegrity::parseGitHubSha256Digest(
                QStringLiteral("sha256:") + QString(63, QChar('a')))
                .isEmpty());
    QVERIFY(DownloadIntegrity::parseGitHubSha256Digest(
                QStringLiteral("sha256:") + QString(64, QChar('g')))
                .isEmpty());
}

void DownloadIntegrityTests::verifiesBytesAgainstDigestAndSize()
{
    const QByteArray content = QByteArrayLiteral("songbird");
    const QString digest = DownloadIntegrity::sha256Hex(content);

    QVERIFY(DownloadIntegrity::verifyDownloadedBytes(content, digest, content.size()));
    QVERIFY(!DownloadIntegrity::verifyDownloadedBytes(
        QByteArrayLiteral("tampered"), digest, content.size()));
    QVERIFY(!DownloadIntegrity::verifyDownloadedBytes(content, digest, content.size() + 1));
    // Unpublished digest/size skip their check; callers report that case.
    QVERIFY(DownloadIntegrity::verifyDownloadedBytes(content, QString(), 0));
}

void DownloadIntegrityTests::releaseParsingCarriesDigestAndSize()
{
    const QString hex = QStringLiteral(
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const QByteArray payload =
        QStringLiteral(
            "[{\"tag_name\":\"v1.0.0\",\"prerelease\":false,\"assets\":["
            "{\"name\":\"core.zip\","
            "\"browser_download_url\":\"https://github.com/example/core/releases/download/v1.0.0/core.zip\","
            "\"digest\":\"sha256:%1\",\"size\":12345}]}]")
            .arg(hex)
            .toUtf8();

    const GitHubReleaseParsing::ParseResult parsed =
        GitHubReleaseParsing::parseGitHubReleaseList(payload);
    QCOMPARE(parsed.status, GitHubReleaseParsing::ParseStatus::Ok);
    QCOMPARE(parsed.releases.size(), 1);
    QCOMPARE(parsed.releases.constFirst().assets.size(), 1);
    QCOMPARE(parsed.releases.constFirst().assets.constFirst().sha256Digest, hex);
    QCOMPARE(parsed.releases.constFirst().assets.constFirst().sizeBytes, qint64(12345));
}

void DownloadIntegrityTests::metadataCandidatesTryOriginFirst()
{
    // The metadata carries the digests verification anchors on, so it must
    // come from GitHub when GitHub answers at all.
    const QUrl apiUrl(QStringLiteral("https://api.github.com/repos/example/core/releases"));
    const QList<QUrl> candidates = buildGitHubMetadataCandidateUrls(apiUrl);
    QVERIFY(candidates.size() > 1);
    QCOMPARE(candidates.constFirst(), apiUrl);
    QVERIFY(isGitHubOriginUrl(candidates.constFirst()));
    QVERIFY(!isGitHubOriginUrl(candidates.at(1)));
}

void DownloadIntegrityTests::packageCandidatesTryMirrorsFirst()
{
    // Packages stay mirror-first for reachability; the digest check is what
    // makes that safe.
    const QUrl packageUrl(QStringLiteral(
        "https://github.com/example/core/releases/download/v1.0.0/core.zip"));
    const QList<QUrl> candidates = buildGitHubMirrorCandidateUrls(packageUrl);
    QVERIFY(candidates.size() > 1);
    QVERIFY(!isGitHubOriginUrl(candidates.constFirst()));
    QCOMPARE(candidates.constLast(), packageUrl);
}

QTEST_MAIN(DownloadIntegrityTests)
#include "DownloadIntegrityTests.moc"
