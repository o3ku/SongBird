#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "persistence/JsonConfigRepository.h"
#include "services/ConfigBackupService.h"
#include "common/AppPaths.h"
#include "services/ConfigBackupStateDocument.h"

class ConfigBackupStateDocumentTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void stateConfigPathUsesPrimaryBaseName();
    void stateConfigPathDefaultsBesidePrimary();
    void stateConfigPathFallsBackBesidePrimaryWithoutLocalDataDirectory();
    void mergeStateIntoPrimaryCopiesUiAndMatchingServerState();
    void extractStateFromMergedRootRemovesStateOnlyFields();
    void backupRoundTripPreservesEveryStateField();
    void restoreRejectsEmptyBackup();
    void identicalBackupDoesNotConsumeRotationSlot();
    void rotationHonoursConfiguredKeepCount();
    void restoreWritesThroughRepository();
    void restoreIgnoresAndCleansStagingResidue();
    void restoreBackupWithoutStatePreservesCurrentState();
    void mergedStateDocumentCombinesUserAndRuntimeFiles();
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

void ConfigBackupStateDocumentTests::stateConfigPathDefaultsBesidePrimary()
{
    // The user state file (ui preferences, favorite, locationOverride) is
    // hand-made data and travels with the portable config, so the default
    // is beside the primary; only runtime/machine state (snapshots,
    // testResult) lives in the local runtime directory.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    const QString statePath = ConfigBackupStateDocument::stateConfigPathFor(configPath);
    QCOMPARE(statePath,
             QDir(directory.path()).filePath(QStringLiteral("songbird.state.json")));
}

void ConfigBackupStateDocumentTests::stateConfigPathFallsBackBesidePrimaryWithoutLocalDataDirectory()
{
    // An explicit empty directory is the default: beside the primary config.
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

    stateUi.insert(QStringLiteral("mainSelectedSubscriptionId"), QStringLiteral("sub-1"));

    QJsonObject serverState;
    serverState.insert(QStringLiteral("indexId"), QStringLiteral("server-b"));
    serverState.insert(QStringLiteral("testResult"), QStringLiteral("42ms"));
    serverState.insert(QStringLiteral("favorite"), true);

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
    // Volatile state stays out of both copies: the selected tab is a
    // where-you-left-off marker and testResult a stale measurement, and
    // carrying either makes every startup backup differ from the last.
    QVERIFY(!mergedUi.contains(QStringLiteral("mainSelectedSubscriptionId")));
    const QJsonObject embedded =
        primaryRoot.value(QStringLiteral("_songbirdStateDocument")).toObject();
    QVERIFY(!embedded.value(QStringLiteral("ui")).toObject()
                 .contains(QStringLiteral("mainSelectedSubscriptionId")));
    const QJsonArray embeddedStates = embedded.value(QStringLiteral("serverStates")).toArray();
    QCOMPARE(embeddedStates.size(), 1);
    QVERIFY(!embeddedStates.at(0).toObject().contains(QStringLiteral("testResult")));
    QCOMPARE(embeddedStates.at(0).toObject().value(QStringLiteral("favorite")).toBool(), true);

    const QJsonArray mergedServers = primaryRoot.value(QStringLiteral("servers")).toArray();
    QVERIFY(!mergedServers.at(0).toObject().contains(QStringLiteral("testResult")));
    QVERIFY(!mergedServers.at(1).toObject().contains(QStringLiteral("testResult")));
    QCOMPARE(mergedServers.at(1).toObject().value(QStringLiteral("favorite")).toBool(), true);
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
    QVERIFY(stateUi.value(QStringLiteral("mainColumnWidths")).isObject());
    // A backup that already contains session state or a snapshot does not import them:
    // they are stripped from the primary document and never reach the state root.
    // Volatile fields an older backup carries (window position, testResult)
    // are stripped the same way instead of being restored stale.
    QVERIFY(!stateUi.contains(QStringLiteral("mainLocationX")));
    QVERIFY(!stateUi.contains(QStringLiteral("mainProxyEnabled")));
    QVERIFY(!stateUi.contains(QStringLiteral("activeLocationGroupId")));
    QVERIFY(!stateRoot.contains(QStringLiteral("systemProxySnapshot")));

    const QJsonObject restoredServer = primaryRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QVERIFY(!restoredServer.contains(QStringLiteral("testResult")));

    QVERIFY(!stateRoot.contains(QStringLiteral("serverStates")));
}

