#include <QtTest>

#include <memory>

#include <QDir>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>

#include "app/SubscriptionWorkflowCoordinator.h"
#include "appcore/BackgroundTaskCoordinator.h"
#include "domain/models/Config.h"
#include "persistence/JsonConfigRepository.h"

namespace {

// One subscription pointing at a server that accepts and never answers: the
// download stays in flight until cancellation polling aborts it, which is
// what makes the cancel paths below deterministic.
struct SlowSubscriptionHarness {
    QTemporaryDir directory;
    QTcpServer server;
    QList<QTcpSocket*> sockets;
    BackgroundTaskCoordinator backgroundTasks;
    std::shared_ptr<char> lifetimeGuard = std::make_shared<char>();
    OperationResult reportedResult;
    int resultCount = 0;
    bool updateRunning = false;
    std::unique_ptr<SubscriptionWorkflowCoordinator> coordinator;

    explicit SlowSubscriptionHarness(QObject* context)
    {
        Q_ASSERT(directory.isValid());
        const QString configPath =
            QDir(directory.path()).filePath(QStringLiteral("songbird.json"));

        const bool listening = server.listen(QHostAddress::LocalHost, 0);
        Q_ASSERT(listening);
        QObject::connect(&server, &QTcpServer::newConnection, context, [this]() {
            while (server.hasPendingConnections()) {
                sockets.append(server.nextPendingConnection());
            }
        });

        Config config;
        SubItem subscription;
        subscription.id = QStringLiteral("sub-1");
        subscription.remarks = QStringLiteral("Slow subscription");
        subscription.url = QStringLiteral("http://127.0.0.1:%1/sub").arg(server.serverPort());
        subscription.enabled = true;
        config.collection().subscriptions.append(subscription);

        JsonConfigRepository repository(configPath, directory.path());
        const bool saved = repository.save(config);
        Q_ASSERT(saved);

        SubscriptionWorkflowCoordinator::Callbacks callbacks;
        callbacks.config.configPath = [configPath]() { return configPath; };
        callbacks.config.activeSubscriptionId = []() { return QString(); };
        callbacks.config.reloadConfig = []() {};
        callbacks.ui.context = [context]() -> QObject* { return context; };
        callbacks.ui.lifetimeGuard = [guard = lifetimeGuard]() {
            return std::weak_ptr<char>(guard);
        };
        callbacks.ui.setSubscriptionUpdateRunning = [this](bool running) {
            updateRunning = running;
        };
        callbacks.ui.appendResult = [this](const OperationResult& result) {
            reportedResult = result;
            ++resultCount;
        };
        callbacks.ui.syncWindow = []() {};
        callbacks.thread.trackBackgroundThread = [](QThread* thread) {
            QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        };

        coordinator = std::make_unique<SubscriptionWorkflowCoordinator>(
            SubscriptionWorkflowCoordinator::Dependencies{backgroundTasks, callbacks});
    }

    ~SlowSubscriptionHarness()
    {
        for (QTcpSocket* socket : sockets) {
            socket->disconnectFromHost();
            socket->deleteLater();
        }
    }

    // Starts an update and waits until the download is actually in flight.
    bool startUpdateAndWaitForDownload()
    {
        const int socketCount = sockets.size();
        coordinator->updateAll();
        return QTest::qWaitFor(
            [this]() {
                return backgroundTasks.isKindActive(
                    BackgroundTaskCoordinator::Kind::SubscriptionUpdate);
            },
            5000)
            && QTest::qWaitFor([this, socketCount]() { return sockets.size() > socketCount; }, 5000);
    }

    bool waitForResultCount(int expected)
    {
        return QTest::qWaitFor([this, expected]() { return resultCount >= expected; }, 5000);
    }
};

} // namespace

class SubscriptionWorkflowCoordinatorTests : public QObject {
    Q_OBJECT

private slots:
    void userCancelReportsTheResultAndFreesTheTaskSlot();
    void firstCancelReasonWinsOverLaterOnes();
    void cancelAfterFinishIsANoOpAndTheNextUpdateStillRuns();
};

