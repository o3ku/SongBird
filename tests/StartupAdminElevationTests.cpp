#include <QtTest>
#include <QJsonObject>

#include "app/ConfigPathResolver.h"
#include "appcore/StartupAdminElevation.h"

class StartupAdminElevationTests : public QObject {
    Q_OBJECT

private slots:
    void promptsForAdminRestartOnInteractiveWindowsStartup();
    void skipsPromptWhenTunIsNotConfigured();
    void skipsPromptOutsideInteractiveUnelevatedWindowsStartup();
    void skipsPromptWhenNonInteractiveEnvironmentIsSet();
    void readsConfiguredTunFlagFromJson();
    void relaunchArgumentsDropExecutablePath();
    void inAppAdminRelaunchArgumentsAppendAdminRelaunchMarkerOnce();
    void inAppNonAdminRelaunchArgumentsDropAdminRelaunchMarker();
    void inAppRelaunchArgumentsReplacePreviousRestartContext();
    void languageRestartPromptIsSkippedAfterAdminRelaunchStarts();
    void languageRestartPromptStillShowsWithoutAdminRelaunch();
    void restartContextRetriesSingleInstanceAcquire();
    void disableSingleInstanceBypassesAcquireChecks();
    void parsesRestartWaitPidArgument();
    void resolvesConfigPathFromSeparateArgument();
    void resolvesConfigPathFromEqualsArgument();
    void defaultConfigMatchesBackslashSpelling();
    void defaultConfigMatchesRelativeSpelling();
    void nonDefaultConfigStaysNonDefault();
    void relaunchMarkerKeepsPinnedDefaultInstanceDefault();
    void windowsShellParametersQuoteWhitespaceAndQuotes();
};

void StartupAdminElevationTests::promptsForAdminRestartOnInteractiveWindowsStartup()
{
    const StartupAdminElevationDecision decision =
        evaluateStartupAdminElevation(true, false, true, true, QStringList{
                                                                  QStringLiteral("C:/tools/SongBird.exe"),
                                                                  QStringLiteral("--config"),
                                                                  QStringLiteral("C:/cfg/songbird.json")});

    QVERIFY(decision.shouldPromptForElevation);
    QCOMPARE(
        decision.relaunchArguments,
        QStringList({QStringLiteral("--config"), QStringLiteral("C:/cfg/songbird.json")}));
}

void StartupAdminElevationTests::skipsPromptWhenTunIsNotConfigured()
{
    const StartupAdminElevationDecision decision =
        evaluateStartupAdminElevation(true, false, true, false, QStringList{
                                                                   QStringLiteral("C:/tools/SongBird.exe"),
                                                                   QStringLiteral("--config"),
                                                                   QStringLiteral("C:/cfg/songbird.json")});

    QVERIFY(!decision.shouldPromptForElevation);
    QCOMPARE(
        decision.relaunchArguments,
        QStringList({QStringLiteral("--config"), QStringLiteral("C:/cfg/songbird.json")}));
}

void StartupAdminElevationTests::skipsPromptOutsideInteractiveUnelevatedWindowsStartup()
{
    QVERIFY(!evaluateStartupAdminElevation(true, true, true, true, {}).shouldPromptForElevation);
    QVERIFY(!evaluateStartupAdminElevation(true, false, false, true, {}).shouldPromptForElevation);
    QVERIFY(!evaluateStartupAdminElevation(false, false, true, true, {}).shouldPromptForElevation);
}

void StartupAdminElevationTests::skipsPromptWhenNonInteractiveEnvironmentIsSet()
{
    const StartupAdminElevationDecision decision = evaluateStartupAdminElevation(
        true,
        false,
        startupAdminInteractivePromptsEnabled(false, true),
        true,
        QStringList{QStringLiteral("C:/tools/SongBird.exe")});

    QVERIFY(!decision.shouldPromptForElevation);
}

