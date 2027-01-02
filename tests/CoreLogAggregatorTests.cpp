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
    void fingerprintNormalisesCompoundElapsedAndInboundEphemeralPorts();
    void fingerprintKeepsOutboundDestinationPortAndDistinctErrors();
    void defaultWindowCountsMinuteSpacedRepeats();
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

void CoreLogAggregatorTests::fingerprintNormalisesCompoundElapsedAndInboundEphemeralPorts()
{
    // Real lines from a day of sing-box noise: a local program connects to
    // the HTTP inbound and disconnects without a request, every few
    // minutes. The elapsed time turns compound past a minute ("1m0s",
    // "2m15s") and the client port changes every time; neither may split
    // the fingerprint.
    const QString eof = QStringLiteral(
        "ERROR[70324] [1806557891 1m0s] inbound/http[http]: process connection "
        "from 127.0.0.1:48701: read http request: EOF");
    QCOMPARE(
        CoreLogAggregator::fingerprint(eof),
        CoreLogAggregator::fingerprint(QStringLiteral(
            "ERROR[78342] [1757212946 2m15s] inbound/http[http]: process connection "
            "from 127.0.0.1:15754: read http request: EOF")));
    QCOMPARE(
        CoreLogAggregator::fingerprint(eof),
        CoreLogAggregator::fingerprint(QStringLiteral(
            "ERROR[68567] [4238585766 0ms] inbound/http[http]: process connection "
            "from 127.0.0.1:46865: read http request: EOF")));

    // A burst of cancelled inbound connections: the ephemeral port is the
    // right side of the pair, not the left.
    const QString closed = QStringLiteral(
        "ERROR[69483] [697259083 18ms] inbound/http[http]: process connection "
        "from 127.0.0.1:47830: read http request: read tcp "
        "127.0.0.1:10809->127.0.0.1:47830: use of closed network connection");
    QCOMPARE(
        CoreLogAggregator::fingerprint(closed),
        CoreLogAggregator::fingerprint(QStringLiteral(
            "ERROR[69483] [2667021753 18ms] inbound/http[http]: process connection "
            "from 127.0.0.1:47826: read http request: read tcp "
            "127.0.0.1:10809->127.0.0.1:47826: use of closed network connection")));

    // The same loopback pair without an "inbound/" prefix.
    QCOMPARE(
        CoreLogAggregator::fingerprint(QStringLiteral(
            "ERROR[71981] [1236935813 404ms] connection: connection upload "
            "handshake: read payload: read tcp 127.0.0.1:10809->127.0.0.1:50537: "
            "wsarecv: An existing connection was forcibly closed by the remote host.")),
        CoreLogAggregator::fingerprint(QStringLiteral(
            "ERROR[72998] [3282052403 407ms] connection: connection upload "
            "handshake: read payload: read tcp 127.0.0.1:10809->127.0.0.1:52220: "
            "wsarecv: An existing connection was forcibly closed by the remote host.")));
}

void CoreLogAggregatorTests::fingerprintKeepsOutboundDestinationPortAndDistinctErrors()
{
    // Outbound: the destination port is the story, only the ephemeral
    // source port is volatile.
    const QString outbound = QStringLiteral(
        "ERROR[1] [123 5.0s] connection: read tcp 192.168.1.5:54321->1.2.3.4:443: "
        "wsarecv: An existing connection was forcibly closed by the remote host.");
    QCOMPARE(
        CoreLogAggregator::fingerprint(outbound),
        CoreLogAggregator::fingerprint(QStringLiteral(
            "ERROR[2] [456 5.0s] connection: read tcp 192.168.1.5:61000->5.6.7.8:443: "
            "wsarecv: An existing connection was forcibly closed by the remote host.")));
    QVERIFY(
        CoreLogAggregator::fingerprint(outbound)
        != CoreLogAggregator::fingerprint(QStringLiteral(
               "ERROR[2] [456 5.0s] connection: read tcp 192.168.1.5:61000->5.6.7.8:8443: "
               "wsarecv: An existing connection was forcibly closed by the remote host.")));

    // Distinct errors stay distinct fingerprints: an inbound EOF, a
    // cancelled inbound read and a DNS failure are three stories.
    const QString eof = CoreLogAggregator::fingerprint(QStringLiteral(
        "ERROR[70324] [1806557891 1m0s] inbound/http[http]: process connection "
        "from 127.0.0.1:48701: read http request: EOF"));
    const QString closed = CoreLogAggregator::fingerprint(QStringLiteral(
        "ERROR[69483] [697259083 18ms] inbound/http[http]: process connection "
        "from 127.0.0.1:47830: read http request: read tcp "
        "127.0.0.1:10809->127.0.0.1:47830: use of closed network connection"));
    const QString dns = CoreLogAggregator::fingerprint(QStringLiteral(
        "ERROR[84932] [16701710 12ms] connection: open connection to "
        "collab.dingtalk.com:443 using outbound/direct[direct]: lookup "
        "collab.dingtalk.com: wsarecv: An existing connection was forcibly "
        "closed by the remote host."));
    QVERIFY(eof != closed);
    QVERIFY(eof != dns);
    QVERIFY(closed != dns);
    QVERIFY(dns.contains(QStringLiteral("collab.dingtalk.com:443")));
}

void CoreLogAggregatorTests::defaultWindowCountsMinuteSpacedRepeats()
{
    // The defaults are the production behaviour: a ten-minute window with
    // only the first occurrence verbatim, so noise repeating every few
    // minutes is counted instead of re-shown each time.
    TestClock clock(QDateTime(QDate(2027, 1, 2), QTime(8, 7, 0)));
    CoreLogAggregator aggregator(clock.reader());
    const QString line = QStringLiteral(
        "ERROR[68567] [4238585766 0ms] inbound/http[http]: process connection "
        "from 127.0.0.1:46865: read http request: EOF");

    QCOMPARE(
        aggregator.offer(QStringLiteral("core"), line, LogSeverity::Error).size(), 1);
    clock.advanceSeconds(180);
    QVERIFY(aggregator.offer(QStringLiteral("core"), line, LogSeverity::Error).isEmpty());
    clock.advanceSeconds(180);
    QVERIFY(aggregator.offer(QStringLiteral("core"), line, LogSeverity::Error).isEmpty());

    clock.advanceSeconds(241);
    const auto emissions = aggregator.offer(
        QStringLiteral("core"),
        QStringLiteral("ERROR[70000] router: UDP is not supported by outbound: proxy"),
        LogSeverity::Error);
    QCOMPARE(emissions.size(), 2);
    QCOMPARE(emissions.at(0).suppressedCount, 2);
    QCOMPARE(emissions.at(1).suppressedCount, 0);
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
