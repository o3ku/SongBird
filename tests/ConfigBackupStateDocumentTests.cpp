#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "persistence/JsonConfigRepository.h"
#include "services/ConfigBackupService.h"
#include "services/ConfigBackupStateDocument.h"

class ConfigBackupStateDocumentTests : public QObject {
    Q_OBJECT

private slots:
    void stateConfigPathUsesPrimaryBaseName();
    void mergeStateIntoPrimaryCopiesUiAndMatchingServerState();
    void extractStateFromMergedRootRemovesStateOnlyFields();
    void backupRoundTripPreservesEveryStateField();
    void writeJsonObjectNamesTheFileAndTheStepThatFailed();
    void restoreRejectsEmptyBackup();
    void identicalBackupDoesNotConsumeRotationSlot();
    void restoreWritesThroughRepository();
    void restoreIgnoresAndCleansStagingResidue();
    void restoreBackupWithoutStatePreservesCurrentState();
    void mergedStateDocumentCombinesUserAndRuntimeFiles();
};

void ConfigBackupStateDocumentTests::stateConfigPathUsesPrimaryBaseName()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    QCOMPARE(
        ConfigBackupStateDocument::stateConfigPathFor(configPath),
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

    // The whole state document survives, including fields no whitelist
    // knows about yet.
    QCOMPARE(restoredState, stateRoot);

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