void ConfigBackupStateDocumentTests::mergeExtractRoundTripsPortableStateFields()
{
    // Every portable field the state file writes must survive backup -> restore: favorite,
    // locationOverride and six ui keys used to be dropped on the way through the merged
    // backup document. The snapshot, the session keys and the volatile fields are the
    // deliberate exceptions -- they describe this machine's live session or where the
    // user left off and must not travel -- so the state root below carries them too and
    // expects them left behind.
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
    // Volatile fields do not travel either: window position, selections,
    // panel splits and prompt flags change on ordinary use.
    for (const QString& key : {QStringLiteral("mainLocationX"), QStringLiteral("mainLocationY"),
                               QStringLiteral("mainSelectedSubscriptionId"),
                               QStringLiteral("mainSelectedLocationId"),
                               QStringLiteral("settingsRoutingRuleTabKey"),
                               QStringLiteral("mainServerLogSplitPercent"),
                               QStringLiteral("mainServerQrSplitPercent"),
                               QStringLiteral("mainQrPreviewVisible"),
                               QStringLiteral("coreSetupPromptShown"),
                               QStringLiteral("udpRelayNoticeShown")}) {
        expectedUi.remove(key);
    }
    expectedStateRoot.insert(QStringLiteral("ui"), expectedUi);
    QJsonObject expectedServerState =
        expectedStateRoot.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    expectedServerState.remove(QStringLiteral("testResult"));
    expectedStateRoot.insert(QStringLiteral("serverStates"), QJsonArray{expectedServerState});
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
    // Only the preference switches are recovered; the selection and the
    // prompt flags an older backup merged are volatile and dropped.
    QCOMPARE(stateUi.size(), 2);
    QCOMPARE(stateUi.value(QStringLiteral("mainGroupByLocation")).toBool(), true);
    QCOMPARE(stateUi.value(QStringLiteral("autoSwitchInGroup")).toBool(), true);
    QVERIFY(!stateUi.contains(QStringLiteral("activeLocationGroupId")));

    // The stale measurement is not restored, and with nothing else in the
    // entry there is no server state to hand back.
    QVERIFY(!stateRoot.contains(QStringLiteral("serverStates")));
}

