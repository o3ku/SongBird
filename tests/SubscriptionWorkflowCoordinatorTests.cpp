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

class SubscriptionWorkflowCoordinatorTests : public QObject {
    Q_OBJECT

private slots:
    void userCancelReportsTheResultAndFreesTheTaskSlot();
};

void SubscriptionWorkflowCoordinatorTests::userCancelReportsTheResultAndFreesTheTaskSlot()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("songbird.json"));

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QList<QTcpSocket*> sockets;
    connect(&server, &QTcpServer::newConnection, this, [&server, &sockets]() {
        while (server.hasPendingConnections()) {
            // Accept and hold the connection open without answering: the
            // download stays in flight until cancellation polling aborts it.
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
    QVERIFY(repository.save(config));

    BackgroundTaskCoordinator backgroundTasks;
    const auto lifetimeGuard = std::make_shared<char>();
    OperationResult reportedResult;
    bool resultReported = false;
    bool updateRunning = false;

    SubscriptionWorkflowCoordinator::Callbacks callbacks;
    callbacks.config.configPath = [configPath]() { return configPath; };
    callbacks.config.activeSubscriptionId = []() { return QString(); };
    callbacks.config.reloadConfig = []() {};
    callbacks.ui.context = [this]() -> QObject* { return this; };
    callbacks.ui.lifetimeGuard = [lifetimeGuard]() { return std::weak_ptr<char>(lifetimeGuard); };
    callbacks.ui.setSubscriptionUpdateRunning = [&updateRunning](bool running) {
        updateRunning = running;
    };
    callbacks.ui.appendResult = [&reportedResult, &resultReported](const OperationResult& result) {
        reportedResult = result;
        resultReported = true;
    };
    callbacks.ui.syncWindow = []() {};
    callbacks.thread.trackBackgroundThread = [](QThread* thread) {
        QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    };

    SubscriptionWorkflowCoordinator coordinator(
        SubscriptionWorkflowCoordinator::Dependencies{backgroundTasks, callbacks});

    coordinator.updateAll();
    QTRY_VERIFY(backgroundTasks.isKindActive(
        BackgroundTaskCoordinator::Kind::SubscriptionUpdate));
    QTRY_VERIFY(!sockets.isEmpty());

    coordinator.cancelActiveUpdate();

    // The token is kept for a user cancel, so the completion still arrives:
    // the result names the user, the running flag clears, and the single
    // background-task slot is free for the next task.
    QTRY_VERIFY_WITH_TIMEOUT(resultReported, 5000);
    QVERIFY(reportedResult.cancelled);
    QVERIFY2(
        reportedResult.message.contains(QStringLiteral("cancelled by user")),
        qPrintable(reportedResult.message));
    QVERIFY(!updateRunning);
    QVERIFY(!backgroundTasks.isActive());

    for (QTcpSocket* socket : sockets) {
        socket->disconnectFromHost();
        socket->deleteLater();
    }
}

QTEST_MAIN(SubscriptionWorkflowCoordinatorTests)
#include "SubscriptionWorkflowCoordinatorTests.moc"
