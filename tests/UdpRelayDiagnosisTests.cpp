#include <QtTest>

#include <QElapsedTimer>
#include <QUdpSocket>

#include "app/UdpRelayDiagnosisCoordinator.h"
#include "app/UdpRelayDiagnosisLogic.h"
#include "app/UdpRelayProbe.h"

namespace {

constexpr quint16 kStunBindingSuccess = 0x0101;
constexpr quint32 kStunMagicCookie = 0x2112A442;
constexpr int kTransactionIdBytes = 12;
constexpr int kStunHeaderBytes = 20;
// Short enough that the silent branches finish inside a test, long enough that a loopback answer
// is never mistaken for a timeout on a loaded CI box.
constexpr int kTestEndpointTimeoutMs = 400;
// What the silence assertion allows the measured wait to fall short of the budget by: the probe's
// timer is a precise one, so this covers the timer's millisecond rounding and the elapsed clock's
// own truncation, not a coarse timer's 5% window (which on macOS was enough to fail a 1 ms slack).
constexpr int kTimerSlackMs = 20;

QByteArray stunBindingResponse(const QByteArray& request)
{
    QByteArray response;
    response.append(static_cast<char>((kStunBindingSuccess >> 8) & 0xFF));
    response.append(static_cast<char>(kStunBindingSuccess & 0xFF));
    response.append(char(0)); // attribute length: nothing declared, the header is enough to match
    response.append(char(0));
    response.append(static_cast<char>((kStunMagicCookie >> 24) & 0xFF));
    response.append(static_cast<char>((kStunMagicCookie >> 16) & 0xFF));
    response.append(static_cast<char>((kStunMagicCookie >> 8) & 0xFF));
    response.append(static_cast<char>(kStunMagicCookie & 0xFF));
    response.append(request.mid(8, kTransactionIdBytes));
    return response;
}

// A STUN server that lives in the test process. `answers` false makes it a black hole, which is
// what a node that cannot relay UDP looks like from here.
struct FakeStunServer {
    QUdpSocket socket;
    bool answers = true;

    bool listen()
    {
        return socket.bind(QHostAddress(QHostAddress::LocalHost), 0);
    }

    quint16 port() const
    {
        return socket.localPort();
    }

    void pump()
    {
        while (socket.hasPendingDatagrams()) {
            QByteArray request;
            request.resize(static_cast<int>(socket.pendingDatagramSize()));
            QHostAddress sender;
            quint16 senderPort = 0;
            const qint64 read = socket.readDatagram(request.data(), request.size(), &sender, &senderPort);
            if (read < 0) {
                break;
            }
            request.truncate(static_cast<int>(read));
            if (answers) {
                socket.writeDatagram(stunBindingResponse(request), sender, senderPort);
            }
        }
    }
};

UdpRelayDiagnosisLogic::Inputs makeInputs(bool tunEnabled, const QString& policy, bool answered)
{
    UdpRelayDiagnosisLogic::Inputs inputs;
    inputs.tunEnabled = tunEnabled;
    inputs.udpRouting = policy;
    inputs.probeAnswered = answered;
    return inputs;
}

// Everything a test needs to read back from the coordinator, and nothing it has to stand up.
struct CoordinatorHarness {
    bool tunEnabled = true;
    QString policy = QStringLiteral("rule");
    // The host's persisted one-shot, standing in for the .state.json flag.
    bool noticeGiven = false;
    QStringList notices;
    QStringList logLines;
    QStringList warnings;

    UdpRelayDiagnosisCoordinator::Dependencies dependencies()
    {
        return UdpRelayDiagnosisCoordinator::Dependencies{
            [this]() { return tunEnabled; },
            [this]() { return policy; },
            [this]() { return noticeGiven; },
            [this]() { noticeGiven = true; },
            [this](const QString&, const QString& message) { notices.append(message); },
            [this](const QString& message, bool warning) {
                logLines.append(message);
                if (warning) {
                    warnings.append(message);
                }
            }};
    }
};

} // namespace

class UdpRelayDiagnosisTests : public QObject
{
    Q_OBJECT

private slots:
    void logicSkipsWhenTunIsOff();
    void logicSkipsWhenThePolicyDoesNotRelayUdp();
    void logicReportsUnconfirmedWhenTheProbeIsSilent();
    void logicReportsRelayedWhenTheProbeAnswers();
    void bindingRequestCarriesTheMagicCookieAndTheTransactionId();
    void bindingSuccessRequiresTheSameTransactionId();
    void probeReportsAnAnswerFromAServer();
    void probeReportsSilenceWhenNothingAnswers();
    void coordinatorWarnsOnlyOnceEvenAfterANewSession();
    void coordinatorStaysSilentWhenTheNodeRelaysUdp();
};

