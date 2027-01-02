#include <QtTest>

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "app/ConfigPathResolver.h"
#include "common/JsonThreeWayMerge.h"
#include "domain/models/Config.h"
#include "domain/models/VmessItem.h"
#include "persistence/JsonConfigRepository.h"
#include "common/CoreLogAggregator.h"
#include "common/SystemProxySnapshot.h"
#include "persistence/JsonConfigSerialization.h"

namespace {

QJsonObject json(const char* text)
{
    return QJsonDocument::fromJson(QByteArray(text)).object();
}

} // namespace

class JsonThreeWayMergeTests : public QObject {
    Q_OBJECT

private slots:
    void disjointKeyChangesBothSurvive();
    void unchangedSideLosesToChangedSide();
    void identifiedArrayMergesPerElement();
    void arrayDeletionWinsOverModification();
    void trueConflictResolvesToSaver();
    void repositorySaveMergesConcurrentWriters();
    void ensureConfigArgumentPinsResolvedPath();
    void allowInsecureDefaultMigrationPreservesExistingConfig();
    void aggregatorFlushAllEmitsOpenWindowSummary();
    void snapshotSelfReferenceMatchesEndpointExactly();
};

void JsonThreeWayMergeTests::disjointKeyChangesBothSurvive()
{
    // The subscription-worker-versus-UI case: one side replaced the server
    // list, the other changed a setting. Whole-document save used to revert
    // whichever landed first.
    const QJsonObject base = json(R"({"servers":[],"localPort":1080})");
    const QJsonObject ours = json(R"({"servers":[{"indexId":"a"}],"localPort":1080})");
    const QJsonObject theirs = json(R"({"servers":[],"localPort":2080})");

    const QJsonObject merged = JsonThreeWayMerge::mergeDocument(base, ours, theirs);
    QCOMPARE(merged.value(QStringLiteral("localPort")).toInt(), 2080);
    QCOMPARE(merged.value(QStringLiteral("servers")).toArray().size(), 1);
}

void JsonThreeWayMergeTests::unchangedSideLosesToChangedSide()
{
    const QJsonObject base = json(R"({"a":1,"b":2})");
    QCOMPARE(JsonThreeWayMerge::mergeDocument(base, base, json(R"({"a":9,"b":2})"))
                 .value(QStringLiteral("a")).toInt(), 9);
    QCOMPARE(JsonThreeWayMerge::mergeDocument(base, json(R"({"a":7,"b":2})"), base)
                 .value(QStringLiteral("a")).toInt(), 7);
    // Deleted by one side, untouched by the other: deleted.
    QVERIFY(!JsonThreeWayMerge::mergeDocument(base, json(R"({"b":2})"), base)
                 .contains(QStringLiteral("a")));
    // Deleted by one side, modified by the other: modification kept.
    QCOMPARE(JsonThreeWayMerge::mergeDocument(base, json(R"({"b":2})"), json(R"({"a":5,"b":2})"))
                 .value(QStringLiteral("a")).toInt(), 5);
}

void JsonThreeWayMergeTests::identifiedArrayMergesPerElement()
{
    const QJsonObject base = json(
        R"({"servers":[{"indexId":"a","favorite":false},{"indexId":"b"}]})");
    // Ours refreshed the subscription: b replaced by c.
    const QJsonObject ours = json(
        R"({"servers":[{"indexId":"a","favorite":false},{"indexId":"c"}]})");
    // Theirs favourited a and added a manual server d.
    const QJsonObject theirs = json(
        R"({"servers":[{"indexId":"a","favorite":true},{"indexId":"b"},{"indexId":"d"}]})");

    const QJsonArray servers = JsonThreeWayMerge::mergeDocument(base, ours, theirs)
        .value(QStringLiteral("servers")).toArray();
    QCOMPARE(servers.size(), 3);
    QCOMPARE(servers.at(0).toObject().value(QStringLiteral("indexId")).toString(), QStringLiteral("a"));
    QVERIFY(servers.at(0).toObject().value(QStringLiteral("favorite")).toBool());
    QCOMPARE(servers.at(1).toObject().value(QStringLiteral("indexId")).toString(), QStringLiteral("c"));
    QCOMPARE(servers.at(2).toObject().value(QStringLiteral("indexId")).toString(), QStringLiteral("d"));
}

