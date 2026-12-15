#include <QtTest/QtTest>

#include "persistence/IConfigRepository.h"
#include "services/SubscriptionService.h"
#include "subscription/SubscriptionUrlImportService.h"

class MemoryConfigRepository final : public IConfigRepository {
public:
    Config load() override { return config; }

    bool save(const Config& value) override
    {
        ++saveCount;
        config = value;
        return true;
    }

    QString lastLoadError() const override { return {}; }
    QString lastSaveError() const override { return {}; }

    Config config;
    int saveCount = 0;
};

class SubscriptionUrlImportServiceTests : public QObject {
    Q_OBJECT

private slots:
    void prepareImportAddsUniqueSubscriptionUrls();
    void prepareImportReusesExistingSubscriptionsCaseInsensitively();
    void cancelledImportSavesNothingAndWordsTheReason();
};

void SubscriptionUrlImportServiceTests::prepareImportAddsUniqueSubscriptionUrls()
{
    MemoryConfigRepository repository;
    SubscriptionService subscriptionService(repository);
    SubscriptionUrlImportService importService(
        repository,
        subscriptionService,
        [](Config&, const QStringList&) {
            return OperationResult::ok();
        });

    Config config;
    const SubscriptionUrlImportService::ImportPlan plan = importService.prepareImport(
        config,
        QStringLiteral("https://example.com/sub\nHTTPS://EXAMPLE.com/sub\nnot a url\nhttps://other.test/path"));

    QCOMPARE(plan.subscriptionIds.size(), 2);
    QCOMPARE(plan.subscriptions.size(), 2);
    QCOMPARE(plan.subscriptions.at(0).url, QStringLiteral("https://example.com/sub"));
    QCOMPARE(plan.subscriptions.at(0).remarks, QStringLiteral("example.com"));
    QCOMPARE(plan.subscriptions.at(1).url, QStringLiteral("https://other.test/path"));
    QCOMPARE(plan.subscriptions.at(1).remarks, QStringLiteral("other.test"));
    QCOMPARE(plan.lastSubscriptionId, plan.subscriptionIds.constLast());
}

void SubscriptionUrlImportServiceTests::prepareImportReusesExistingSubscriptionsCaseInsensitively()
{
    MemoryConfigRepository repository;
    SubscriptionService subscriptionService(repository);
    SubscriptionUrlImportService importService(
        repository,
        subscriptionService,
        [](Config&, const QStringList&) {
            return OperationResult::ok();
        });

    Config config;
    SubItem existing;
    existing.url = QStringLiteral("https://example.com/sub");
    existing.enabled = false;
    config.collection().subscriptions.append(existing);

    const SubscriptionUrlImportService::ImportPlan plan = importService.prepareImport(
        config,
        QStringLiteral("HTTPS://EXAMPLE.COM/sub"));

    QCOMPARE(plan.subscriptionIds.size(), 1);
    QCOMPARE(plan.subscriptions.size(), 1);
    QVERIFY(!plan.subscriptions.at(0).id.trimmed().isEmpty());
    QCOMPARE(plan.subscriptionIds.constFirst(), plan.subscriptions.at(0).id);
    QCOMPARE(plan.subscriptions.at(0).remarks, QStringLiteral("example.com"));
    QVERIFY(plan.subscriptions.at(0).enabled);
}

void SubscriptionUrlImportServiceTests::cancelledImportSavesNothingAndWordsTheReason()
{
    // Cancelling while the plan is being prepared must not save the
    // subscriptions anyway: the check sits before saveSubscriptions, the
    // commit point, and the wording names the reason.
    MemoryConfigRepository repository;
    SubscriptionService subscriptionService(repository);
    bool updateCalled = false;
    SubscriptionUrlImportService importService(
        repository,
        subscriptionService,
        [&updateCalled](Config&, const QStringList&) {
            updateCalled = true;
            return OperationResult::ok();
        });
    importService.setCancellationReasonProvider([]() {
        return SubscriptionUrlImportService::CancellationReason::User;
    });

    Config config;
    const OperationResult result = importService.importAndUpdate(
        config, QStringLiteral("https://example.com/sub"));

    QVERIFY(!result.success);
    QVERIFY(result.cancelled);
    QVERIFY2(result.message.contains(QStringLiteral("cancelled by user")),
             qPrintable(result.message));
    QCOMPARE(repository.saveCount, 0);
    QVERIFY(config.collection().subscriptions.isEmpty());
    QVERIFY(!updateCalled);
}

QTEST_MAIN(SubscriptionUrlImportServiceTests)
#include "SubscriptionUrlImportServiceTests.moc"
