#include <QtTest>

#include <QDateTime>

#include "app/AppUpdateCheckCoordinator.h"
#include "app/AppUpdateInstallOutcome.h"
#include "appcore/BackgroundTaskCoordinator.h"
#include "appcore/IUserFeedback.h"

class RecordingFeedback final : public IUserFeedback {
public:
    QObject* uiContext() const override { return nullptr; }
    QWidget* dialogParent() const override { return nullptr; }

    void appendLog(const QString& message) override { logs.append(message); }
    void recordOperationResult(const OperationResult& result) override { results.append(result); }
    void showOperationMessage(const QString& title, const OperationResult& result, QWidget*) override
    {
        operationMessageTitles.append(title);
        operationMessages.append(result.message);
    }
    bool askYesNo(QWidget*, const QString& title, const QString& text, YesNoDefault) override
    {
        prompts.append(title + QStringLiteral("\n") + text);
        return yesNoAnswer;
    }
    void showInformation(QWidget*, const QString& title, const QString& text) override
    {
        informationMessages.append(title + QStringLiteral("\n") + text);
    }
    void showTrayMessage(const QString& title, const QString& message, bool, int) override
    {
        trayMessages.append(title + QStringLiteral("\n") + message);
    }
    void openExternalUrl(const QString& url) override { openedUrls.append(url); }
    bool promptRestartForDownloadedAppUpdate(
        const QString& newExecutablePath, const QString& version, QWidget*) override
    {
        restartPrompts.append(newExecutablePath);
        restartVersions.append(version);
        return true;
    }
    bool promptOpenDownloadedAppUpdatePackage(const QString& packagePath, QWidget*) override
    {
        openedPackages.append(packagePath);
        return true;
    }

    QStringList logs;
    QList<OperationResult> results;
    QStringList operationMessageTitles;
    QStringList operationMessages;
    QStringList prompts;
    QStringList informationMessages;
    QStringList trayMessages;
    QStringList openedUrls;
    QStringList restartPrompts;
    QStringList restartVersions;
    QStringList openedPackages;
    bool yesNoAnswer = true;
};

class AppUpdateCheckCoordinatorTests : public QObject {
    Q_OBJECT

private slots:
    void checkDoesNotClaimBackgroundTask();
    void manualCheckDownloadsWhenUserAccepts();
    void downloadClaimsAndFinishesAppUpdateTask();
    void dmgDownloadOpensPackageInsteadOfReportingOnly();
    void prereleaseBuildChecksPrereleasesEvenWhenTheSettingIsOff();
    void automaticCheckFailureLogsWithoutTrayOrDialog();
    void installOutcomeAppliedClearsSilently();
    void installOutcomeFailureLineAfterMarkerReportsDetail();
    void installOutcomeIgnoresFailureFromEarlierAttempt();
    void installOutcomePendingInsideGraceThenFailedAfter();
    void installOutcomeFutureMarkerFailsInsteadOfPendingForever();
    void installOutcomeAppliedWhenTheScriptSwappedTheFileUnderARelaunchedOldExe();
    void installOutcomeIgnoresAppliedLineFromEarlierAttempt();
    void installOutcomeAppliedLineWinsOverAFailureThatFollowsIt();
};