void JsonThreeWayMergeTests::arrayDeletionWinsOverModification()
{
    const QJsonObject base = json(R"({"servers":[{"indexId":"a","favorite":false}]})");
    const QJsonObject ours = json(R"({"servers":[]})");
    const QJsonObject theirs = json(R"({"servers":[{"indexId":"a","favorite":true}]})");
    QVERIFY(JsonThreeWayMerge::mergeDocument(base, ours, theirs)
                .value(QStringLiteral("servers")).toArray().isEmpty());
}

void JsonThreeWayMergeTests::trueConflictResolvesToSaver()
{
    const QJsonObject merged = JsonThreeWayMerge::mergeDocument(
        json(R"({"localPort":1080})"),
        json(R"({"localPort":3080})"),
        json(R"({"localPort":2080})"));
    QCOMPARE(merged.value(QStringLiteral("localPort")).toInt(), 3080);
}

void JsonThreeWayMergeTests::repositorySaveMergesConcurrentWriters()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));
    const QString runtimeDirectory = QDir(directory.path()).filePath(QStringLiteral("runtime"));

    VmessItem first;
    first.indexId = QStringLiteral("first");
    first.remarks = QStringLiteral("First");
    Config initial;
    initial.collection().servers.append(first);
    JsonConfigRepository seed(configPath, runtimeDirectory);
    QVERIFY(seed.save(initial));

    // Two snapshots of the same file, as the UI thread and a background
    // subscription worker hold them.
    JsonConfigRepository worker(configPath, runtimeDirectory);
    JsonConfigRepository ui(configPath, runtimeDirectory);
    Config workerConfig = worker.load();
    Config uiConfig = ui.load();
    QVERIFY(worker.lastLoadError().isEmpty());
    QVERIFY(ui.lastLoadError().isEmpty());

    VmessItem second;
    second.indexId = QStringLiteral("second");
    second.remarks = QStringLiteral("Second");
    workerConfig.collection().servers.append(second);
    QVERIFY(worker.save(workerConfig));

    uiConfig.currentIndexId = QStringLiteral("first");
    QVERIFY(ui.save(uiConfig));

    JsonConfigRepository verify(configPath, runtimeDirectory);
    const Config reloaded = verify.load();
    QCOMPARE(reloaded.collection().servers.size(), 2);
    QCOMPARE(reloaded.currentIndexId, QStringLiteral("first"));
}

void JsonThreeWayMergeTests::ensureConfigArgumentPinsResolvedPath()
{
    const QStringList pinned = ensureConfigArgument(
        QStringList{QStringLiteral("--start-hidden")}, QStringLiteral("D:/data/songbird.json"));
    QVERIFY(pinned.contains(QStringLiteral("--config=D:/data/songbird.json")));

    const QStringList explicitConfig = ensureConfigArgument(
        QStringList{QStringLiteral("--config"), QStringLiteral("other.json")},
        QStringLiteral("D:/data/songbird.json"));
    QCOMPARE(explicitConfig.size(), 2);

    QCOMPARE(ensureConfigArgument(QStringList{}, QString()).size(), 0);

    // A default instance pins the marker alongside the path, so the
    // relaunched process stays the default instance even from a working
    // directory where the pinned path is not the default. The marker is
    // added exactly once, and also when the user passed --config
    // themselves naming the default file.
    const QStringList pinnedDefault = ensureConfigArgument(
        QStringList{QStringLiteral("--start-hidden")},
        QStringLiteral("D:/data/songbird.json"),
        true);
    QVERIFY(pinnedDefault.contains(QStringLiteral("--config=D:/data/songbird.json")));
    QCOMPARE(pinnedDefault.count(AppPaths::configIsDefaultArgument()), 1);
    QCOMPARE(
        ensureConfigArgument(pinnedDefault, QStringLiteral("D:/data/songbird.json"), true)
            .count(AppPaths::configIsDefaultArgument()),
        1);

    const QStringList explicitDefault = ensureConfigArgument(
        QStringList{QStringLiteral("--config"), QStringLiteral("songbird.json")},
        QStringLiteral("D:/data/songbird.json"),
        true);
    QCOMPARE(explicitDefault.size(), 3);
    QVERIFY(explicitDefault.contains(AppPaths::configIsDefaultArgument()));

    // A non-default instance never carries the marker: a stale one from an
    // earlier relaunch is stripped rather than left to claim the default
    // runtime directory for a --config instance.
    const QStringList pinnedNonDefault = ensureConfigArgument(
        QStringList{AppPaths::configIsDefaultArgument()},
        QStringLiteral("D:/data/custom.json"),
        false);
    QVERIFY(!pinnedNonDefault.contains(AppPaths::configIsDefaultArgument()));
    QVERIFY(pinnedNonDefault.contains(QStringLiteral("--config=D:/data/custom.json")));
}