void StartupAdminElevationTests::readsConfiguredTunFlagFromJson()
{
    QVERIFY(startupConfigHasTunEnabled(QByteArrayLiteral(R"({
        "tunModeItem": {
            "enableTun": true
        }
    })")));
    QVERIFY(!startupConfigHasTunEnabled(QByteArrayLiteral(R"({
        "tunModeItem": {
            "enableTun": false
        }
    })")));
    QVERIFY(!startupConfigHasTunEnabled(QByteArrayLiteral("{}")));
    QVERIFY(!startupConfigHasTunEnabled(QByteArrayLiteral("[]")));
    QVERIFY(!startupConfigHasTunEnabled(QByteArrayLiteral("{invalid")));
}

void StartupAdminElevationTests::relaunchArgumentsDropExecutablePath()
{
    const StartupAdminElevationDecision decision = evaluateStartupAdminElevation(
        true,
        false,
        true,
        true,
        QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--start-hidden"),
            QStringLiteral("--disable-single-instance")});

    QCOMPARE(
        decision.relaunchArguments,
        QStringList({
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--start-hidden"),
            QStringLiteral("--disable-single-instance")}));
}

void StartupAdminElevationTests::inAppAdminRelaunchArgumentsAppendAdminRelaunchMarkerOnce()
{
    const QStringList arguments = startupRelaunchArgumentsForRunningInstance(
        QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--start-hidden")},
        true,
        4321);

    QCOMPARE(
        arguments,
        QStringList({
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--start-hidden"),
            QStringLiteral("--restart-wait-pid=4321"),
            QStringLiteral("--admin-relaunch")}));

    const QStringList alreadyBypassed = startupRelaunchArgumentsForRunningInstance(
        QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--admin-relaunch"),
            QStringLiteral("--restart-wait-pid=1111")},
        true,
        4321);

    QCOMPARE(
        alreadyBypassed,
        QStringList({
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--restart-wait-pid=4321"),
            QStringLiteral("--admin-relaunch")}));
}

void StartupAdminElevationTests::inAppNonAdminRelaunchArgumentsDropAdminRelaunchMarker()
{
    const QStringList arguments = startupRelaunchArgumentsForRunningInstance(
        QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--admin-relaunch"),
            QStringLiteral("--start-hidden")},
        false,
        4321);

    QCOMPARE(
        arguments,
        QStringList({
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--start-hidden"),
            QStringLiteral("--restart-wait-pid=4321")}));
}

void StartupAdminElevationTests::inAppRelaunchArgumentsReplacePreviousRestartContext()
{
    const QStringList arguments = startupRelaunchArgumentsForRunningInstance(
        QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--restart-wait-pid=1111"),
            QStringLiteral("--start-hidden")},
        true,
        4321);

    QCOMPARE(
        arguments,
        QStringList({
            QStringLiteral("--config=C:/Program Files/SongBird/songbird.json"),
            QStringLiteral("--start-hidden"),
            QStringLiteral("--restart-wait-pid=4321"),
            QStringLiteral("--admin-relaunch")}));
}

void StartupAdminElevationTests::languageRestartPromptIsSkippedAfterAdminRelaunchStarts()
{
    QVERIFY(!shouldPromptForLanguageRestartAfterSettingsSave(true, true));
}

void StartupAdminElevationTests::languageRestartPromptStillShowsWithoutAdminRelaunch()
{
    QVERIFY(shouldPromptForLanguageRestartAfterSettingsSave(true, false));
    QVERIFY(!shouldPromptForLanguageRestartAfterSettingsSave(false, false));
}

void StartupAdminElevationTests::restartContextRetriesSingleInstanceAcquire()
{
    const StartupSingleInstanceAcquireDecision decision =
        evaluateStartupSingleInstanceAcquireDecision(false, true);

    QVERIFY(!decision.shouldBypassSingleInstance);
    QVERIFY(decision.maxAcquireAttempts > 1);
    QVERIFY(decision.retryIntervalMs > 0);
}

void StartupAdminElevationTests::disableSingleInstanceBypassesAcquireChecks()
{
    const StartupSingleInstanceAcquireDecision decision =
        evaluateStartupSingleInstanceAcquireDecision(true, true);
    int acquireCalls = 0;
    int sleepCalls = 0;

    const bool acquired = tryAcquireStartupSingleInstance(
        decision,
        [&acquireCalls]() {
            ++acquireCalls;
            return false;
        },
        [&sleepCalls](int) {
            ++sleepCalls;
        });

    QVERIFY(acquired);
    QCOMPARE(acquireCalls, 0);
    QCOMPARE(sleepCalls, 0);
}

void StartupAdminElevationTests::parsesRestartWaitPidArgument()
{
    QCOMPARE(parseRestartWaitPidArgument(QStringLiteral("4321")), 4321);
    QCOMPARE(parseRestartWaitPidArgument(QStringLiteral("0")), 0);
    QCOMPARE(parseRestartWaitPidArgument(QStringLiteral("-2")), 0);
    QCOMPARE(parseRestartWaitPidArgument(QStringLiteral("abc")), 0);
}

void StartupAdminElevationTests::resolvesConfigPathFromSeparateArgument()
{
    QCOMPARE(
        resolveRequestedConfigPath(QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--config"),
            QStringLiteral("D:/cfg/custom.json")}),
        QStringLiteral("D:/cfg/custom.json"));
}

