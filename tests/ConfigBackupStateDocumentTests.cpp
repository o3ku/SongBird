#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "common/AppPaths.h"
#include "services/ConfigBackupStateDocument.h"

class ConfigBackupStateDocumentTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void stateConfigPathUsesPrimaryBaseName();
    void stateConfigPathDefaultsToLocalDataDirectory();
    void stateConfigPathFallsBackBesidePrimaryWithoutLocalDataDirectory();
    void mergeStateIntoPrimaryCopiesUiAndMatchingServerState();
    void extractStateFromMergedRootRemovesStateOnlyFields();
    void mergeExtractRoundTripsEveryStateOnlyField();
    void extractStateFromMergedRootHandlesBackupsWrittenBeforeStateFieldsWereCarried();
    void writeJsonObjectNamesTheFileAndTheStepThatFailed();

private:
    QString previousOrganization_;
    QString previousApplication_;
};

void ConfigBackupStateDocumentTests::initTestCase()
{
    // The default state location is derived from the application name, so pin it: the tests must
    // not depend on whatever the test runner happened to be named.
    previousOrganization_ = QCoreApplication::organizationName();
    previousApplication_ = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("SongBird"));
    QCoreApplication::setApplicationName(QStringLiteral("SongBird"));
}

void ConfigBackupStateDocumentTests::cleanupTestCase()
{
    QCoreApplication::setOrganizationName(previousOrganization_);
    QCoreApplication::setApplicationName(previousApplication_);
}

void ConfigBackupStateDocumentTests::stateConfigPathUsesPrimaryBaseName()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QTemporaryDir localData;
    QVERIFY(localData.isValid());

    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QCOMPARE(
        ConfigBackupStateDocument::stateConfigPathFor(configPath, localData.path()),
        QDir(localData.path()).filePath(QStringLiteral("songbird.state.json")));
}

void ConfigBackupStateDocumentTests::stateConfigPathDefaultsToLocalDataDirectory()
{
    // The default keeps session state out of a synced portable folder: the state file lives in
    // the machine-local data directory, not beside the primary config.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    const QString statePath = ConfigBackupStateDocument::stateConfigPathFor(configPath);
    QCOMPARE(statePath,
             QDir(AppPaths::localDataDirectory()).filePath(QStringLiteral("songbird.state.json")));
    QVERIFY(!statePath.startsWith(directory.path()));
}

void ConfigBackupStateDocumentTests::stateConfigPathFallsBackBesidePrimaryWithoutLocalDataDirectory()
{
    // A platform that cannot name a local data directory keeps the historical companion
    // location beside the primary config, so session state is still written somewhere.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QCOMPARE(
        ConfigBackupStateDocument::stateConfigPathFor(configPath, QString()),
        QDir(directory.path()).filePath(QStringLiteral("songbird.state.json")));
}

void ConfigBackupStateDocumentTests::mergeStateIntoPrimaryCopiesUiAndMatchingServerState()
{
    QJsonObject ui;
    ui.insert(QStringLiteral("theme"), QStringLiteral("dark"));

    QJsonObject firstServer;
    firstServer.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    firstServer.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));

    QJsonObject secondServer;
    secondServer.insert(QStringLiteral("indexId"), QStringLiteral("server-b"));
    secondServer.insert(QStringLiteral("address"), QStringLiteral("127.0.0.2"));

    QJsonArray servers;
    servers.append(firstServer);
    servers.append(secondServer);

    QJsonObject primaryRoot;
    primaryRoot.insert(QStringLiteral("ui"), ui);
    primaryRoot.insert(QStringLiteral("servers"), servers);

    QJsonObject stateUi;
    stateUi.insert(QStringLiteral("mainProxyEnabled"), true);

    QJsonObject serverState;
    serverState.insert(QStringLiteral("indexId"), QStringLiteral("server-b"));
    serverState.insert(QStringLiteral("testResult"), QStringLiteral("42ms"));

    QJsonObject stateRoot;
    stateRoot.insert(QStringLiteral("ui"), stateUi);
    stateRoot.insert(QStringLiteral("serverStates"), QJsonArray{serverState});

    ConfigBackupStateDocument::mergeStateIntoPrimary(primaryRoot, stateRoot);

    const QJsonObject mergedUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(mergedUi.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
    QCOMPARE(mergedUi.value(QStringLiteral("mainProxyEnabled")).toBool(), true);

    const QJsonArray mergedServers = primaryRoot.value(QStringLiteral("servers")).toArray();
    QVERIFY(!mergedServers.at(0).toObject().contains(QStringLiteral("testResult")));
    QCOMPARE(
        mergedServers.at(1).toObject().value(QStringLiteral("testResult")).toString(),
        QStringLiteral("42ms"));
}

