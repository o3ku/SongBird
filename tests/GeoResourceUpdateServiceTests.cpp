#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include "services/GeoResourceDownload.h"

#include <QElapsedTimer>

#include <algorithm>
#include "services/GeoResourceUpdateService.h"
#include "services/ServiceTimeouts.h"

// A minimal releases-API payload naming one asset with the SHA-256 of the bytes the fake
// download handler serves for it, so the verification the service now does has something
// true to check against.
QByteArray releaseMetadataJson(const QString& assetName, const QString& digestHex)
{
    QJsonObject asset;
    asset.insert(QStringLiteral("name"), assetName);
    asset.insert(
        QStringLiteral("browser_download_url"),
        QStringLiteral("https://github.com/example.invalid/releases/download/202612252203/") + assetName);
    asset.insert(QStringLiteral("digest"), QStringLiteral("sha256:") + digestHex);
    QJsonObject release;
    release.insert(QStringLiteral("tag_name"), QStringLiteral("v1.0.0"));
    release.insert(QStringLiteral("prerelease"), false);
    release.insert(QStringLiteral("draft"), false);
    release.insert(QStringLiteral("assets"), QJsonArray{asset});
    return QJsonDocument(QJsonArray{release}).toJson(QJsonDocument::Compact);
}

// The asset list the live SagerNet/sing-geosite release actually publishes
// (tag 20261205032744, checked 2026-12-09): the two databases and their checksum
// files, and nothing else. No .srs file is published, which is the point: a rule-set
// download can never find a checksum for its file in this list. Only the names are
// asserted anywhere, so no digest values are invented here.
QByteArray singGeositeReleaseMetadataJson()
{
    QJsonArray assets;
    for (const QString& name : {
             QStringLiteral("geosite.db"),
             QStringLiteral("geosite-cn.db"),
             QStringLiteral("geosite.db.sha256sum"),
             QStringLiteral("geosite-cn.db.sha256sum"),
         }) {
        QJsonObject asset;
        asset.insert(QStringLiteral("name"), name);
        asset.insert(
            QStringLiteral("browser_download_url"),
            QStringLiteral("https://github.com/SagerNet/sing-geosite/releases/download/20261205032744/") + name);
        assets.append(asset);
    }
    QJsonObject release;
    release.insert(QStringLiteral("tag_name"), QStringLiteral("20261205032744"));
    release.insert(QStringLiteral("prerelease"), false);
    release.insert(QStringLiteral("draft"), false);
    release.insert(QStringLiteral("assets"), assets);
    return QJsonDocument(QJsonArray{release}).toJson(QJsonDocument::Compact);
}

class GeoResourceUpdateServiceTests : public QObject {
    Q_OBJECT

private slots:
    void updateReportsProgressAndWritesGeoFile();
    void updateDownloadsFromTheReleaseTheDigestCameFrom();
    void updateSingBoxRuleSetSucceedsWithWarningWhenReleasePublishesNoChecksum();
    void updateSingBoxRuleSetRejectsUnsupportedTag();
    void updateSingBoxRuleSetRejectsTraversalTagsWithoutDownloading();
    void updateSingBoxRuleSetAcceptsBangCategories();
    void updateCoreGeoFileRejectsTraversalFileNames();
    void updateCoreGeoFileSavesUnderTheNameTheCoreReads();
    void updateCoreGeoFileRejectsAnIncompleteRequirement();
    void updateRejectsHtmlAndFallsBackToMirror();
    void updateKeepsExistingFileWhenEverySourceIsInvalid();
    void updateRefusesGeoFileWhenReleaseMetadataIsUnavailable();
    void updateRefusesGeoFileOnChecksumMismatch();
    void updateReportsWarningWhenDigestComesFromAMirror();
    void downloadCancelsDuringNetworkWait();
    void installedRuleSetTagsListWhatIsOnDisk();
    void downloadGivesUpOnASilentSourceQuickly();
};

namespace {

// Above the download validation floors (.dat >= 100 KiB, .srs >= 1 KiB).
QByteArray geoPayload()
{
    return QByteArray(200 * 1024, 'g');
}

QByteArray ruleSetPayload()
{
    return QByteArray(4 * 1024, 'r');
}

} // namespace