void StartupAdminElevationTests::resolvesConfigPathFromEqualsArgument()
{
    QCOMPARE(
        resolveRequestedConfigPath(QStringList{
            QStringLiteral("C:/Program Files/SongBird/SongBird.exe"),
            QStringLiteral("--start-hidden"),
            QStringLiteral("--config=D:/cfg/custom.json")}),
        QStringLiteral("D:/cfg/custom.json"));
}

// A --config typed or pinned on Windows arrives with backslashes while the
// default resolves with slashes. The plain string comparison this replaced
// called that a different file, so an explicit --config naming the default
// file ran as a second instance with its own runtime directory.
void StartupAdminElevationTests::defaultConfigMatchesBackslashSpelling()
{
    QVERIFY(resolveConfigIsDefault(
        QStringList{QStringLiteral("--config=D:\\SongBird\\songbird.json")},
        QStringLiteral("D:\\SongBird\\songbird.json"),
        QStringLiteral("D:/SongBird/songbird.json"),
        QStringLiteral("D:/elsewhere"),
        true));
    // Windows casing is not a different file either.
    QVERIFY(resolveConfigIsDefault(
        QStringList{},
        QStringLiteral("d:\\songbird\\SONGBIRD.JSON"),
        QStringLiteral("D:/SongBird/songbird.json"),
        QStringLiteral("D:/elsewhere"),
        true));
}

void StartupAdminElevationTests::defaultConfigMatchesRelativeSpelling()
{
    // Relative to the launch working directory, with dot segments: the same
    // working-directory songbird.json a plain launch picks up.
    QVERIFY(resolveConfigIsDefault(
        QStringList{QStringLiteral("--config=songbird.json")},
        QStringLiteral("songbird.json"),
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/work"),
        false));
    QVERIFY(resolveConfigIsDefault(
        QStringList{},
        QStringLiteral("./sub/../songbird.json"),
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/work"),
        false));
    QVERIFY(resolveConfigIsDefault(
        QStringList{},
        QStringLiteral("../songbird.json"),
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/work/sub"),
        false));
}

void StartupAdminElevationTests::nonDefaultConfigStaysNonDefault()
{
    // Another directory, another name, and -- on a case-sensitive
    // filesystem -- another casing all stay a --config instance.
    QVERIFY(!resolveConfigIsDefault(
        QStringList{QStringLiteral("--config=/other/songbird.json")},
        QStringLiteral("/other/songbird.json"),
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/work"),
        false));
    QVERIFY(!resolveConfigIsDefault(
        QStringList{},
        QStringLiteral("/work/custom.json"),
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/work"),
        false));
    QVERIFY(!resolveConfigIsDefault(
        QStringList{},
        QStringLiteral("/work/SongBird.json"),
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/work"),
        false));
    QVERIFY(!resolveConfigIsDefault(
        QStringList{},
        QStringLiteral("songbird.json"),
        QStringLiteral("/opt/songbird/songbird.json"),
        QStringLiteral("/work"),
        false));
}

// The relaunch case the marker exists for: the default instance resolved
// the working-directory config, the relaunch pins that path and starts from
// the executable directory, where the default now resolves beside the
// executable. The pinned path alone compares unequal; the marker is what
// keeps the relaunched process the default instance.
void StartupAdminElevationTests::relaunchMarkerKeepsPinnedDefaultInstanceDefault()
{
    const QStringList pinned = ensureConfigArgument(
        QStringList{QStringLiteral("--start-hidden")},
        QStringLiteral("/work/songbird.json"),
        true);
    QVERIFY(pinned.contains(QStringLiteral("--config=/work/songbird.json")));
    QVERIFY(pinned.contains(AppPaths::configIsDefaultArgument()));

    QVERIFY(resolveConfigIsDefault(
        pinned,
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/opt/songbird/songbird.json"),
        QStringLiteral("/opt/songbird"),
        false));
    // Without the marker the same pinned path is a --config instance, which
    // is the demotion the marker prevents.
    QVERIFY(!resolveConfigIsDefault(
        QStringList{QStringLiteral("--config=/work/songbird.json")},
        QStringLiteral("/work/songbird.json"),
        QStringLiteral("/opt/songbird/songbird.json"),
        QStringLiteral("/opt/songbird"),
        false));
}

void StartupAdminElevationTests::windowsShellParametersQuoteWhitespaceAndQuotes()
{
    const QString parameters = buildWindowsShellExecuteParameters(QStringList{
        QStringLiteral("--config"),
        QStringLiteral("C:/Program Files/SongBird/SongBird \"special\".json"),
        QStringLiteral("--start-hidden"),
        QStringLiteral("plain")});

    QCOMPARE(
        parameters,
        QStringLiteral("--config \"C:/Program Files/SongBird/SongBird \\\"special\\\".json\" --start-hidden plain"));
}

QTEST_MAIN(StartupAdminElevationTests)

#include "StartupAdminElevationTests.moc"