void AppUpdateCheckCoordinatorTests::checkDoesNotClaimBackgroundTask()
{
    BackgroundTaskCoordinator backgroundTasks;
    RecordingFeedback feedback;
    bool checked = false;

    AppUpdateCheckCoordinator coordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("1.0.0"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        [&checked](const QString&, bool, const CoreAssetPlatform&, AppUpdateCheckResult* result) {
            checked = true;
            result->updateAvailable = false;
            result->currentVersion = QStringLiteral("1.0.0");
            result->latestVersion = QStringLiteral("1.0.0");
            return OperationResult::ok(QStringLiteral("SongBird is up to date: 1.0.0."));
        },
        {},
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    coordinator.checkAppUpdates(false);

    QVERIFY(checked);
    QVERIFY(!backgroundTasks.isActive());
    QVERIFY(!coordinator.isCheckRunning());
    QVERIFY(feedback.operationMessages.isEmpty());
}

void AppUpdateCheckCoordinatorTests::manualCheckDownloadsWhenUserAccepts()
{
    BackgroundTaskCoordinator backgroundTasks;
    RecordingFeedback feedback;
    QString downloadedName;
    QString downloadedDirectory;

    AppUpdateCheckCoordinator coordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("1.0.0"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        [](const QString&, bool, const CoreAssetPlatform&, AppUpdateCheckResult* result) {
            result->updateAvailable = true;
            result->currentVersion = QStringLiteral("1.0.0");
            result->latestVersion = QStringLiteral("v1.1.0");
            result->releaseName = QStringLiteral("SongBird 1.1.0");
            result->releaseUrl = QUrl(QStringLiteral("https://example.test/releases/v1.1.0"));
            result->assetName = QStringLiteral("SongBird.exe");
            result->assetDownloadUrl = QUrl(QStringLiteral("https://example.test/SongBird.exe"));
            return OperationResult::ok(QStringLiteral("SongBird v1.1.0 is available."));
        },
        [&downloadedName, &downloadedDirectory](const AppUpdateCheckResult& checkResult, const QString& targetDirectory, QString* savedPath, const QString&, qint64) {
            downloadedName = checkResult.downloadFileName;
            downloadedDirectory = targetDirectory;
            *savedPath = QStringLiteral("C:/SongBird/updates/SongBird.new.exe");
            return OperationResult::ok(QStringLiteral("SongBird update downloaded."));
        },
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    coordinator.checkAppUpdates(true);

    QCOMPARE(feedback.prompts.size(), 1);
    QCOMPARE(downloadedName, QStringLiteral("SongBird.new.exe"));
    QCOMPARE(downloadedDirectory, QStringLiteral("C:/SongBird/updates"));
    QCOMPARE(feedback.restartPrompts, QStringList{QStringLiteral("C:/SongBird/updates/SongBird.new.exe")});
    // The version rides to the restart prompt so the pending-update marker can name it.
    QCOMPARE(feedback.restartVersions, QStringList{QStringLiteral("v1.1.0")});
    QVERIFY(feedback.openedPackages.isEmpty());
    QVERIFY(!backgroundTasks.isActive());
}

void AppUpdateCheckCoordinatorTests::downloadClaimsAndFinishesAppUpdateTask()
{
    BackgroundTaskCoordinator backgroundTasks;
    RecordingFeedback feedback;
    QList<BackgroundTaskCoordinator::Kind> activeKindsDuringDownload;

    AppUpdateCheckResult updateResult;
    updateResult.latestVersion = QStringLiteral("v1.1.0");
    updateResult.assetName = QStringLiteral("SongBird.zip");
    updateResult.assetDownloadUrl = QUrl(QStringLiteral("https://example.test/SongBird.zip"));

    AppUpdateCheckCoordinator coordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("1.0.0"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        {},
        [&backgroundTasks, &activeKindsDuringDownload](const AppUpdateCheckResult&, const QString&, QString* savedPath, const QString&, qint64) {
            activeKindsDuringDownload.append(backgroundTasks.active());
            *savedPath = QStringLiteral("C:/SongBird/updates/SongBird.zip");
            return OperationResult::ok(QStringLiteral("SongBird update downloaded."));
        },
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    coordinator.downloadAppUpdate(updateResult);

    QCOMPARE(activeKindsDuringDownload, QList<BackgroundTaskCoordinator::Kind>{BackgroundTaskCoordinator::Kind::AppUpdate});
    QVERIFY(!backgroundTasks.isActive());
    QCOMPARE(feedback.informationMessages.size(), 1);
    QVERIFY(feedback.restartPrompts.isEmpty());
    QVERIFY(feedback.openedPackages.isEmpty());
}

// A macOS disk image is not an executable the restart-and-apply path can swap in, so the
// download must offer to open it instead of reporting it with an information dialog whose OK
// button does nothing (issue #5).
void AppUpdateCheckCoordinatorTests::dmgDownloadOpensPackageInsteadOfReportingOnly()
{
    BackgroundTaskCoordinator backgroundTasks;
    RecordingFeedback feedback;

    AppUpdateCheckResult updateResult;
    updateResult.latestVersion = QStringLiteral("v1.1.0");
    updateResult.assetName = QStringLiteral("SongBird.dmg");
    updateResult.assetDownloadUrl = QUrl(QStringLiteral("https://example.test/SongBird.dmg"));

    AppUpdateCheckCoordinator coordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("1.0.0"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        {},
        [](const AppUpdateCheckResult&, const QString&, QString* savedPath, const QString&, qint64) {
            *savedPath = QStringLiteral("C:/SongBird/updates/SongBird.dmg");
            return OperationResult::ok(QStringLiteral("SongBird update downloaded."));
        },
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    coordinator.downloadAppUpdate(updateResult);

    QCOMPARE(feedback.openedPackages, QStringList{QStringLiteral("C:/SongBird/updates/SongBird.dmg")});
    QVERIFY(feedback.informationMessages.isEmpty());
    QVERIFY(feedback.restartPrompts.isEmpty());
    QVERIFY(!backgroundTasks.isActive());
}

// The default configuration skips prereleases, and the newest stable release is numerically older
// than an installed beta -- so a beta build has to opt itself in, or 2.5.0-beta1 could never learn
// about 2.5.0-beta2. A stable build must stay unaffected.
void AppUpdateCheckCoordinatorTests::prereleaseBuildChecksPrereleasesEvenWhenTheSettingIsOff()
{
    BackgroundTaskCoordinator backgroundTasks;
    RecordingFeedback feedback;
    QList<bool> observedAllowPrerelease;
    QList<QString> observedVersions;

    AppUpdateCheckCoordinator coordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("2.5.0-beta1"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        [&observedAllowPrerelease, &observedVersions](
            const QString& currentVersion, bool allowPrerelease, const CoreAssetPlatform&, AppUpdateCheckResult* result) {
            observedVersions.append(currentVersion);
            observedAllowPrerelease.append(allowPrerelease);
            result->currentVersion = currentVersion;
            result->latestVersion = QStringLiteral("v2.5.0-beta2");
            result->updateAvailable = allowPrerelease;
            return OperationResult::ok(QStringLiteral("checked"));
        },
        {},
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    coordinator.checkAppUpdates(false);

    QCOMPARE(observedVersions, QList<QString>{QStringLiteral("2.5.0-beta1")});
    QCOMPARE(observedAllowPrerelease, QList<bool>{true});

    // The same coordinator with a stable build keeps honouring the setting.
    AppUpdateCheckCoordinator stableCoordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("2.4.5"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        [&observedAllowPrerelease, &observedVersions](
            const QString& currentVersion, bool allowPrerelease, const CoreAssetPlatform&, AppUpdateCheckResult* result) {
            observedVersions.append(currentVersion);
            observedAllowPrerelease.append(allowPrerelease);
            result->currentVersion = currentVersion;
            result->updateAvailable = false;
            return OperationResult::ok(QStringLiteral("checked"));
        },
        {},
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    stableCoordinator.checkAppUpdates(false);

    QCOMPARE(observedVersions,
             QList<QString>({QStringLiteral("2.5.0-beta1"), QStringLiteral("2.4.5")}));
    QCOMPARE(observedAllowPrerelease, QList<bool>({true, false}));
}

void AppUpdateCheckCoordinatorTests::automaticCheckFailureLogsWithoutTrayOrDialog()
{
    BackgroundTaskCoordinator backgroundTasks;
    RecordingFeedback feedback;

    AppUpdateCheckCoordinator coordinator({
        &backgroundTasks,
        &feedback,
        []() { return QStringLiteral("1.0.0"); },
        []() { return false; },
        []() { return QStringLiteral("C:/SongBird"); },
        []() { return false; },
        {},
        [](const QString&, bool, const CoreAssetPlatform&, AppUpdateCheckResult*) {
            return OperationResult::fail(QStringLiteral("network unreachable"));
        },
        {},
        [](std::function<void()> task) { task(); },
        [](QObject*, std::function<void()> callback) { callback(); }
    });

    coordinator.checkAppUpdates(false);

    // Log line only: no dialog, no tray message for a check nobody asked for.
    QCOMPARE(feedback.logs.size(), 1);
    QVERIFY(feedback.logs.first().contains(QStringLiteral("Automatic update check failed")));
    QVERIFY(feedback.logs.first().contains(QStringLiteral("network unreachable")));
    QVERIFY(feedback.operationMessages.isEmpty());
    QVERIFY(feedback.trayMessages.isEmpty());
    QVERIFY(!backgroundTasks.isActive());
}

namespace {

qint64 outcomeTestStartMs()
{
    return QDateTime::fromString(QStringLiteral("2026-12-14T15:00:00.000+08:00"), Qt::ISODateWithMs)
        .toMSecsSinceEpoch();
}

} // namespace

void AppUpdateCheckCoordinatorTests::installOutcomeAppliedClearsSilently()
{
    using namespace AppUpdateInstallOutcome;
    QCOMPARE(evaluate(QStringLiteral("1.1.0"), QStringLiteral("v1.1.0"), outcomeTestStartMs(),
                      QString(), outcomeTestStartMs()).status,
             Status::Applied);
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QString(), 0, QString(), 0).status, Status::None);
}

void AppUpdateCheckCoordinatorTests::installOutcomeFailureLineAfterMarkerReportsDetail()
{
    using namespace AppUpdateInstallOutcome;
    // PowerShell Get-Date -Format o shape: seven fractional digits and an offset.
    const QString log = QStringLiteral(
        "2026-12-14T15:00:01.1234567+08:00 Waiting for SongBird to exit.\n"
        "2026-12-14T15:00:32.7654321+08:00 Update failed: Access to the path is denied.\n");
    const Result result = evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"),
                                   outcomeTestStartMs(), log, outcomeTestStartMs() + 40000);
    QCOMPARE(result.status, Status::Failed);
    QCOMPARE(result.failureDetail, QStringLiteral("Access to the path is denied."));
}

void AppUpdateCheckCoordinatorTests::installOutcomeIgnoresFailureFromEarlierAttempt()
{
    using namespace AppUpdateInstallOutcome;
    const QString log = QStringLiteral(
        "2026-12-13T15:00:32.7654321+08:00 Update failed: Access to the path is denied.\n");
    const Result result = evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"),
                                   outcomeTestStartMs(), log,
                                   outcomeTestStartMs() + kInstallGraceMs + 1);
    QCOMPARE(result.status, Status::Failed);
    QVERIFY(result.failureDetail.isEmpty());
}

void AppUpdateCheckCoordinatorTests::installOutcomePendingInsideGraceThenFailedAfter()
{
    using namespace AppUpdateInstallOutcome;
    const qint64 start = outcomeTestStartMs();
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"), start, QString(),
                      start + 30000).status,
             Status::Pending);
    // The boundary itself is already Failed: Pending is strictly inside the
    // grace window, so a start exactly at its end does not wait another round.
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"), start, QString(),
                      start + kInstallGraceMs - 1).status,
             Status::Pending);
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"), start, QString(),
                      start + kInstallGraceMs).status,
             Status::Failed);
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"), start, QString(),
                      start + kInstallGraceMs + 1).status,
             Status::Failed);
}

