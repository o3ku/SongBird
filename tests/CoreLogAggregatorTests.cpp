#include <QtTest>

#include <functional>
#include <memory>

#include <QDateTime>
#include <QString>

#include "common/CoreLogAggregator.h"

namespace {

// Same hand-moved clock shape as LogFileWriterTests: the aggregator takes its
// clock by value, so the test shares the moment through a shared_ptr.
class TestClock {
public:
    explicit TestClock(const QDateTime& start)
        : moment_(std::make_shared<QDateTime>(start))
    {
    }

    void advanceSeconds(int seconds)
    {
        *moment_ = moment_->addSecs(seconds);
    }

    std::function<QDateTime()> reader() const
    {
        const std::shared_ptr<QDateTime> moment = moment_;
        return [moment]() { return *moment; };
    }

private:
    std::shared_ptr<QDateTime> moment_;
};

QString dialTimeoutLine(const QString& address, int timer, qint64 connectionId)
{
    return QStringLiteral(
               "ERROR[%1] [%2 5.0s] connection: open connection to %3:3425 using "
               "outbound/direct[direct]: dial tcp %3:3425: i/o timeout")
        .arg(timer)
        .arg(connectionId)
        .arg(address);
}

} // namespace

class CoreLogAggregatorTests : public QObject {
    Q_OBJECT

private slots:
    void fingerprintNormalisesVolatileParts();
    void fingerprintKeepsPortAndMessage();
    void firstOccurrencesPassVerbatimThenRepeatsAreCounted();
    void summarySurfacesOnNextLineAfterWindowExpires();
    void distinctLinesAreNotAggregatedTogether();
    void sourceTagsAggregateSeparately();
};

void CoreLogAggregatorTests::fingerprintNormalisesVolatileParts()
{
    // The measured flood: one dial timeout per node, differing only in the
    // core timer, the connection id and the target address.
    QCOMPARE(
        CoreLogAggregator::fingerprint(dialTimeoutLine(QStringLiteral("1.2.3.4"), 514383, 2674944646LL)),
        CoreLogAggregator::fingerprint(dialTimeoutLine(QStringLiteral("5.6.7.8"), 514384, 67973149LL)));
}

void CoreLogAggregatorTests::fingerprintKeepsPortAndMessage()
{
    const QString dial = CoreLogAggregator::fingerprint(
        dialTimeoutLine(QStringLiteral("1.2.3.4"), 514383, 2674944646LL));
    QVERIFY(dial.contains(QStringLiteral(":3425")));
    QVERIFY(dial.contains(QStringLiteral("i/o timeout")));
    QVERIFY(
        dial != CoreLogAggregator::fingerprint(
                    QStringLiteral("ERROR[514383] router: UDP is not supported by outbound: proxy")));
}

void CoreLogAggregatorTests::firstOccurrencesPassVerbatimThenRepeatsAreCounted()
{
    TestClock clock(QDateTime(QDate(2026, 12, 23), QTime(19, 45, 0)));
    CoreLogAggregator aggregator(clock.reader(), 60, 3);

    for (int i = 0; i < 3; ++i) {
        const auto emissions = aggregator.offer(
            QStringLiteral("core"),
            dialTimeoutLine(QStringLiteral("1.2.3.4"), 514383 + i, 1000 + i),
            LogSeverity::Error);
        QCOMPARE(emissions.size(), 1);
        QCOMPARE(emissions.constFirst().suppressedCount, 0);
    }

    // The rest of the batch is counted, not shown.
    for (int i = 0; i < 248; ++i) {
        const auto emissions = aggregator.offer(
            QStringLiteral("core"),
            dialTimeoutLine(QStringLiteral("9.9.9.9"), 514400 + i, 2000 + i),
            LogSeverity::Error);
        QVERIFY(emissions.isEmpty());
    }
}

void CoreLogAggregatorTests::summarySurfacesOnNextLineAfterWindowExpires()
{
    TestClock clock(QDateTime(QDate(2026, 12, 23), QTime(19, 45, 0)));
    CoreLogAggregator aggregator(clock.reader(), 60, 3);

    for (int i = 0; i < 10; ++i) {
        aggregator.offer(
            QStringLiteral("core"),
            dialTimeoutLine(QStringLiteral("1.2.3.4"), 514383 + i, 1000 + i),
            LogSeverity::Error);
    }

    clock.advanceSeconds(61);
    const auto emissions = aggregator.offer(
        QStringLiteral("core"),
        QStringLiteral("ERROR[514500] router: UDP is not supported by outbound: proxy"),
        LogSeverity::Error);

    // The expired summary comes first, then the new line verbatim.
    QCOMPARE(emissions.size(), 2);
    QCOMPARE(emissions.at(0).suppressedCount, 7);
    QCOMPARE(emissions.at(0).severity, LogSeverity::Error);
    QVERIFY(emissions.at(0).line.contains(QStringLiteral("i/o timeout")));
    QCOMPARE(emissions.at(1).suppressedCount, 0);
    QVERIFY(emissions.at(1).line.contains(QStringLiteral("UDP is not supported")));
}

void CoreLogAggregatorTests::distinctLinesAreNotAggregatedTogether()
{
    TestClock clock(QDateTime(QDate(2026, 12, 23), QTime(19, 45, 0)));
    CoreLogAggregator aggregator(clock.reader(), 60, 1);

    QCOMPARE(
        aggregator
            .offer(QStringLiteral("core"), QStringLiteral("ERROR[1] first problem"), LogSeverity::Error)
            .size(),
        1);
    QCOMPARE(
        aggregator
            .offer(QStringLiteral("core"), QStringLiteral("ERROR[2] second problem"), LogSeverity::Error)
            .size(),
        1);
    // A repeat of the first is suppressed even though the second intervened.
    QVERIFY(aggregator
                .offer(QStringLiteral("core"), QStringLiteral("ERROR[3] first problem"), LogSeverity::Error)
                .isEmpty());
}

void CoreLogAggregatorTests::sourceTagsAggregateSeparately()
{
    TestClock clock(QDateTime(QDate(2026, 12, 23), QTime(19, 45, 0)));
    CoreLogAggregator aggregator(clock.reader(), 60, 1);
    const QString line = QStringLiteral("ERROR[1] same text");

    QCOMPARE(aggregator.offer(QStringLiteral("core"), line, LogSeverity::Error).size(), 1);
    QCOMPARE(aggregator.offer(QStringLiteral("tun-compat"), line, LogSeverity::Error).size(), 1);
    QVERIFY(aggregator.offer(QStringLiteral("core"), line, LogSeverity::Error).isEmpty());
}

QTEST_MAIN(CoreLogAggregatorTests)
#include "CoreLogAggregatorTests.moc"
