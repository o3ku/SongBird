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
    void mergeExtractRoundTripsPortableStateFields();
    void preserveMachineLocalStateKeepsCurrentSnapshotAndSession();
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
    stateUi.insert(QStringLiteral("mainGroupByLocation"), true);
    stateUi.insert(QStringLiteral("mainProxyEnabled"), true);
    stateUi.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("JP"));
    stateUi.insert(QStringLiteral("pendingAppUpdateVersion"), QStringLiteral("v9.9.9"));
    stateUi.insert(QStringLiteral("pendingAppUpdateStartedAtMs"), 123456789);

    QJsonObject serverState;
    serverState.insert(QStringLiteral("indexId"), QStringLiteral("server-b"));
    serverState.insert(QStringLiteral("testResult"), QStringLiteral("42ms"));

    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("enabled"), true);
    snapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:8080"));

    QJsonObject stateRoot;
    stateRoot.insert(QStringLiteral("ui"), stateUi);
    stateRoot.insert(QStringLiteral("serverStates"), QJsonArray{serverState});
    stateRoot.insert(QStringLiteral("systemProxySnapshot"), snapshot);

    ConfigBackupStateDocument::mergeStateIntoPrimary(primaryRoot, stateRoot);

    const QJsonObject mergedUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(mergedUi.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
    QCOMPARE(mergedUi.value(QStringLiteral("mainGroupByLocation")).toBool(), true);
    // The session keys and the snapshot describe this machine's live session, not the
    // configuration: they never enter a backup, so a restore elsewhere cannot import them.
    QVERIFY(!mergedUi.contains(QStringLiteral("mainProxyEnabled")));
    QVERIFY(!mergedUi.contains(QStringLiteral("activeLocationGroupId")));
    QVERIFY(!mergedUi.contains(QStringLiteral("pendingAppUpdateVersion")));
    QVERIFY(!mergedUi.contains(QStringLiteral("pendingAppUpdateStartedAtMs")));
    QVERIFY(!primaryRoot.contains(QStringLiteral("systemProxySnapshot")));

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
    ui.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("JP"));
    ui.insert(QStringLiteral("pendingAppUpdateVersion"), QStringLiteral("v9.9.9"));
    ui.insert(QStringLiteral("pendingAppUpdateStartedAtMs"), 123456789);
    ui.insert(QStringLiteral("mainColumnWidths"), mainColumnWidths);

    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    server.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
    server.insert(QStringLiteral("testResult"), QStringLiteral("88ms"));

    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("enabled"), true);
    snapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:8080"));

    QJsonObject primaryRoot;
    primaryRoot.insert(QStringLiteral("ui"), ui);
    primaryRoot.insert(QStringLiteral("servers"), QJsonArray{server});
    primaryRoot.insert(QStringLiteral("systemProxySnapshot"), snapshot);

    const QJsonObject stateRoot = ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);

    const QJsonObject remainingUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(remainingUi.size(), 1);
    QCOMPARE(remainingUi.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
    QVERIFY(!primaryRoot.contains(QStringLiteral("systemProxySnapshot")));

    const QJsonObject stateUi = stateRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(stateUi.value(QStringLiteral("mainLocationX")).toInt(), 12);
    QVERIFY(stateUi.value(QStringLiteral("mainColumnWidths")).isObject());
    // A backup that already contains session state or a snapshot does not import them:
    // they are stripped from the primary document and never reach the state root.
    QVERIFY(!stateUi.contains(QStringLiteral("mainProxyEnabled")));
    QVERIFY(!stateUi.contains(QStringLiteral("activeLocationGroupId")));
    QVERIFY(!stateRoot.contains(QStringLiteral("systemProxySnapshot")));

    const QJsonObject restoredServer = primaryRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QVERIFY(!restoredServer.contains(QStringLiteral("testResult")));

    const QJsonArray serverStates = stateRoot.value(QStringLiteral("serverStates")).toArray();
    QCOMPARE(serverStates.size(), 1);
    QCOMPARE(
        serverStates.at(0).toObject().value(QStringLiteral("testResult")).toString(),
        QStringLiteral("88ms"));
}