void ConfigBackupStateDocumentTests::backupRoundTripPreservesEveryStateField()
{
    QJsonObject server;
    server.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    server.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));

    QJsonObject primaryRoot;
    QJsonObject primaryUi;
    primaryUi.insert(QStringLiteral("theme"), QStringLiteral("dark"));
    primaryRoot.insert(QStringLiteral("ui"), primaryUi);
    primaryRoot.insert(QStringLiteral("servers"), QJsonArray{server});

    QJsonObject stateUi;
    stateUi.insert(QStringLiteral("mainGroupByLocation"), true);
    stateUi.insert(QStringLiteral("terminalProxyEnabled"), true);
    stateUi.insert(QStringLiteral("someFutureSwitch"), true);

    QJsonObject serverState;
    serverState.insert(QStringLiteral("indexId"), QStringLiteral("server-a"));
    serverState.insert(QStringLiteral("testResult"), QStringLiteral("42ms"));
    serverState.insert(QStringLiteral("favorite"), true);
    serverState.insert(QStringLiteral("locationOverride"), QStringLiteral("JP"));

    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("enabled"), true);

    QJsonObject stateRoot;
    stateRoot.insert(QStringLiteral("ui"), stateUi);
    stateRoot.insert(QStringLiteral("serverStates"), QJsonArray{serverState});
    stateRoot.insert(QStringLiteral("systemProxySnapshot"), snapshot);
    stateRoot.insert(QStringLiteral("terminalProxySnapshot"), snapshot);

    ConfigBackupStateDocument::mergeStateIntoPrimary(primaryRoot, stateRoot);
    const QJsonObject restoredState =
        ConfigBackupStateDocument::extractStateFromMergedRoot(primaryRoot);

    // The whole portable state document survives, including fields no
    // whitelist knows about yet. The deliberate exceptions are the two
    // session snapshots (system proxy and terminal proxy), which captured
    // this machine's live session so neither travels in a backup (restore
    // preserves the current ones), and testResult, a stale measurement.
    QJsonObject expectedState = stateRoot;
    expectedState.remove(QStringLiteral("systemProxySnapshot"));
    expectedState.remove(QStringLiteral("terminalProxySnapshot"));
    QJsonObject expectedServerState =
        expectedState.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    expectedServerState.remove(QStringLiteral("testResult"));
    expectedState.insert(QStringLiteral("serverStates"), QJsonArray{expectedServerState});
    QCOMPARE(restoredState, expectedState);
    QVERIFY(!primaryRoot.contains(QStringLiteral("systemProxySnapshot")));

    // And nothing state-only lingers in the restored primary config.
    QVERIFY(!primaryRoot.contains(QStringLiteral("_songbirdStateDocument")));
    const QJsonObject remainingUi = primaryRoot.value(QStringLiteral("ui")).toObject();
    QCOMPARE(remainingUi.size(), 1);
    QCOMPARE(remainingUi.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
    const QJsonObject restoredServer =
        primaryRoot.value(QStringLiteral("servers")).toArray().at(0).toObject();
    QVERIFY(!restoredServer.contains(QStringLiteral("testResult")));
    QVERIFY(!restoredServer.contains(QStringLiteral("favorite")));
    QVERIFY(!restoredServer.contains(QStringLiteral("locationOverride")));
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

namespace {
bool writeTextFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Text) && file.write(content) == content.size();
}
QByteArray readTextFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly | QIODevice::Text) ? file.readAll() : QByteArray();
}
} // namespace

void ConfigBackupStateDocumentTests::restoreRejectsEmptyBackup()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    const QByteArray existing = "{\"servers\":[{\"indexId\":\"keep-me\"}]}";
    QVERIFY(writeTextFile(configPath, existing));
    const QString backupPath = QDir(directory.path()).filePath(QStringLiteral("empty.json"));
    QVERIFY(writeTextFile(backupPath, "{}"));

    ConfigBackupService service(configPath);
    const OperationResult result = service.restoreFromPath(backupPath);
    QVERIFY(!result.success);
    QCOMPARE(readTextFile(configPath), existing);
}

void ConfigBackupStateDocumentTests::identicalBackupDoesNotConsumeRotationSlot()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QVERIFY(writeTextFile(configPath, "{\"servers\":[{\"indexId\":\"a\"}]}"));

    ConfigBackupService service(configPath);
    QVERIFY(service.backupCurrentConfig(Config()).success);
    QVERIFY(service.backupCurrentConfig(Config()).success);
    QVERIFY(service.backupCurrentConfig(Config()).success);

    const QFileInfoList backups = QDir(service.backupDirectoryPath()).entryInfoList(
        QStringList{QStringLiteral("songbird_*.json")}, QDir::Files);
    QCOMPARE(backups.size(), 1);
}

void ConfigBackupStateDocumentTests::rotationHonoursConfiguredKeepCount()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QVERIFY(writeTextFile(configPath, "{\"servers\":[{\"indexId\":\"a\"}]}"));

    ConfigBackupService service(configPath);
    QVERIFY(service.backupCurrentConfig(Config()).success);

    // Four older backups from earlier sessions.
    for (int i = 0; i < 4; ++i) {
        const QString oldPath = QDir(service.backupDirectoryPath()).filePath(
            QStringLiteral("songbird_2020010%1_000000.json").arg(i + 1));
        QVERIFY(writeTextFile(oldPath, "{\"servers\":[{\"indexId\":\"old\"}]}"));
        QFile oldFile(oldPath);
        QVERIFY(oldFile.open(QIODevice::ReadWrite));
        QVERIFY(oldFile.setFileTime(
            QDateTime(QDate(2020, 1, i + 1), QTime(0, 0)), QFileDevice::FileModificationTime));
    }

    // Lowering the keep-count prunes on the next backup attempt, even when
    // the content is unchanged and no new file is written.
    Config config;
    config.ui().autoBackupCount = 2;
    QVERIFY(service.backupCurrentConfig(config).success);

    const QFileInfoList backups = QDir(service.backupDirectoryPath()).entryInfoList(
        QStringList{QStringLiteral("songbird_*.json")}, QDir::Files);
    QCOMPARE(backups.size(), 2);
}