void ConfigBackupStateDocumentTests::extractStateFromMergedRootRemovesStateOnlyFields()
{
    QJsonObject mainColumnWidths;
    mainColumnWidths.insert(QStringLiteral("address"), 180);

    QJsonObject ui;
    ui.insert(QStringLiteral("theme"), QStringLiteral("dark"));
    ui.insert(QStringLiteral("mainLocationX"), 12);
    ui.insert(QStringLiteral("mainProxyEnabled"), true);
    ui.insert(QStringLiteral("mainColumnWidths"), mainColumnWidths);

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    server.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
    server.insert(QStringLiteral("testResult"), QStringLiteral("88ms"));

    QJsonObject primaryRoot;
    primaryRoot.insert(QStringLiteral("ui"), ui);
    primaryRoot.insert(QStringLiteral("servers"), QJsonArray{server});

    const QJsonObject stateRoot = ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);

    const QJsonObject remainingUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(remainingUi.size(), 1);
    QCOMPARE(remainingUi.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));

    const QJsonObject stateUi = stateRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(stateUi.value(QStringLiteral("mainLocationX")).toInt(), 12);
    QCOMPARE(stateUi.value(QStringLiteral("mainProxyEnabled")).toBool(), true);
    QVERIFY(stateUi.value(QStringLiteral("mainColumnWidths")).isObject());

    const QJsonObject restoredServer = primaryRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QVERIFY(!restoredServer.contains(QStringLiteral("testResult")));

    const QJsonArray serverStates = stateRoot.value(QStringLiteral("serverStates")).toArray();
    QCOMPARE(serverStates.size(), 1);
    QCOMPARE(
        serverStates.at(0).toObject().value(QStringLiteral("testResult")).toString(),
        QStringLiteral("88ms"));
}

void ConfigBackupStateDocumentTests::mergeExtractRoundTripsEveryStateOnlyField()
{
    // Every field the state file writes must survive backup -> restore: favorite,
    // locationOverride, systemProxySnapshot and six ui keys used to be dropped on the way
    // through the merged backup document. The state root below carries each of them, with
    // the snapshot's autoConfigUrl absent on purpose -- absent and empty are different
    // captured states and both have to round-trip.
    QJsonObject ui;
    ui.insert(QStringLiteral("themeName"), QStringLiteral("Dark"));

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    server.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));

    QJsonObject primaryRoot;
    primaryRoot.insert(QStringLiteral("ui"), ui);
    primaryRoot.insert(QStringLiteral("servers"), QJsonArray{server});
    const QJsonObject originalPrimaryRoot = primaryRoot;

    QJsonObject mainColumnWidths;
    mainColumnWidths.insert(QStringLiteral("address"), 180);

    QJsonObject stateUi;
    stateUi.insert(QStringLiteral("mainLocationX"), 12);
    stateUi.insert(QStringLiteral("mainLocationY"), 34);
    stateUi.insert(QStringLiteral("mainSizeWidth"), 1280);
    stateUi.insert(QStringLiteral("mainSizeHeight"), 720);
    stateUi.insert(QStringLiteral("mainServerSortColumn"), 2);
    stateUi.insert(QStringLiteral("mainServerSortOrder"), 1);
    stateUi.insert(QStringLiteral("mainSelectedSubscriptionId"), QStringLiteral("sub-1"));
    stateUi.insert(QStringLiteral("mainGroupByLocation"), true);
    stateUi.insert(QStringLiteral("mainSelectedLocationId"), QStringLiteral("JP"));
    stateUi.insert(QStringLiteral("autoSwitchInGroup"), true);
    stateUi.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("JP"));
    stateUi.insert(QStringLiteral("settingsRoutingRuleTabKey"), QStringLiteral("basic"));
    stateUi.insert(QStringLiteral("mainServerLogSplitPercent"), 55);
    stateUi.insert(QStringLiteral("mainServerQrSplitPercent"), 80);
    stateUi.insert(QStringLiteral("mainQrPreviewVisible"), true);
    stateUi.insert(QStringLiteral("mainProxyEnabled"), true);
    stateUi.insert(QStringLiteral("coreSetupPromptShown"), true);
    stateUi.insert(QStringLiteral("udpRelayNoticeShown"), true);
    stateUi.insert(QStringLiteral("mainColumnWidths"), mainColumnWidths);

    QJsonObject serverState;
    serverState.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    serverState.insert(QStringLiteral("testResult"), QStringLiteral("42ms"));
    serverState.insert(QStringLiteral("locationOverride"), QStringLiteral("JP"));
    serverState.insert(QStringLiteral("favorite"), true);

    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("enabled"), true);
    snapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:8080"));
    snapshot.insert(QStringLiteral("overrideList"), QStringLiteral("localhost"));

    QJsonObject stateRoot;
    stateRoot.insert(QStringLiteral("ui"), stateUi);
    stateRoot.insert(QStringLiteral("serverStates"), QJsonArray{serverState});
    stateRoot.insert(QStringLiteral("systemProxySnapshot"), snapshot);

    ConfigBackupStateDocument::mergeStateIntoPrimary(primaryRoot, stateRoot);

    const QJsonObject mergedServer = primaryRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QCOMPARE(mergedServer.value(QStringLiteral("locationOverride")).toString(), QStringLiteral("JP"));
    QCOMPARE(mergedServer.value(QStringLiteral("favorite")).toBool(), true);
    QCOMPARE(primaryRoot.value(QStringLiteral("systemProxySnapshot")).toObject(), snapshot);

    const QJsonObject extractedStateRoot =
        ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);

    QCOMPARE(extractedStateRoot, stateRoot);
    QCOMPARE(primaryRoot, originalPrimaryRoot);
}