void ConfigBackupStateDocumentTests::mergeExtractRoundTripsPortableStateFields()
{
    // Every portable field the state file writes must survive backup -> restore: favorite,
    // locationOverride and six ui keys used to be dropped on the way through the merged
    // backup document. The snapshot and the session keys are the deliberate exception --
    // they describe this machine's live session and must not travel -- so the state root
    // below carries them too and expects them left behind.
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
    QVERIFY(!primaryRoot.contains(QStringLiteral("systemProxySnapshot")));
    const QJsonObject mergedUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QVERIFY(!mergedUi.contains(QStringLiteral("activeLocationGroupId")));
    QVERIFY(!mergedUi.contains(QStringLiteral("mainProxyEnabled")));

    const QJsonObject extractedStateRoot =
        ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);

    QJsonObject expectedStateRoot = stateRoot;
    expectedStateRoot.remove(QStringLiteral("systemProxySnapshot"));
    QJsonObject expectedUi = expectedStateRoot.value(QStringLiteral("ui")).toObject();
    expectedUi.remove(QStringLiteral("activeLocationGroupId"));
    expectedUi.remove(QStringLiteral("mainProxyEnabled"));
    expectedStateRoot.insert(QStringLiteral("ui"), expectedUi);
    QCOMPARE(extractedStateRoot, expectedStateRoot);
    QCOMPARE(primaryRoot, originalPrimaryRoot);
}

void ConfigBackupStateDocumentTests::preserveMachineLocalStateKeepsCurrentSnapshotAndSession()
{
    // Restore replaces the state file wholesale and the backup carries no snapshot or
    // session state, so the current machine's values are carried into the restored state
    // document explicitly -- otherwise restoring any backup would destroy the captured
    // system proxy settings teardown needs.
    QJsonObject restoredUi;
    restoredUi.insert(QStringLiteral("mainGroupByLocation"), true);
    QJsonObject restoredStateRoot;
    restoredStateRoot.insert(QStringLiteral("ui"), restoredUi);

    QJsonObject currentUi;
    currentUi.insert(QStringLiteral("mainProxyEnabled"), true);
    currentUi.insert(QStringLiteral("activeLocationGroupId"), QStringLiteral("JP"));
    currentUi.insert(QStringLiteral("pendingAppUpdateVersion"), QStringLiteral("v9.9.9"));
    currentUi.insert(QStringLiteral("pendingAppUpdateStartedAtMs"), 123456789);
    currentUi.insert(QStringLiteral("mainGroupByLocation"), false);
    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("enabled"), true);
    snapshot.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1:8080"));
    QJsonObject currentStateRoot;
    currentStateRoot.insert(QStringLiteral("ui"), currentUi);
    currentStateRoot.insert(QStringLiteral("systemProxySnapshot"), snapshot);

    ConfigBackupStateDocument::preserveMachineLocalState(restoredStateRoot, currentStateRoot);

    QCOMPARE(restoredStateRoot.value(QStringLiteral("systemProxySnapshot")).toObject(), snapshot);
    const QJsonObject ui = restoredStateRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(ui.value(QStringLiteral("mainProxyEnabled")).toBool(), true);
    QCOMPARE(ui.value(QStringLiteral("activeLocationGroupId")).toString(), QStringLiteral("JP"));
    QCOMPARE(ui.value(QStringLiteral("pendingAppUpdateVersion")).toString(),
             QStringLiteral("v9.9.9"));
    QCOMPARE(ui.value(QStringLiteral("pendingAppUpdateStartedAtMs")).toInt(), 123456789);
    // Portable preferences come from the backup, not from the current machine.
    QCOMPARE(ui.value(QStringLiteral("mainGroupByLocation")).toBool(), true);

    // No current state (fresh machine): nothing is invented.
    QJsonObject emptyRestored;
    ConfigBackupStateDocument::preserveMachineLocalState(emptyRestored, QJsonObject{});
    QVERIFY(emptyRestored.isEmpty());
}

void ConfigBackupStateDocumentTests::extractStateFromMergedRootHandlesBackupsWrittenBeforeStateFieldsWereCarried()
{
    // A backup written by an older build: the portable ui keys it merged but never
    // extracted are still in the merged ui and are recovered into the state root, while
    // the fields it never carried (favorite, locationOverride) are simply absent -- the
    // restore proceeds without them instead of failing. The session key it merged is
    // stripped, not recovered: session state does not travel with a restore.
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
    QCOMPARE(stateUi.size(), 5);
    QVERIFY(!stateUi.contains(QStringLiteral("activeLocationGroupId")));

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
