#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "common/AppDataMigration.h"

namespace {

void writeFile(const QString& path, const QString& contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text), qPrintable(path));
    file.write(contents.toUtf8());
    file.close();
}

QString readAll(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QString pathIn(const QString& directory, const QString& name)
{
    return QDir(directory).filePath(name);
}

} // namespace

class AppDataMigrationTests : public QObject {
    Q_OBJECT

private slots:
    void movesLogsAndShutdownRecordAndRemovesLegacyDirectory();
    void keepsConflictingFileUnderLegacyNameInsteadOfOverwriting();
    void leavesUnknownFilesAndNonEmptyLegacyDirectoryAlone();
    void secondRunIsANoOp();
    void missingLegacyDirectoryIsANoOp();
    void sameDirectoryIsANoOp();
};

void AppDataMigrationTests::movesLogsAndShutdownRecordAndRemovesLegacyDirectory()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString legacy = pathIn(root.path(), QStringLiteral("SongBird/SongBird"));
    const QString current = pathIn(root.path(), QStringLiteral("SongBird"));
    writeFile(pathIn(legacy, QStringLiteral("logs/songbird-2026-12-23.000.log")), QStringLiteral("a"));
    writeFile(pathIn(legacy, QStringLiteral("logs/songbird-2026-12-23.001.log")), QStringLiteral("b"));
    writeFile(pathIn(legacy, QStringLiteral("shutdown-hang.log")), QStringLiteral("hang"));

    const AppDataMigration::Result result =
        AppDataMigration::migrateLegacyAppData(legacy, current);

    QCOMPARE(result.movedFiles, 3);
    QCOMPARE(result.keptConflicts, 0);
    QVERIFY(result.legacyDirectoryRemoved);
    QCOMPARE(readAll(pathIn(current, QStringLiteral("logs/songbird-2026-12-23.000.log"))), QStringLiteral("a"));
    QCOMPARE(readAll(pathIn(current, QStringLiteral("logs/songbird-2026-12-23.001.log"))), QStringLiteral("b"));
    QCOMPARE(readAll(pathIn(current, QStringLiteral("shutdown-hang.log"))), QStringLiteral("hang"));
    QVERIFY(!QFileInfo::exists(legacy));
}

void AppDataMigrationTests::keepsConflictingFileUnderLegacyNameInsteadOfOverwriting()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString legacy = pathIn(root.path(), QStringLiteral("legacy"));
    const QString current = pathIn(root.path(), QStringLiteral("current"));
    writeFile(pathIn(legacy, QStringLiteral("logs/songbird-2026-12-23.000.log")), QStringLiteral("old"));
    writeFile(pathIn(current, QStringLiteral("logs/songbird-2026-12-23.000.log")), QStringLiteral("new"));

    const AppDataMigration::Result result =
        AppDataMigration::migrateLegacyAppData(legacy, current);

    QCOMPARE(result.movedFiles, 1);
    QCOMPARE(result.keptConflicts, 1);
    // The current file is untouched and the legacy content survives beside it
    // under a dated name -- downgrading and re-upgrading must never lose either.
    QCOMPARE(readAll(pathIn(current, QStringLiteral("logs/songbird-2026-12-23.000.log"))), QStringLiteral("new"));
    const QStringList names = QDir(pathIn(current, QStringLiteral("logs"))).entryList(QDir::Files);
    QCOMPARE(names.size(), 2);
    bool foundLegacyCopy = false;
    for (const QString& name : names) {
        if (name.contains(QStringLiteral(".legacy-"))) {
            foundLegacyCopy = readAll(pathIn(pathIn(current, QStringLiteral("logs")), name))
                == QStringLiteral("old");
        }
    }
    QVERIFY(foundLegacyCopy);
}

void AppDataMigrationTests::leavesUnknownFilesAndNonEmptyLegacyDirectoryAlone()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString legacy = pathIn(root.path(), QStringLiteral("legacy"));
    const QString current = pathIn(root.path(), QStringLiteral("current"));
    writeFile(pathIn(legacy, QStringLiteral("logs/songbird-2026-12-23.000.log")), QStringLiteral("a"));
    writeFile(pathIn(legacy, QStringLiteral("something-else.txt")), QStringLiteral("keep"));

    const AppDataMigration::Result result =
        AppDataMigration::migrateLegacyAppData(legacy, current);

    QCOMPARE(result.movedFiles, 1);
    QVERIFY(!result.legacyDirectoryRemoved);
    QCOMPARE(readAll(pathIn(legacy, QStringLiteral("something-else.txt"))), QStringLiteral("keep"));
}

void AppDataMigrationTests::secondRunIsANoOp()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString legacy = pathIn(root.path(), QStringLiteral("legacy"));
    const QString current = pathIn(root.path(), QStringLiteral("current"));
    writeFile(pathIn(legacy, QStringLiteral("logs/songbird-2026-12-23.000.log")), QStringLiteral("a"));

    AppDataMigration::migrateLegacyAppData(legacy, current);
    const AppDataMigration::Result second =
        AppDataMigration::migrateLegacyAppData(legacy, current);

    QCOMPARE(second.movedFiles, 0);
    QCOMPARE(readAll(pathIn(current, QStringLiteral("logs/songbird-2026-12-23.000.log"))), QStringLiteral("a"));
}

void AppDataMigrationTests::missingLegacyDirectoryIsANoOp()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const AppDataMigration::Result result = AppDataMigration::migrateLegacyAppData(
        pathIn(root.path(), QStringLiteral("absent")),
        pathIn(root.path(), QStringLiteral("current")));
    QCOMPARE(result.movedFiles, 0);
    QVERIFY(!result.legacyDirectoryRemoved);
}

void AppDataMigrationTests::sameDirectoryIsANoOp()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    writeFile(pathIn(root.path(), QStringLiteral("logs/songbird-2026-12-23.000.log")), QStringLiteral("a"));

    const AppDataMigration::Result result =
        AppDataMigration::migrateLegacyAppData(root.path(), root.path());

    QCOMPARE(result.movedFiles, 0);
    QCOMPARE(readAll(pathIn(root.path(), QStringLiteral("logs/songbird-2026-12-23.000.log"))), QStringLiteral("a"));
}

QTEST_MAIN(AppDataMigrationTests)
#include "AppDataMigrationTests.moc"