void SubscriptionWorkflowCoordinatorTests::userCancelReportsTheResultAndFreesTheTaskSlot()
{
    SlowSubscriptionHarness harness(this);
    QVERIFY(harness.startUpdateAndWaitForDownload());

    harness.coordinator->cancelActiveUpdate();

    // The token is kept for a user cancel, so the completion still arrives:
    // the result names the user, the running flag clears, and the single
    // background-task slot is free for the next task.
    QVERIFY(harness.waitForResultCount(1));
    QVERIFY(harness.reportedResult.cancelled);
    QVERIFY2(
        harness.reportedResult.message.contains(QStringLiteral("cancelled by user")),
        qPrintable(harness.reportedResult.message));
    QVERIFY(!harness.updateRunning);
    QVERIFY(!harness.backgroundTasks.isActive());
}

void SubscriptionWorkflowCoordinatorTests::firstCancelReasonWinsOverLaterOnes()
{
    // A startup or shutdown interrupting an already-cancelling update must not
    // rewrite the cause the user sees: the first reason recorded is the one
    // the result names. Both orders are pinned, since the CAS is the only
    // thing standing between them.
    {
        SlowSubscriptionHarness harness(this);
        QVERIFY(harness.startUpdateAndWaitForDownload());

        harness.coordinator->cancelActiveUpdate(
            SubscriptionUpdateService::CancellationReason::User);
        harness.coordinator->cancelActiveUpdate(
            SubscriptionUpdateService::CancellationReason::Startup);
        harness.coordinator->cancelActiveUpdate(
            SubscriptionUpdateService::CancellationReason::Shutdown);

        QVERIFY(harness.waitForResultCount(1));
        QVERIFY(harness.reportedResult.cancelled);
        QVERIFY2(
            harness.reportedResult.message.contains(QStringLiteral("cancelled by user")),
            qPrintable(harness.reportedResult.message));
    }
    {
        SlowSubscriptionHarness harness(this);
        QVERIFY(harness.startUpdateAndWaitForDownload());

        harness.coordinator->cancelActiveUpdate(
            SubscriptionUpdateService::CancellationReason::Startup);
        harness.coordinator->cancelActiveUpdate(
            SubscriptionUpdateService::CancellationReason::User);

        QVERIFY(harness.waitForResultCount(1));
        QVERIFY(harness.reportedResult.cancelled);
        QVERIFY2(
            harness.reportedResult.message.contains(
                QStringLiteral("cancelled to start the proxy")),
            qPrintable(harness.reportedResult.message));
    }
}

void SubscriptionWorkflowCoordinatorTests::cancelAfterFinishIsANoOpAndTheNextUpdateStillRuns()
{
    SlowSubscriptionHarness harness(this);
    QVERIFY(harness.startUpdateAndWaitForDownload());
    harness.coordinator->cancelActiveUpdate();
    QVERIFY(harness.waitForResultCount(1));
    QVERIFY(!harness.backgroundTasks.isActive());

    // Cancelling with nothing running -- twice, for good measure -- reports
    // nothing and does not poison the next task's reason state.
    harness.coordinator->cancelActiveUpdate();
    harness.coordinator->cancelActiveUpdate(
        SubscriptionUpdateService::CancellationReason::Shutdown);
    QTest::qWait(100);
    QCOMPARE(harness.resultCount, 1);

    QVERIFY(harness.startUpdateAndWaitForDownload());
    harness.coordinator->cancelActiveUpdate();
    QVERIFY(harness.waitForResultCount(2));
    QVERIFY(harness.reportedResult.cancelled);
    QVERIFY2(
        harness.reportedResult.message.contains(QStringLiteral("cancelled by user")),
        qPrintable(harness.reportedResult.message));
    QVERIFY(!harness.backgroundTasks.isActive());
}

QTEST_MAIN(SubscriptionWorkflowCoordinatorTests)
#include "SubscriptionWorkflowCoordinatorTests.moc"