void ConfigBackupStateDocumentTests::restoreWritesThroughRepository()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QVERIFY(writeTextFile(configPath, "{\"servers\":[{\"indexId\":\"old\"}]}"));
    const QString backupPath = QDir(directory.path()).filePath(QStringLiteral("backup.json"));
    QVERIFY(writeTextFile(backupPath,
        "{\"servers\":[{\"indexId\":\"restored\",\"address\":\"127.0.0.1\",\"port\":443}]}"));

    ConfigBackupService service(configPath);
    const OperationResult result = service.restoreFromPath(backupPath);
    QVERIFY2(result.success, qPrintable(result.message));
    QVERIFY(readTextFile(configPath).contains("restored"));
    QVERIFY(!QFileInfo::exists(
        QDir(directory.path()).filePath(QStringLiteral(".songbird-restore-staging.json"))));
}

void ConfigBackupStateDocumentTests::restoreIgnoresAndCleansStagingResidue()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QVERIFY(writeTextFile(configPath, "{\"servers\":[{\"indexId\":\"old\"}]}"));
    const QString backupPath = QDir(directory.path()).filePath(QStringLiteral("backup.json"));
    QVERIFY(writeTextFile(backupPath,
        "{\"servers\":[{\"indexId\":\"restored\",\"address\":\"127.0.0.1\",\"port\":443}]}"));

    // Residue of a restore that died mid-staging under the old fixed
    // staging name, carrying state for the very server being restored.
    // The next restore must neither load it as its own staging state
    // nor leave it behind.
    const QString stagingPath = QDir(directory.path()).filePath(
        QStringLiteral(".songbird-restore-staging.json"));
    QVERIFY(writeTextFile(stagingPath, "{\"servers\":[{\"indexId\":\"residue\"}]}"));
    QVERIFY(writeTextFile(
        ConfigBackupStateDocument::stateConfigPathFor(stagingPath),
        "{\"ui\":{\"mainGroupByLocation\":true},"
        "\"serverStates\":[{\"indexId\":\"restored\",\"favorite\":true}]}"));
    QVERIFY(writeTextFile(
        ConfigBackupStateDocument::runtimeStateConfigPathFor(stagingPath, directory.path()),
        "{\"serverStates\":[{\"indexId\":\"restored\",\"testResult\":\"1 ms\"}]}"));

    ConfigBackupService service(configPath);
    const OperationResult result = service.restoreFromPath(backupPath);
    QVERIFY2(result.success, qPrintable(result.message));

    const QStringList residue = QDir(directory.path()).entryList(
        QStringList{QStringLiteral(".songbird-restore-staging*")},
        QDir::Files | QDir::Hidden);
    QVERIFY(residue.isEmpty());

    JsonConfigRepository repository(configPath);
    const Config restored = repository.load();
    QCOMPARE(restored.collection().servers.size(), 1);
    QCOMPARE(restored.collection().servers[0].indexId, QStringLiteral("restored"));
    QVERIFY(!restored.collection().servers[0].favorite);
    QVERIFY(restored.collection().servers[0].testResult.isEmpty());
    QVERIFY(!restored.ui().mainGroupByLocation);
    // The restore wrote through the real runtime directory; do not leave
    // this test's runtime state behind in it.
    QFile::remove(repository.runtimeStateConfigPath());
}

