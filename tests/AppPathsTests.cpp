#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

#include "common/AppPaths.h"

// The portable-mode contract: runtime state is machine-local, never beside the executable.
// A portable copy synced with OneDrive must not carry core.pid, generated core configs or the
// TUN config between machines, and the session state file must not travel either. These tests
// pin the locations, so a future change that puts runtime state back next to the exe -- or
// moves it to the roaming profile, which OneDrive also syncs -- goes red instead of shipping.
class AppPathsTests : public QObject {
    Q_OBJECT

private slots:
    void localDataDirectoryUsesLocalNotRoamingAppData();
    void runtimeDirectoryIsNotUnderApplicationDir();
    void runtimeDirectoryIsPerInstanceForNonDefaultConfig();
};

void AppPathsTests::localDataDirectoryUsesLocalNotRoamingAppData()
{
    // AppLocalDataLocation is %LOCALAPPDATA% on Windows: explicitly non-roaming, which is the
    // point -- AppDataLocation (%APPDATA%) roams with the user profile and would defeat the fix.
    // It also composes <organization>/<application> (or just <application> with no
    // organization name, as in this test binary), which with both names "SongBird" doubles
    // the level (Local/SongBird/SongBird). localDataDirectory() is the single level: the
    // platform local root -- AppLocalDataLocation with the composed levels stripped -- plus
    // a literal "SongBird". It deliberately does not preserve this process's application
    // level: production must land in Local/SongBird, and a test binary resolving to
    // Local/<test binary>/SongBird would pin a layout the app never uses. This case only
    // computes the path; it writes nothing there.
    const QString localBase =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation).trimmed();
    if (localBase.isEmpty()) {
        // No local directory on this platform: the documented fallback.
        QCOMPARE(AppPaths::localDataDirectory(), AppPaths::appDataDirectory());
        return;
    }
    // Strip lexically, mirroring the contract: QDir::cdUp() would fail on a
    // machine where the composed directory has never been created.
    QString expectedRoot = QDir::cleanPath(localBase);
    const int composedLevels =
        QCoreApplication::organizationName().trimmed().isEmpty() ? 1 : 2;
    for (int level = 0; level < composedLevels; ++level) {
        const int separator = expectedRoot.lastIndexOf(QLatin1Char('/'));
        QVERIFY(separator > 0);
        expectedRoot.truncate(separator);
    }
    QCOMPARE(AppPaths::localDataDirectory(),
             QDir(expectedRoot).filePath(QStringLiteral("SongBird")));
    const QString cleaned = QDir::cleanPath(AppPaths::localDataDirectory());
    QVERIFY2(cleaned.endsWith(QStringLiteral("SongBird")), qPrintable(cleaned));
    QVERIFY2(!cleaned.contains(QStringLiteral("SongBird/SongBird")), qPrintable(cleaned));
#ifdef Q_OS_WIN
    // The Local-vs-Roaming distinction only exists on Windows: on Linux and macOS Qt maps both
    // locations to the same directory, so this inequality cannot be asserted there.
    QVERIFY2(cleaned.contains(QStringLiteral("AppData/Local/SongBird")), qPrintable(cleaned));
    QVERIFY2(!cleaned.contains(QStringLiteral("AppData/Roaming")), qPrintable(cleaned));
    QVERIFY(AppPaths::localDataDirectory()
            != QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).trimmed());
#endif
}

void AppPathsTests::runtimeDirectoryIsNotUnderApplicationDir()
{
    const QString runtimeDirectory = AppPaths::runtimeDirectory();
    QVERIFY(!runtimeDirectory.isEmpty());
    QCOMPARE(runtimeDirectory,
             QDir(AppPaths::localDataDirectory()).filePath(QStringLiteral("runtime")));
    // The regression this exists for: runtime state must not live under the executable, where a
    // synced portable folder would carry it to every other machine.
    QVERIFY(!QDir::cleanPath(runtimeDirectory)
                 .startsWith(QDir::cleanPath(QCoreApplication::applicationDirPath())));
}

