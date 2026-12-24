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
};

void AppPathsTests::localDataDirectoryUsesLocalNotRoamingAppData()
{
    // AppLocalDataLocation is %LOCALAPPDATA% on Windows: explicitly non-roaming, which is the
    // point -- AppDataLocation (%APPDATA%) roams with the user profile and would defeat the fix.
    // It also composes <organization>/<application>, which with both names "SongBird" doubles
    // the level (Local/SongBird/SongBird); localDataDirectory() is the single level: the
    // parent of that doubled path, or <local base>/SongBird when the base does not already
    // end in SongBird.
    const QString localBase =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation).trimmed();
    if (localBase.isEmpty()) {
        // No local directory on this platform: the documented fallback.
        QCOMPARE(AppPaths::localDataDirectory(), AppPaths::appDataDirectory());
        return;
    }
    QDir expectedDirectory(localBase);
    if (expectedDirectory.dirName() == QStringLiteral("SongBird")) {
        QVERIFY(expectedDirectory.cdUp());
    } else {
        expectedDirectory = QDir(expectedDirectory.filePath(QStringLiteral("SongBird")));
    }
    QCOMPARE(AppPaths::localDataDirectory(), expectedDirectory.absolutePath());
    const QString cleaned = QDir::cleanPath(AppPaths::localDataDirectory());
    QVERIFY2(cleaned.endsWith(QStringLiteral("SongBird")), qPrintable(cleaned));
    QVERIFY2(!cleaned.contains(QStringLiteral("SongBird/SongBird")), qPrintable(cleaned));
#ifdef Q_OS_WIN
    // The Local-vs-Roaming distinction only exists on Windows: on Linux and macOS Qt maps both
    // locations to the same directory, so this inequality cannot be asserted there.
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

QTEST_MAIN(AppPathsTests)

#include "AppPathsTests.moc"