void GeoResourceUpdateServiceTests::updateReportsProgressAndWritesGeoFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QStringList progressMessages;
    GeoResourceUpdateService service(
        directory.path(),
        [](const QUrl& url, QByteArray* content) {
            // The service fetches the release metadata first to learn the expected checksum,
            // then the file itself; the handler has to answer both.
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releaseMetadataJson(
                    QStringLiteral("geoip.dat"),
                    // SHA-256 of geoPayload().
                    QStringLiteral("fe24fb05d25c574ea0b0b12d2bec77a57fc497f3ce5790588f10b7b68ad2985d"));
                return OperationResult::ok();
            }
            *content = geoPayload();
            return OperationResult::ok();
        },
        [&progressMessages](const QString& message) {
            progressMessages.append(message);
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY(result.success);
    QVERIFY(QFile::exists(directory.filePath(QStringLiteral("geoip.dat"))));

    QFile file(directory.filePath(QStringLiteral("geoip.dat")));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), geoPayload());

    QVERIFY(progressMessages.contains(QStringLiteral("Downloading geoip.dat...")));
    QVERIFY(std::any_of(
        progressMessages.cbegin(),
        progressMessages.cend(),
        [](const QString& message) {
            return message.contains(QStringLiteral("Trying download source:"));
        }));
    QVERIFY(std::any_of(
        progressMessages.cbegin(),
        progressMessages.cend(),
        [](const QString& message) {
            return message.contains(QStringLiteral("Downloaded geoip.dat"));
        }));
    QVERIFY(std::any_of(
        progressMessages.cbegin(),
        progressMessages.cend(),
        [](const QString& message) {
            return message.contains(QStringLiteral("Saving "));
        }));
}

void GeoResourceUpdateServiceTests::updateDownloadsFromTheReleaseTheDigestCameFrom()
{
    // Loyalsoldier/v2ray-rules-dat publishes dated tags and no `latest` tag,
    // so the old .../releases/download/latest/geoip.dat URL always 404ed
    // (issue #26). The download must use the asset URL from the release
    // metadata the digest came from.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QStringList requestedUrls;
    GeoResourceUpdateService service(
        directory.path(),
        [&requestedUrls](const QUrl& url, QByteArray* content) {
            requestedUrls.append(url.toString());
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releaseMetadataJson(
                    QStringLiteral("geoip.dat"),
                    QStringLiteral("fe24fb05d25c574ea0b0b12d2bec77a57fc497f3ce5790588f10b7b68ad2985d"));
                return OperationResult::ok();
            }
            *content = geoPayload();
            return OperationResult::ok();
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY2(
        std::any_of(requestedUrls.cbegin(), requestedUrls.cend(), [](const QString& url) {
            return url.endsWith(QStringLiteral("releases/download/202612252203/geoip.dat"));
        }),
        qPrintable(requestedUrls.join(QChar('|'))));
    QVERIFY2(
        std::none_of(requestedUrls.cbegin(), requestedUrls.cend(), [](const QString& url) {
            return url.contains(QStringLiteral("download/latest/"));
        }),
        qPrintable(requestedUrls.join(QChar('|'))));
}

void GeoResourceUpdateServiceTests::updateSingBoxRuleSetSucceedsWithWarningWhenReleasePublishesNoChecksum()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QString requestedUrl;
    QStringList progressMessages;
    GeoResourceUpdateService service(
        directory.path(),
        [&requestedUrl](const QUrl& url, QByteArray* content) {
            requestedUrl = url.toString();
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                // The real sing-geosite release list: no .srs asset exists to verify
                // against, so the download must proceed unverified instead of refusing.
                *content = singGeositeReleaseMetadataJson();
                return OperationResult::ok();
            }
            *content = ruleSetPayload();
            return OperationResult::ok();
        },
        [&progressMessages](const QString& message) {
            progressMessages.append(message);
        });

    const OperationResult result = service.updateSingBoxRuleSet(QStringLiteral("geosite-cn"));

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(requestedUrl.contains(QStringLiteral("SagerNet/sing-geosite/rule-set/geosite-cn.srs")));

    const QString ruleSetPath = QDir(directory.path()).filePath(QStringLiteral("rule-set/geosite-cn.srs"));
    QVERIFY(QFile::exists(ruleSetPath));
    QFile file(ruleSetPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), ruleSetPayload());

    // The file is saved -- a fresh sing-box install needs it to start -- but the
    // warning is loud in both places the user can see it: the log panel and the
    // result message.
    QVERIFY(std::any_of(
        progressMessages.cbegin(),
        progressMessages.cend(),
        [](const QString& message) {
            return message.contains(QStringLiteral("no SHA-256 checksum is published for geosite-cn.srs"));
        }));
    QVERIFY(result.message.contains(QStringLiteral("no SHA-256 checksum is published for this file")));
}