void ConfigBackupStateDocumentTests::restoreBackupWithoutStatePreservesCurrentState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QVERIFY(writeTextFile(configPath,
        "{\"servers\":[{\"indexId\":\"server-1\",\"address\":\"127.0.0.1\",\"port\":443}]}"));
    // Current state in the legacy whole-document form beside the config:
    // favorite, interface state, snapshot and test result in one file.
    QVERIFY(writeTextFile(
        ConfigBackupStateDocument::stateConfigPathFor(configPath),
        "{\"ui\":{\"mainGroupByLocation\":true},"
        "\"serverStates\":[{\"indexId\":\"server-1\",\"favorite\":true,"
        "\"testResult\":\"42 ms\"}],"
        "\"systemProxySnapshot\":{\"enabled\":true,\"server\":\"127.0.0.1:1111\"}}"));

    // A backup carrying no state at all says nothing about that state;
    // restoring it must not delete the current favorites, interface
    // state or snapshots along with the old primary config.
    const QString backupPath = QDir(directory.path()).filePath(QStringLiteral("backup.json"));
    QVERIFY(writeTextFile(backupPath,
        "{\"servers\":[{\"indexId\":\"server-1\",\"address\":\"127.0.0.2\",\"port\":8443}]}"));

    ConfigBackupService service(configPath);
    const OperationResult result = service.restoreFromPath(backupPath);
    QVERIFY2(result.success, qPrintable(result.message));

    JsonConfigRepository repository(configPath);
    const Config restored = repository.load();
    QCOMPARE(restored.collection().servers.size(), 1);
    QCOMPARE(restored.collection().servers[0].address, QStringLiteral("127.0.0.2"));
    QVERIFY(restored.collection().servers[0].favorite);
    QCOMPARE(restored.collection().servers[0].testResult, QStringLiteral("42 ms"));
    QVERIFY(restored.ui().mainGroupByLocation);
    QVERIFY(restored.systemProxySnapshot().valid);
    QCOMPARE(
        restored.systemProxySnapshot().server.value_or(QString()),
        QStringLiteral("127.0.0.1:1111"));
    QFile::remove(repository.runtimeStateConfigPath());
}

void ConfigBackupStateDocumentTests::mergedStateDocumentCombinesUserAndRuntimeFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    const QString runtimeDirectory = QDir(directory.path()).filePath(QStringLiteral("runtime"));
    QVERIFY(QDir().mkpath(runtimeDirectory));

    // User state beside the config, still carrying a legacy testResult;
    // runtime state in the runtime directory with the newer value.
    QJsonObject userRoot;
    userRoot.insert(QStringLiteral("ui"), QJsonObject{
        {QStringLiteral("mainGroupByLocation"), true}});
    userRoot.insert(QStringLiteral("serverStates"), QJsonArray{QJsonObject{
        {QStringLiteral("indexId"), QStringLiteral("server-1")},
        {QStringLiteral("favorite"), true},
        {QStringLiteral("testResult"), QStringLiteral("999 ms")}}});
    QVERIFY(ConfigBackupStateDocument::writeJsonObject(
        ConfigBackupStateDocument::stateConfigPathFor(configPath), userRoot).success);

    QJsonObject runtimeRoot;
    runtimeRoot.insert(QStringLiteral("serverStates"), QJsonArray{QJsonObject{
        {QStringLiteral("indexId"), QStringLiteral("server-1")},
        {QStringLiteral("testResult"), QStringLiteral("42 ms")}}});
    runtimeRoot.insert(QStringLiteral("systemProxySnapshot"), QJsonObject{
        {QStringLiteral("enabled"), true}});
    QVERIFY(ConfigBackupStateDocument::writeJsonObject(
        ConfigBackupStateDocument::runtimeStateConfigPathFor(configPath, runtimeDirectory),
        runtimeRoot).success);

    const QJsonObject merged = ConfigBackupStateDocument::mergedStateDocumentFor(
        configPath, runtimeDirectory);
    QVERIFY(merged.value(QStringLiteral("ui")).toObject()
                .value(QStringLiteral("mainGroupByLocation")).toBool());
    QVERIFY(merged.contains(QStringLiteral("systemProxySnapshot")));
    const QJsonObject serverState =
        merged.value(QStringLiteral("serverStates")).toArray().at(0).toObject();
    QVERIFY(serverState.value(QStringLiteral("favorite")).toBool());
    // The runtime document wins over the legacy copy in the user file.
    QCOMPARE(serverState.value(QStringLiteral("testResult")).toString(), QStringLiteral("42 ms"));
}

QTEST_MAIN(ConfigBackupStateDocumentTests)

#include "ConfigBackupStateDocumentTests.moc"