void UdpRelayDiagnosisTests::logicSkipsWhenTunIsOff()
{
    // TUN off means no promise was made, so a silent probe on a policy of "rule" is not news.
    QCOMPARE(
        UdpRelayDiagnosisLogic::evaluate(makeInputs(false, QStringLiteral("rule"), false)),
        UdpRelayDiagnosisLogic::Status::NotChecked);
}

void UdpRelayDiagnosisTests::logicSkipsWhenThePolicyDoesNotRelayUdp()
{
    // "direct" is the leak this feature exists to catch, but it is a settings-page problem: a
    // "your node cannot relay UDP" tray message about a policy the user picked herself is noise.
    for (const QString& policy : {QStringLiteral("direct"),
                                  QStringLiteral("drop"),
                                  QStringLiteral("unreachable"),
                                  QStringLiteral("reply"),
                                  QStringLiteral("custom")}) {
        QCOMPARE(
            UdpRelayDiagnosisLogic::evaluate(makeInputs(true, policy, false)),
            UdpRelayDiagnosisLogic::Status::NotChecked);
        QVERIFY(!UdpRelayDiagnosisLogic::policyRelaysUdp(policy));
    }
    QVERIFY(UdpRelayDiagnosisLogic::policyRelaysUdp(QStringLiteral("Rule")));
    QVERIFY(UdpRelayDiagnosisLogic::policyRelaysUdp(QStringLiteral(" rule ")));
}

void UdpRelayDiagnosisTests::logicReportsUnconfirmedWhenTheProbeIsSilent()
{
    QCOMPARE(
        UdpRelayDiagnosisLogic::evaluate(makeInputs(true, QStringLiteral("rule"), false)),
        UdpRelayDiagnosisLogic::Status::Unconfirmed);
}

void UdpRelayDiagnosisTests::logicReportsRelayedWhenTheProbeAnswers()
{
    QCOMPARE(
        UdpRelayDiagnosisLogic::evaluate(makeInputs(true, QStringLiteral("rule"), true)),
        UdpRelayDiagnosisLogic::Status::Relayed);
}

void UdpRelayDiagnosisTests::bindingRequestCarriesTheMagicCookieAndTheTransactionId()
{
    const QByteArray transactionId = QByteArray::fromHex("00112233445566778899aabb");
    const QByteArray request = UdpRelayProbe::buildBindingRequest(transactionId);

    QCOMPARE(request.size(), kStunHeaderBytes);
    QCOMPARE(static_cast<quint8>(request.at(0)), quint8(0x00));
    QCOMPARE(static_cast<quint8>(request.at(1)), quint8(0x01));
    QCOMPARE(request.mid(8, kTransactionIdBytes), transactionId);
    // The magic cookie is what makes the request parseable at all; a server that does not see it
    // treats the datagram as garbage, which would look exactly like a node that cannot relay UDP.
    QCOMPARE(request.mid(4, 4), QByteArray::fromHex("2112a442"));
}

void UdpRelayDiagnosisTests::bindingSuccessRequiresTheSameTransactionId()
{
    const QByteArray ours = QByteArray::fromHex("00112233445566778899aabb");
    const QByteArray theirs = QByteArray::fromHex("ffeeddccbbaa998877665544");

    QByteArray request = UdpRelayProbe::buildBindingRequest(ours);
    const QByteArray response = stunBindingResponse(request);
    QVERIFY(UdpRelayProbe::isBindingSuccess(response, ours));
    // The transaction id is the anti-spoofing story: a same-shaped answer to somebody else's
    // request says nothing about this machine's path.
    QVERIFY(!UdpRelayProbe::isBindingSuccess(response, theirs));
    QVERIFY(!UdpRelayProbe::isBindingSuccess(response.left(kStunHeaderBytes - 1), ours));

    QByteArray requestMessage = response;
    requestMessage[1] = char(0x02); // binding *error*, not success
    QVERIFY(!UdpRelayProbe::isBindingSuccess(requestMessage, ours));
}

void UdpRelayDiagnosisTests::probeReportsAnAnswerFromAServer()
{
    FakeStunServer server;
    QVERIFY(server.listen());

    UdpRelayProbe probe(QList<UdpRelayProbe::Endpoint>{UdpRelayProbe::Endpoint{QStringLiteral("127.0.0.1"), server.port()}});
    probe.setEndpointTimeoutMs(kTestEndpointTimeoutMs);
    int finishedCount = 0;
    UdpRelayProbe::Result result;
    connect(&probe, &UdpRelayProbe::finished, this, [&](const UdpRelayProbe::Result& value) {
        ++finishedCount;
        result = value;
    });

    probe.start();
    QTRY_VERIFY_WITH_TIMEOUT(finishedCount > 0 || server.socket.hasPendingDatagrams(), 4000);
    server.pump();
    QTRY_VERIFY_WITH_TIMEOUT(finishedCount > 0, 4000);

    QVERIFY2(result.answered, qPrintable(result.error));
    QCOMPARE(result.endpoint, QStringLiteral("127.0.0.1:%1").arg(server.port()));
}