void AppUpdateCheckCoordinatorTests::installOutcomeFutureMarkerFailsInsteadOfPendingForever()
{
    using namespace AppUpdateInstallOutcome;
    // Clock rollback: the marker was recorded, then the clock moved back a day.
    // Waiting out the grace window would keep it Pending until the clock catches
    // up, so with no verdict line it resolves as Failed immediately...
    const qint64 start = outcomeTestStartMs();
    const qint64 dayMs = 24 * 60 * 60 * 1000;
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"), start + dayMs,
                      QString(), start).status,
             Status::Failed);
    // ...but a verdict line written before the rollback still carries its detail:
    // its timestamp is consistent with the marker, not with the rolled-back clock.
    const QString log = QStringLiteral(
        "2026-12-15T15:00:32.7654321+08:00 Update failed: Access to the path is denied.\n");
    const Result result = evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"),
                                   start + dayMs, log, start);
    QCOMPARE(result.status, Status::Failed);
    QCOMPARE(result.failureDetail, QStringLiteral("Access to the path is denied."));
}

void AppUpdateCheckCoordinatorTests::installOutcomeAppliedWhenTheScriptSwappedTheFileUnderARelaunchedOldExe()
{
    using namespace AppUpdateInstallOutcome;
    // The single-instance guard is released before quitting for the update, so the user can
    // relaunch the old executable while the script waits. The script then swaps the file and
    // writes "Starting updated SongBird." -- after the grace window expires this process is still
    // the old version, and the version comparison alone would call the install failed.
    const QString log = QStringLiteral(
        "2026-12-14T15:00:01.1234567+08:00 Waiting for SongBird to exit.\n"
        "2026-12-14T15:00:32.7654321+08:00 Starting updated SongBird.\n");
    const Result result = evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"),
                                   outcomeTestStartMs(), log,
                                   outcomeTestStartMs() + kInstallGraceMs + 1);
    QCOMPARE(result.status, Status::Applied);
    QVERIFY(result.failureDetail.isEmpty());
}