void JsonThreeWayMergeTests::allowInsecureDefaultMigrationPreservesExistingConfig()
{
    // Pre-schema-8 file without the key: written under the old
    // on-by-default rule, so it still means true.
    const Config legacy = JsonConfigSerialization::parseConfig(
        json(R"({"schemaVersion":7,"servers":[]})"));
    QVERIFY(legacy.dns().defaultAllowInsecure);

    // Saving it writes the value explicitly at schema 8, so the behaviour
    // is pinned rather than re-derived on every load.
    QJsonObject written;
    JsonConfigSerialization::applyConfig(written, legacy);
    QCOMPARE(written.value(QStringLiteral("schemaVersion")).toInt(), 8);
    QVERIFY(written.value(QStringLiteral("defaultAllowInsecure")).toBool());
    QVERIFY(JsonConfigSerialization::parseConfig(written).dns().defaultAllowInsecure);

    // Fresh and schema-8 files without the key default to verifying.
    QVERIFY(!JsonConfigSerialization::parseConfig(QJsonObject()).dns().defaultAllowInsecure);
    QVERIFY(!JsonConfigSerialization::parseConfig(
        json(R"({"schemaVersion":8})"))
        .dns().defaultAllowInsecure);

    // An explicit value always wins, whatever the schema.
    QVERIFY(!JsonConfigSerialization::parseConfig(
        json(R"({"schemaVersion":7,"defaultAllowInsecure":false})"))
        .dns().defaultAllowInsecure);
    QVERIFY(JsonConfigSerialization::parseConfig(
        json(R"({"schemaVersion":8,"defaultAllowInsecure":true})"))
        .dns().defaultAllowInsecure);
}

void JsonThreeWayMergeTests::aggregatorFlushAllEmitsOpenWindowSummary()
{
    CoreLogAggregator aggregator;
    for (int i = 0; i < 10; ++i) {
        aggregator.offer(QStringLiteral("core"),
            QStringLiteral("dial tcp 1.2.3.4:443: i/o timeout"), LogSeverity::Error);
    }
    const QList<CoreLogAggregator::Emission> flushed = aggregator.flushAll();
    QCOMPARE(flushed.size(), 1);
    // Default window: only the first occurrence passes verbatim.
    QCOMPARE(flushed.constFirst().suppressedCount, 9);
    QVERIFY(aggregator.flushAll().isEmpty());
}

void JsonThreeWayMergeTests::snapshotSelfReferenceMatchesEndpointExactly()
{
    SystemProxySnapshot snapshot;
    snapshot.valid = true;
    snapshot.enabled = true;
    // Another client's endpoint that merely contains ours as a substring
    // must survive sanitization untouched.
    snapshot.server = QStringLiteral("http=127.0.0.1:10808;https=127.0.0.1:10808");
    QVERIFY(sanitizeSelfReferentialSnapshot(snapshot, QStringLiteral("127.0.0.1:1080"))
        .enabled);
    // Our exact endpoint, bare or per-scheme, is self-referential.
    QVERIFY(!sanitizeSelfReferentialSnapshot(snapshot, QStringLiteral("127.0.0.1:10808"))
        .enabled);
    snapshot.server = QStringLiteral("127.0.0.1:10808");
    QVERIFY(!sanitizeSelfReferentialSnapshot(snapshot, QStringLiteral("127.0.0.1:10808"))
        .enabled);
}

QTEST_MAIN(JsonThreeWayMergeTests)
#include "JsonThreeWayMergeTests.moc"