// Two --config instances run side by side, so each gets its own runtime
// subdirectory; the default instance (and a process that resolved no
// config at all) keeps the historical runtime directory byte for byte, so
// an existing install's core.pid, generated configs and runtime state stay
// exactly where they were recorded. Paths only -- nothing is written.
void AppPathsTests::runtimeDirectoryIsPerInstanceForNonDefaultConfig()
{
    const QString savedPath = AppPaths::resolvedConfigPath();
    const bool savedIsDefault = AppPaths::resolvedConfigIsDefault();
    const QString expectedRoot =
        QDir(AppPaths::localDataDirectory()).filePath(QStringLiteral("runtime"));
    if (AppPaths::localDataDirectory().trimmed().isEmpty()) {
        QVERIFY(AppPaths::runtimeRootDirectory().isEmpty());
        QVERIFY(AppPaths::runtimeDirectory().isEmpty());
        return;
    }

    // No config resolved: the default instance by definition.
    AppPaths::setResolvedConfigPath(QString());
    AppPaths::setResolvedConfigIsDefault(false);
    const QString noConfigKey = AppPaths::instanceKey();
    const QString noConfigRuntime = AppPaths::runtimeDirectory();
    const QString noConfigCoreLog =
        AppPaths::instanceCoreLogFilePath(QStringLiteral("singbox.log"));

    // The default config, including an explicit --config naming it.
    AppPaths::setResolvedConfigPath(QStringLiteral("/opt/songbird/songbird.json"));
    AppPaths::setResolvedConfigIsDefault(true);
    const QString defaultKey = AppPaths::instanceKey();
    const QString defaultRuntime = AppPaths::runtimeDirectory();
    const QString defaultCoreLog =
        AppPaths::instanceCoreLogFilePath(QStringLiteral("singbox.log"));

    // Two non-default configs with the same base name in different
    // directories -- the pair that used to collide on every runtime file.
    const QString configA = QStringLiteral("/tmp/instance-a/songbird.json");
    const QString configB = QStringLiteral("/tmp/instance-b/songbird.json");
    AppPaths::setResolvedConfigPath(configA);
    AppPaths::setResolvedConfigIsDefault(false);
    const QString keyA = AppPaths::instanceKey();
    const QString runtimeA = AppPaths::runtimeDirectory();
    const QString coreLogA =
        AppPaths::instanceCoreLogFilePath(QStringLiteral("singbox.log"));
    AppPaths::setResolvedConfigPath(configB);
    const QString keyB = AppPaths::instanceKey();
    const QString runtimeB = AppPaths::runtimeDirectory();

    // Restore before asserting, so a failure cannot leak the scoped state
    // into the next case.
    AppPaths::setResolvedConfigPath(savedPath);
    AppPaths::setResolvedConfigIsDefault(savedIsDefault);

    QCOMPARE(AppPaths::runtimeRootDirectory(), expectedRoot);
    QVERIFY(noConfigKey.isEmpty());
    QCOMPARE(noConfigRuntime, expectedRoot);
    QCOMPARE(noConfigCoreLog, QStringLiteral("singbox.log"));
    QVERIFY(defaultKey.isEmpty());
    QCOMPARE(defaultRuntime, expectedRoot);
    QCOMPARE(defaultCoreLog, QStringLiteral("singbox.log"));

    QCOMPARE(keyA, instanceKeyForConfigPath(configA));
    QCOMPARE(keyB, instanceKeyForConfigPath(configB));
    QVERIFY(!keyA.isEmpty());
    QVERIFY(keyA != keyB);
    QCOMPARE(runtimeA, QDir(expectedRoot).filePath(keyA));
    QCOMPARE(runtimeB, QDir(expectedRoot).filePath(keyB));
    QVERIFY(runtimeA != expectedRoot);
    QVERIFY(runtimeB != expectedRoot);
    QVERIFY(runtimeA != runtimeB);
    // Neither scoped directory contains the other, and the core log lands
    // inside the instance's own directory instead of beside the exe.
    QVERIFY(!QDir::cleanPath(runtimeA)
                 .startsWith(QDir::cleanPath(runtimeB) + QLatin1Char('/')));
    QVERIFY(!QDir::cleanPath(runtimeB)
                 .startsWith(QDir::cleanPath(runtimeA) + QLatin1Char('/')));
    QCOMPARE(coreLogA, QDir(runtimeA).filePath(QStringLiteral("singbox.log")));
}

QTEST_MAIN(AppPathsTests)

#include "AppPathsTests.moc"