void ConfigBackupStateDocumentTests::extractStateFromMergedRootHandlesBackupsWrittenBeforeStateFieldsWereCarried()
{
    // A backup written by an older build: the ui keys it merged but never extracted are
    // still in the merged ui and are recovered into the state root, while the fields it
    // never carried (favorite, locationOverride, systemProxySnapshot) are simply absent --
    // the restore proceeds without them instead of failing.
    QJsonObject ui;
    ui.insert(QStringLiteral("themeName"), QStringLiteral("Dark"));
    ui.insert(QStringLiteral("mainGroupByLocation"), true);
    ui.insert(QStringLiteral("mainSelectedLocationId"), QStringLiteral("US"));
    ui.insert(QStringLiteral("autoSwitchInGroup"), true);
    ui.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("US"));
    ui.insert(QStringLiteral("coreSetupPromptShown"), true);
    ui.insert(QStringLiteral("udpRelayNoticeShown"), true);

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    server.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
    server.insert(QStringLiteral("testResult"), QStringLiteral("88ms"));

    QJsonObject primaryRoot;
    primaryRoot.insert(QStringLiteral("ui"), ui);
    primaryRoot.insert(QStringLiteral("servers"), QJsonArray{server});

    const QJsonObject stateRoot = ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);

    const QJsonObject remainingUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(remainingUi.size(), 1);
    QCOMPARE(remainingUi.value(QStringLiteral("themeName")).toString(), QStringLiteral("Dark"));
    QVERIFY(!primaryRoot.contains(QStringLiteral("systemProxySnapshot")));
    QVERIFY(!stateRoot.contains(QStringLiteral("systemProxySnapshot")));

    const QJsonObject stateUi = stateRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(stateUi.size(), 6);
    QCOMPARE(stateUi.value(QStringLiteral("activeLocationGroupId")).toString(), QStringLiteral("US"));

    const QJsonArray serverStates = stateRoot.value(QStringLiteral("serverStates")).toArray();
    QCOMPARE(serverStates.size(), 1);
    QCOMPARE(serverStates.at(0).toObject().value(QStringLiteral("testResult")).toString(),
             QStringLiteral("88ms"));
    QVERIFY(!serverStates.at(0).toObject().contains(QStringLiteral("favorite")));
}

void ConfigBackupStateDocumentTests::writeJsonObjectNamesTheFileAndTheStepThatFailed()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    // A path whose parent directory does not exist: QSaveFile cannot create its temporary file,
    // so the write fails at the open step rather than the write or commit step.
    const QString missingParentPath = QDir(directory.path()).filePath(QStringLiteral("no-such-dir/state.json"));

    QJsonObject root;
    root.insert(QStringLiteral("ui"), QJsonObject{});
    const OperationResult result = ConfigBackupStateDocument::writeJsonObject(missingParentPath, root);

    // The caller cannot act on a bare false: it needs to know which file failed and at which step,
    // otherwise the user is told only that "the backup could not be written".
    QVERIFY(!result.success);
    QVERIFY(result.message.contains(QStringLiteral("Failed to open")));
    QVERIFY(result.message.contains(QDir::toNativeSeparators(missingParentPath)));
}

QTEST_MAIN(ConfigBackupStateDocumentTests)

#include "ConfigBackupStateDocumentTests.moc"