void GeoResourceUpdateServiceTests::updateSingBoxRuleSetRejectsUnsupportedTag()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    GeoResourceUpdateService service(directory.path());

    const OperationResult result = service.updateSingBoxRuleSet(QStringLiteral("category-ads-all"));

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("Unsupported sing-box rule-set")));
}


void GeoResourceUpdateServiceTests::updateSingBoxRuleSetRejectsTraversalTagsWithoutDownloading()
{
    // A routing value like `geosite:../../x` becomes the tag
    // `geosite-../../x`, which used to pass the prefix check and then be
    // interpolated into both the download URL and the saved path under
    // rule-set/ -- a write outside that directory with downloaded bytes.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    int downloadAttempts = 0;
    GeoResourceUpdateService service(
        directory.path(),
        [&downloadAttempts](const QUrl&, QByteArray* content) {
            ++downloadAttempts;
            *content = ruleSetPayload();
            return OperationResult::ok();
        });

    const QStringList traversalTags = {
        QStringLiteral("geosite-../../x"),
        QStringLiteral("geosite-..\\..\\x"),
        QStringLiteral("geoip-../x"),
        QStringLiteral("geosite-"),
        QStringLiteral("geosite-cn/x"),
    };
    for (const QString& tag : traversalTags) {
        const OperationResult result = service.updateSingBoxRuleSet(tag);
        QVERIFY2(!result.success, qPrintable(tag));
        QVERIFY2(
            result.message.contains(QStringLiteral("Unsupported sing-box rule-set")),
            qPrintable(result.message));
    }
    QCOMPARE(downloadAttempts, 0);
    QVERIFY(!QFile::exists(QDir(directory.path()).filePath(QStringLiteral("x.srs"))));
}

void GeoResourceUpdateServiceTests::updateSingBoxRuleSetAcceptsBangCategories()
{
    // The counterpart: the `!` categories the built-in profiles name are
    // real published files and must not be killed by the allow-list.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    GeoResourceUpdateService service(
        directory.path(),
        [](const QUrl& url, QByteArray* content) {
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = singGeositeReleaseMetadataJson();
                return OperationResult::ok();
            }
            *content = ruleSetPayload();
            return OperationResult::ok();
        });

    for (const QString& tag : {QStringLiteral("geosite-category-ai-!cn"),
             QStringLiteral("geosite-geolocation-!cn"),
             QStringLiteral("geosite-tld-!cn")}) {
        const OperationResult result = service.updateSingBoxRuleSet(tag);
        QVERIFY2(result.success, qPrintable(result.message));
        QVERIFY(QFile::exists(
            QDir(directory.path()).filePath(QStringLiteral("rule-set/%1.srs").arg(tag))));
    }
}

void GeoResourceUpdateServiceTests::updateCoreGeoFileRejectsTraversalFileNames()
{
    // Same pattern, one function over: the requirement's file name is
    // joined onto the target directory, so a name with a directory part
    // must be refused before any download happens.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    bool downloadAttempted = false;
    GeoResourceUpdateService service(
        directory.path(),
        [&downloadAttempted](const QUrl&, QByteArray* content) {
            downloadAttempted = true;
            *content = geoPayload();
            return OperationResult::ok();
        });

    const OperationResult result = service.updateCoreGeoFile(CoreGeoFileRequirement{
        QStringLiteral("../GeoSite.dat"),
        QStringLiteral("geosite.dat"),
        QStringLiteral("Loyalsoldier/v2ray-rules-dat")});

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("Unsupported geo file name")));
    QVERIFY(!downloadAttempted);
}