void UdpRelayDiagnosisTests::probeReportsSilenceWhenNothingAnswers()
{
    // Bound but mute: a closed port would answer with ICMP unreachable and turn this into a
    // different test.
    FakeStunServer server;
    server.answers = false;
    QVERIFY(server.listen());

    UdpRelayProbe probe(QList<UdpRelayProbe::Endpoint>{UdpRelayProbe::Endpoint{QStringLiteral("127.0.0.1"), server.port()}});
    probe.setEndpointTimeoutMs(kTestEndpointTimeoutMs);
    int finishedCount = 0;
    UdpRelayProbe::Result result;
    connect(&probe, &UdpRelayProbe::finished, this, [&](const UdpRelayProbe::Result& value) {
        ++finishedCount;
        result = value;
    });

    probe.start();
    QTRY_VERIFY_WITH_TIMEOUT(finishedCount > 0, 4000);

    QVERIFY(!result.answered);
    QVERIFY(!result.error.isEmpty());
    // The whole budget was spent before the verdict, give or take the timer's own granularity and
    // the elapsed clock's rounding -- never the budget less a visible slice, which would mean the
    // probe gave up early and called it a timeout.
    QVERIFY2(result.latencyMs >= kTestEndpointTimeoutMs - kTimerSlackMs,
        qPrintable(QStringLiteral("%1 ms against a %2 ms budget")
                       .arg(result.latencyMs).arg(kTestEndpointTimeoutMs)));
}

void UdpRelayDiagnosisTests::coordinatorWarnsOnlyOnceEvenAfterANewSession()
{
    FakeStunServer server;
    server.answers = false;
    QVERIFY(server.listen());

    CoordinatorHarness harness;
    UdpRelayDiagnosisCoordinator coordinator(harness.dependencies());
    coordinator.setProbeEndpoints({UdpRelayProbe::Endpoint{QStringLiteral("127.0.0.1"), server.port()}});
    coordinator.setProbeTimeoutMs(kTestEndpointTimeoutMs);

    coordinator.noteSessionActivated();
    QTRY_COMPARE_WITH_TIMEOUT(harness.notices.size(), 1, 5000);
    QCOMPARE(harness.warnings.size(), 1);
    QVERIFY(harness.warnings.first().contains(QStringLiteral("failed")));

    // Same session, the activation retried by the host: one notice.
    coordinator.noteSessionActivated();
    QTest::qWait(50);
    QCOMPARE(harness.notices.size(), 1);
    QCOMPARE(harness.warnings.size(), 1);

    // A new session probes again and logs the failure again, but the prompt is global and
    // one-shot: the user has already seen the explanation.
    QVERIFY(harness.noticeGiven);
    coordinator.noteSessionStopped();
    coordinator.noteSessionActivated();
    QTRY_COMPARE_WITH_TIMEOUT(harness.warnings.size(), 2, 5000);
    QCOMPARE(harness.notices.size(), 1);
}

void UdpRelayDiagnosisTests::coordinatorStaysSilentWhenTheNodeRelaysUdp()
{
    FakeStunServer server;
    QVERIFY(server.listen());

    CoordinatorHarness harness;
    UdpRelayDiagnosisCoordinator coordinator(harness.dependencies());
    coordinator.setProbeEndpoints({UdpRelayProbe::Endpoint{QStringLiteral("127.0.0.1"), server.port()}});
    coordinator.setProbeTimeoutMs(kTestEndpointTimeoutMs);

    coordinator.noteSessionActivated();

    // Pump the fake server until the probe reports, then check nothing was said to the user.
    QElapsedTimer deadline;
    deadline.start();
    while (harness.logLines.isEmpty() && deadline.elapsed() < 4000) {
        server.pump();
        QTest::qWait(10);
    }

    QVERIFY(!harness.logLines.isEmpty());
    QVERIFY(harness.warnings.isEmpty());
    QVERIFY(harness.notices.isEmpty());
    QVERIFY(harness.logLines.first().contains(QStringLiteral("UDP relay check passed")));
}

QTEST_MAIN(UdpRelayDiagnosisTests)

#include "UdpRelayDiagnosisTests.moc"