void AppUpdateCheckCoordinatorTests::installOutcomeIgnoresAppliedLineFromEarlierAttempt()
{
    using namespace AppUpdateInstallOutcome;
    // The log is append-only: yesterday's success must not settle today's attempt, which has
    // no verdict of its own yet and is inside its grace window.
    const QString log = QStringLiteral(
        "2026-12-13T15:00:32.7654321+08:00 Starting updated SongBird.\n");
    QCOMPARE(evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"), outcomeTestStartMs(), log,
                      outcomeTestStartMs() + 30000).status,
             Status::Pending);
}

void AppUpdateCheckCoordinatorTests::installOutcomeAppliedLineWinsOverAFailureThatFollowsIt()
{
    using namespace AppUpdateInstallOutcome;
    // The script writes "Starting updated SongBird." after the files are swapped and before
    // Start-Process; the only failure that can follow is the launch of the new executable
    // failing. The files are already in place, so that is not an install failure: the first
    // verdict line of the attempt is the verdict.
    const QString log = QStringLiteral(
        "2026-12-14T15:00:32.7654321+08:00 Starting updated SongBird.\n"
        "2026-12-14T15:00:33.0000000+08:00 Update failed: This command cannot be run due to error: Access is denied.\n");
    const Result result = evaluate(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0"),
                                   outcomeTestStartMs(), log,
                                   outcomeTestStartMs() + 40000);
    QCOMPARE(result.status, Status::Applied);
    QVERIFY(result.failureDetail.isEmpty());
}

QTEST_MAIN(AppUpdateCheckCoordinatorTests)

#include "AppUpdateCheckCoordinatorTests.moc"