void GeoResourceUpdateServiceTests::updateCoreGeoFileSavesUnderTheNameTheCoreReads()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QString requestedUrl;
    QStringList progressMessages;
    GeoResourceUpdateService service(
        directory.path(),
        [&requestedUrl](const QUrl& url, QByteArray* content) {
            requestedUrl = url.toString();
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releaseMetadataJson(
                    QStringLiteral("geosite.dat"),
                    // SHA-256 of geoPayload().
                    QStringLiteral("fe24fb05d25c574ea0b0b12d2bec77a57fc497f3ce5790588f10b7b68ad2985d"));
                return OperationResult::ok();
            }
            *content = geoPayload();
            return OperationResult::ok();
        },
        [&progressMessages](const QString& message) {
            progressMessages.append(message);
        });

    // mihomo publishes "geosite.dat" but reads "GeoSite.dat", so the two names have to be kept
    // apart: fetching the published name and saving it under the same name would leave the core
    // without the database it asked for.
    const CoreGeoFileRequirement requirement{
        QStringLiteral("GeoSite.dat"),
        QStringLiteral("geosite.dat"),
        QStringLiteral("MetaCubeX/meta-rules-dat")};

    const OperationResult result = service.updateCoreGeoFile(requirement);

    QVERIFY2(result.success, qPrintable(result.message));
    // The file is fetched from the browser_download_url of the release the
    // checksum came from (the fixture's dated tag), not from a caller-built
    // latest-tag URL: repositories without a literal `latest` tag 404 on
    // that form (issue #26).
    QVERIFY2(
        requestedUrl.endsWith(
            QStringLiteral("releases/download/202612252203/geosite.dat")),
        qPrintable(requestedUrl));

    // The save path is asserted through the progress text rather than through the filesystem:
    // Windows paths are case-insensitive, so QFile::exists("geosite.dat") would find
    // "GeoSite.dat" and the check would pass even when the file was written under the wrong name.
    //
    // It has to be the *saving* line, not any line: "Downloading %1..." is already built from the
    // name the core reads, so a plain "some message mentions GeoSite.dat" holds even when the file
    // is written under the published name -- a check that could not fail.
    const auto savingMessage = std::find_if(
        progressMessages.cbegin(),
        progressMessages.cend(),
        [](const QString& message) {
            return message.contains(QStringLiteral("Saving "));
        });
    QVERIFY2(savingMessage != progressMessages.cend(), qPrintable(progressMessages.join(QChar('|'))));
    QVERIFY2(savingMessage->contains(QStringLiteral("GeoSite.dat")), qPrintable(*savingMessage));

    const QString savedPath = QDir(directory.path()).filePath(QStringLiteral("GeoSite.dat"));
    QVERIFY(QFile::exists(savedPath));
    QFile file(savedPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), geoPayload());
}

void GeoResourceUpdateServiceTests::updateCoreGeoFileRejectsAnIncompleteRequirement()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    bool downloadAttempted = false;
    GeoResourceUpdateService service(
        directory.path(),
        [&downloadAttempted](const QUrl&, QByteArray* content) {
            downloadAttempted = true;
            *content = QByteArray("payload");
            return OperationResult::ok();
        });

    const OperationResult result = service.updateCoreGeoFile(
        CoreGeoFileRequirement{QStringLiteral("GeoSite.dat"), {}, {}});

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("No download source for geo file GeoSite.dat")));
    QVERIFY(!downloadAttempted);
    QVERIFY(!QFile::exists(QDir(directory.path()).filePath(QStringLiteral("GeoSite.dat"))));
}

void GeoResourceUpdateServiceTests::updateRefusesGeoFileWhenReleaseMetadataIsUnavailable()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    GeoResourceUpdateService service(
        directory.path(),
        [](const QUrl& url, QByteArray* content) {
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                return OperationResult::fail(QStringLiteral("GitHub API unavailable"));
            }
            *content = geoPayload();
            return OperationResult::ok();
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("cannot be verified")));
    QVERIFY(!QFile::exists(directory.filePath(QStringLiteral("geoip.dat"))));
}

void GeoResourceUpdateServiceTests::updateRefusesGeoFileOnChecksumMismatch()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    GeoResourceUpdateService service(
        directory.path(),
        [](const QUrl& url, QByteArray* content) {
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                // The digest of "something-else", not of the geoPayload() the file URL serves.
                *content = releaseMetadataJson(
                    QStringLiteral("geoip.dat"),
                    QStringLiteral("3160fbd511a071c87828ece647a54c6aa5a1e1563b7a89d89875af7a63ad327a"));
                return OperationResult::ok();
            }
            *content = geoPayload();
            return OperationResult::ok();
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("checksum mismatch")));
    QVERIFY(!QFile::exists(directory.filePath(QStringLiteral("geoip.dat"))));
}

void GeoResourceUpdateServiceTests::updateReportsWarningWhenDigestComesFromAMirror()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QStringList progressMessages;
    GeoResourceUpdateService service(
        directory.path(),
        [](const QUrl& url, QByteArray* content) {
            // The official channel is unreachable: the metadata arrives through a mirror,
            // so the digest it carries is mirror-supplied, not GitHub-anchored.
            if (url.host() == QStringLiteral("api.github.com")) {
                return OperationResult::fail(QStringLiteral("network unreachable"));
            }
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releaseMetadataJson(
                    QStringLiteral("geoip.dat"),
                    // SHA-256 of geoPayload().
                    QStringLiteral("fe24fb05d25c574ea0b0b12d2bec77a57fc497f3ce5790588f10b7b68ad2985d"));
                return OperationResult::ok();
            }
            *content = geoPayload();
            return OperationResult::ok();
        },
        [&progressMessages](const QString& message) {
            progressMessages.append(message);
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(QFile::exists(directory.filePath(QStringLiteral("geoip.dat"))));
    // The file is saved -- mirrors exist so this works when GitHub is unreachable -- but
    // the warning is loud in both places the user can see it: the log panel and the
    // result message.
    QVERIFY(std::any_of(
        progressMessages.cbegin(),
        progressMessages.cend(),
        [](const QString& message) {
            return message.contains(QStringLiteral("GitHub was unreachable"));
        }));
    QVERIFY(result.message.contains(QStringLiteral("GitHub was unreachable")));
    QVERIFY(result.message.contains(QStringLiteral("mirror")));
}

void GeoResourceUpdateServiceTests::downloadCancelsDuringNetworkWait()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    OperationResult result;
    const quint16 port = server.serverPort();
    QThread* worker = QThread::create([&]() {
        QByteArray content;
        result = GeoResourceDownload::downloadBytes(
            QUrl(QStringLiteral("http://127.0.0.1:%1/geo.dat").arg(port)),
            QStringLiteral("geo.dat"), &content, {}, {});
    });
    worker->start();
    QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000);
    QTcpSocket* socket = server.nextPendingConnection();
    QVERIFY(socket != nullptr);
    worker->requestInterruption();
    const bool stopped = worker->wait(5000);
    if (!stopped) {
        socket->disconnectFromHost();
        worker->wait(35000);
    }
    delete worker;
    QVERIFY(stopped);
    QVERIFY(result.cancelled);
}

// A source that accepts the connection and then says nothing is the shape of a network that
// drops packets to the origin instead of refusing them. The large-download budget must not be
// the thing that ends that wait: a first activation on a plain build fetches eighteen rule-set
// files from the official source before any mirror is tried, and at 180 s per stalled file
// that is the better part of an hour of "Trying download source: raw.githubusercontent.com".
// The first byte has its own, short clock; once it fires the candidate loop moves on.
void GeoResourceUpdateServiceTests::downloadGivesUpOnASilentSourceQuickly()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const quint16 port = server.serverPort();
    QStringList progress;
    OperationResult result;
    QElapsedTimer elapsed;
    QThread* worker = QThread::create([&]() {
        QByteArray content;
        result = GeoResourceDownload::downloadBytes(
            QUrl(QStringLiteral("http://127.0.0.1:%1/geo.dat").arg(port)),
            QStringLiteral("geo.dat"), &content, {},
            [&progress](const QString& message) { progress.append(message); });
    });
    elapsed.start();
    worker->start();
    // Accept and hold: never a byte back.
    QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000);
    QTcpSocket* socket = server.nextPendingConnection();
    QVERIFY(socket != nullptr);
    const bool stopped = worker->wait(static_cast<unsigned>(ServiceTimeouts::kGeoFirstByteTimeoutMs + 10000));
    if (!stopped) {
        socket->disconnectFromHost();
        worker->wait(190000);
    }
    delete worker;
    socket->disconnectFromHost();

    QVERIFY2(stopped, "a silent source was waited out to the large-download budget");
    QVERIFY(!result.success);
    QVERIFY(!result.cancelled);
    // Far under the transfer budget: the first-byte clock, not the 180 s one.
    QVERIFY2(elapsed.elapsed() < ServiceTimeouts::kLargeDownloadTimeoutMs / 4,
        qPrintable(QStringLiteral("%1 ms").arg(elapsed.elapsed())));
    QVERIFY2(std::any_of(progress.cbegin(), progress.cend(),
                [](const QString& message) {
                    return message.contains(QStringLiteral("trying the next one"));
                }),
        qPrintable(progress.join(QStringLiteral("\n"))));
}
void GeoResourceUpdateServiceTests::updateRejectsHtmlAndFallsBackToMirror()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QStringList attemptedFileHosts;
    GeoResourceUpdateService service(
        directory.path(),
        [&attemptedFileHosts](const QUrl& url, QByteArray* content) {
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releaseMetadataJson(
                    QStringLiteral("geoip.dat"),
                    // SHA-256 of geoPayload().
                    QStringLiteral("fe24fb05d25c574ea0b0b12d2bec77a57fc497f3ce5790588f10b7b68ad2985d"));
                return OperationResult::ok();
            }
            attemptedFileHosts.append(url.host());
            if (url.host() == QStringLiteral("github.com")) {
                *content = QByteArray("<!DOCTYPE html><html>error</html>");
            } else {
                *content = geoPayload();
            }
            return OperationResult::ok();
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY2(result.success, qPrintable(result.message));
    // Origin first: the first file attempt is github.com, and its HTML error
    // page is discarded in favour of the next candidate.
    QVERIFY(attemptedFileHosts.size() >= 2);
    QCOMPARE(attemptedFileHosts.first(), QStringLiteral("github.com"));
    QFile file(directory.filePath(QStringLiteral("geoip.dat")));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), geoPayload());
}

void GeoResourceUpdateServiceTests::updateKeepsExistingFileWhenEverySourceIsInvalid()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QFile existing(directory.filePath(QStringLiteral("geoip.dat")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.write(geoPayload());
    existing.close();

    GeoResourceUpdateService service(
        directory.path(),
        [](const QUrl& url, QByteArray* content) {
            if (url.toString().contains(QStringLiteral("api.github.com"))) {
                *content = releaseMetadataJson(
                    QStringLiteral("geoip.dat"),
                    // SHA-256 of geoPayload().
                    QStringLiteral("fe24fb05d25c574ea0b0b12d2bec77a57fc497f3ce5790588f10b7b68ad2985d"));
                return OperationResult::ok();
            }
            *content = QByteArray("<html>mirror error page</html>");
            return OperationResult::ok();
        });

    const OperationResult result = service.update(QStringLiteral("geoip"));

    QVERIFY(!result.success);
    QFile file(directory.filePath(QStringLiteral("geoip.dat")));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), geoPayload());
}

// The refresh's scope is "what is installed": every *.srs under <target>/rule-set, name order,
// and nothing else -- a profile's missing file is the startup download's job, and a stray
// non-rule-set file in the directory is left alone rather than fed to the downloader.
void GeoResourceUpdateServiceTests::installedRuleSetTagsListWhatIsOnDisk()
{
    QTemporaryDir target;
    QVERIFY(target.isValid());
    // No rule-set directory: a plain build before its first download. Nothing to refresh.
    QVERIFY(GeoResourceUpdateService::installedSingBoxRuleSetTags(target.path()).isEmpty());
    QVERIFY(GeoResourceUpdateService::installedSingBoxRuleSetTags(QString()).isEmpty());

    const QString ruleSetDir = target.filePath(QStringLiteral("rule-set"));
    QVERIFY(QDir().mkpath(ruleSetDir));
    for (const QString& name : {QStringLiteral("geosite-cn.srs"), QStringLiteral("geoip-cn.srs"),
                                QStringLiteral("geosite-geolocation-!cn.srs")}) {
        QFile file(QDir(ruleSetDir).filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("srs");
    }
    // Not a rule-set, and a directory with the right suffix: both ignored.
    QFile stray(QDir(ruleSetDir).filePath(QStringLiteral("notes.txt")));
    QVERIFY(stray.open(QIODevice::WriteOnly));
    stray.write("x");
    QVERIFY(QDir().mkpath(QDir(ruleSetDir).filePath(QStringLiteral("geosite-dir.srs"))));

    QCOMPARE(
        GeoResourceUpdateService::installedSingBoxRuleSetTags(target.path()),
        (QStringList{QStringLiteral("geoip-cn"), QStringLiteral("geosite-cn"),
                     QStringLiteral("geosite-geolocation-!cn")}));
}

QTEST_MAIN(GeoResourceUpdateServiceTests)

#include "GeoResourceUpdateServiceTests.moc"
