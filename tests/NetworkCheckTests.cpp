#include <QtTest>

#include "common/NetworkCheckParsing.h"
#include "common/NetworkCheckPolicy.h"
#include "common/NetworkCheckReport.h"
#include "common/NetworkCheckText.h"

namespace {

NetworkCheckReport baseReport()
{
    NetworkCheckReport report;
    report.tunEnabled = true;
    report.tunIpv6Enabled = false;
    report.autoRoute = true;
    report.strictRoute = true;
    report.udpRouting = QStringLiteral("rule");
    report.proxyExitIp = QStringLiteral("202.78.172.69");
    report.directIp = QStringLiteral("171.213.16.18");
    report.udpMappedIp = QStringLiteral("202.78.172.69");
    report.udpEndpoint = QStringLiteral("stun.cloudflare.com:3478");
    report.udpLatencyMs = 263;
    return report;
}

bool hasFinding(
    const NetworkCheckReport& report,
    NetworkCheckSeverity severity,
    const QString& titleSubstring)
{
    for (const NetworkCheckFinding& finding : report.findings) {
        if (finding.severity == severity && finding.title.contains(titleSubstring)) {
            return true;
        }
    }
    return false;
}

} // namespace

class NetworkCheckTests : public QObject
{
    Q_OBJECT

private slots:
    void traceParsingKeepsKeyValuePairs();
    void traceParsingIgnoresLinesWithoutASeparator();
    void akahelpParsingPairsTheKeys();
    void akahelpParsingIgnoresAnUnpairedTail();
    void ecsNetworkDropsThePrefixLengths();
    void ipv4Slash24RejectsNonAddresses();
    void udpInsideTheProxyIsReportedAsOk();
    void udpEqualToTheDirectBaselineIsAWarning();
    void udpWithNoAnswerIsANoticeNotASuccess();
    void udpThirdAddressInAnotherCountryIsAWarning();
    void udpThirdAddressInTheProxyCountryIsANotice();
    void udpThirdAddressWithNoCountryKeepsBothExplanations();
    void strictRouteOffIsANotice();
    void directBaselineEqualToTheExitMakesTheCheckUnusable();
    void aMissingDirectBaselineIsUnknownNotOk();
    void directUdpPolicyIsAWarning();
    void blockedUdpPolicyIsANotice();
    void tunOffIsAWarning();
    void ipv6WithoutTunIpv6IsAWarning();
    void dnsAdvertisingTheRealSubnetIsAWarning();
    void dnsAdvertisingTheProxySubnetIsOk();
    void nothingMeasuredIsNeverOk();
    void plainTextReportCarriesEveryAddress();
};

void NetworkCheckTests::traceParsingKeepsKeyValuePairs()
{
    // A verbatim shape from the live endpoint, including the trailing newline.
    const QByteArray payload =
        "fl=123abc\n"
        "h=www.cloudflare.com\n"
        "ip=202.78.172.69\n"
        "ts=1764740000.123\n"
        "loc=US\n"
        "colo=EWR\n"
        "http=http/2\n";

    const QMap<QString, QString> values = NetworkCheckParsing::parseTrace(payload);
    QCOMPARE(values.value(QStringLiteral("ip")), QStringLiteral("202.78.172.69"));
    QCOMPARE(values.value(QStringLiteral("loc")), QStringLiteral("US"));
    QCOMPARE(values.value(QStringLiteral("colo")), QStringLiteral("EWR"));
    QCOMPARE(values.value(QStringLiteral("h")), QStringLiteral("www.cloudflare.com"));
}

void NetworkCheckTests::traceParsingIgnoresLinesWithoutASeparator()
{
    const QMap<QString, QString> values =
        NetworkCheckParsing::parseTrace(QByteArray("garbage\n=orphan\nip=\n\n"));
    // "=orphan" has no key, "ip=" has an empty value -- both are dropped rather than guessed at.
    QVERIFY(values.isEmpty());
}

void NetworkCheckTests::akahelpParsingPairsTheKeys()
{
    // The exact strings the authority returned when this was measured through the proxy.
    const QStringList values{
        QStringLiteral("ip"), QStringLiteral("202.78.172.233"),
        QStringLiteral("ecs"), QStringLiteral("202.78.172.0/24/24")};

    const NetworkCheckParsing::AkahelpAnswer answer = NetworkCheckParsing::parseAkahelpTxt(values);
    QCOMPARE(answer.ip, QStringLiteral("202.78.172.233"));
    QCOMPARE(answer.ecs, QStringLiteral("202.78.172.0/24/24"));
}

void NetworkCheckTests::akahelpParsingIgnoresAnUnpairedTail()
{
    const QStringList values{
        QStringLiteral("ip"), QStringLiteral("198.51.100.7"),
        QStringLiteral("dangling")};

    const NetworkCheckParsing::AkahelpAnswer answer = NetworkCheckParsing::parseAkahelpTxt(values);
    QCOMPARE(answer.ip, QStringLiteral("198.51.100.7"));
    QVERIFY(answer.ecs.isEmpty());
}

void NetworkCheckTests::ecsNetworkDropsThePrefixLengths()
{
    QCOMPARE(NetworkCheckParsing::ecsNetwork(QStringLiteral("202.78.172.0/24/24")),
             QStringLiteral("202.78.172.0"));
    QCOMPARE(NetworkCheckParsing::ecsNetwork(QStringLiteral(" 171.213.16.0 ")),
             QStringLiteral("171.213.16.0"));
    QVERIFY(NetworkCheckParsing::ecsNetwork(QString()).isEmpty());
}

void NetworkCheckTests::ipv4Slash24RejectsNonAddresses()
{
    QCOMPARE(NetworkCheckPolicy::ipv4Slash24(QStringLiteral("202.78.172.69")), QStringLiteral("202.78.172"));
    QVERIFY(NetworkCheckPolicy::ipv4Slash24(QStringLiteral("2001:db8::1")).isEmpty());
    QVERIFY(NetworkCheckPolicy::ipv4Slash24(QStringLiteral("not-an-address")).isEmpty());
    QVERIFY(NetworkCheckPolicy::ipv4Slash24(QStringLiteral("1.2.3")).isEmpty());
}

void NetworkCheckTests::udpInsideTheProxyIsReportedAsOk()
{
    NetworkCheckReport report = baseReport();
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Ok, QStringLiteral("UDP goes through the proxy")));
    // baseReport has strict_route on, so the UDP verdict is the only finding.
    QCOMPARE(report.findings.size(), 1);
}

void NetworkCheckTests::udpEqualToTheDirectBaselineIsAWarning()
{
    NetworkCheckReport report = baseReport();
    report.udpMappedIp = report.directIp;
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("real public address")));
}

void NetworkCheckTests::udpWithNoAnswerIsANoticeNotASuccess()
{
    NetworkCheckReport report = baseReport();
    report.udpMappedIp.clear();
    report.udpError = QStringLiteral("no STUN binding response");
    NetworkCheckPolicy::evaluate(report);
    // Silence is not evidence of safety: it must not read as Ok.
    QVERIFY(!hasFinding(report, NetworkCheckSeverity::Ok, QStringLiteral("UDP")));
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Notice, QStringLiteral("cannot relay UDP")));
}

void NetworkCheckTests::udpThirdAddressInAnotherCountryIsAWarning()
{
    // The shape a real report had: a Los Angeles node, and UDP answering from Chengdu Unicom.
    NetworkCheckReport report = baseReport();
    report.proxyExitIp = QStringLiteral("84.75.216.15");
    report.proxyExitCountry = QStringLiteral("US");
    report.udpMappedIp = QStringLiteral("175.155.229.220");
    report.udpMappedCountryCode = QStringLiteral("CN");
    report.udpMappedCountry = QStringLiteral("China");
    report.udpMappedIsp = QStringLiteral("China Unicom Sichuan Province Network");
    NetworkCheckPolicy::evaluate(report);

    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("different country")));
    QVERIFY(!hasFinding(report, NetworkCheckSeverity::Notice, QStringLiteral("neither known address")));
}

void NetworkCheckTests::udpThirdAddressInTheProxyCountryIsANotice()
{
    // Same country as the node: that is the "relays UDP from its own address" shape, not a leak.
    NetworkCheckReport report = baseReport();
    report.proxyExitCountry = QStringLiteral("US");
    report.udpMappedIp = QStringLiteral("198.51.100.9");
    report.udpMappedCountryCode = QStringLiteral("US");
    report.udpMappedCountry = QStringLiteral("United States");
    report.udpMappedIsp = QStringLiteral("Example Hosting");
    NetworkCheckPolicy::evaluate(report);

    QVERIFY(hasFinding(report, NetworkCheckSeverity::Notice, QStringLiteral("third address")));
    QVERIFY(!hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("different country")));
}

void NetworkCheckTests::udpThirdAddressWithNoCountryKeepsBothExplanations()
{
    // A failed geo lookup must not turn into a verdict: both explanations stay, plus the test that
    // separates them.
    NetworkCheckReport report = baseReport();
    report.proxyExitIp = QStringLiteral("84.75.216.15");
    report.proxyExitCountry = QStringLiteral("US");
    report.udpMappedIp = QStringLiteral("175.155.229.220");
    NetworkCheckPolicy::evaluate(report);

    QVERIFY(hasFinding(report, NetworkCheckSeverity::Notice, QStringLiteral("neither known address")));
    bool mentionsDrop = false;
    for (const NetworkCheckFinding& finding : report.findings) {
        if (finding.detail.contains(QStringLiteral("Routing to drop"))) {
            mentionsDrop = true;
        }
    }
    QVERIFY(mentionsDrop);
    QVERIFY(!hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("different country")));
}

void NetworkCheckTests::strictRouteOffIsANotice()
{
    NetworkCheckReport report = baseReport();
    report.autoRoute = true;
    report.strictRoute = false;
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Notice, QStringLiteral("strict route is off")));
}

void NetworkCheckTests::directBaselineEqualToTheExitMakesTheCheckUnusable()
{
    NetworkCheckReport report = baseReport();
    report.directIp = report.proxyExitIp;
    NetworkCheckPolicy::evaluate(report);
    // The ambiguity is named first, before any UDP conclusion can be believed.
    QVERIFY(!report.findings.isEmpty());
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("cannot judge anything")));
}

void NetworkCheckTests::aMissingDirectBaselineIsUnknownNotOk()
{
    NetworkCheckReport report = baseReport();
    report.directIp.clear();
    report.directError = QStringLiteral("Connection refused");
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Unknown, QStringLiteral("direct baseline is unavailable")));
}

void NetworkCheckTests::directUdpPolicyIsAWarning()
{
    NetworkCheckReport report = baseReport();
    report.udpRouting = QStringLiteral("direct");
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("bypasses the proxy")));
}

void NetworkCheckTests::blockedUdpPolicyIsANotice()
{
    NetworkCheckReport report = baseReport();
    report.udpRouting = QStringLiteral("drop");
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Notice, QStringLiteral("deliberately blocked")));
}

void NetworkCheckTests::tunOffIsAWarning()
{
    NetworkCheckReport report = baseReport();
    report.tunEnabled = false;
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("TUN is off")));
}

void NetworkCheckTests::ipv6WithoutTunIpv6IsAWarning()
{
    NetworkCheckReport report = baseReport();
    report.tunIpv6Enabled = false;
    report.globalIpv6Addresses = QStringList{QStringLiteral("240e::1")};
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("only carries IPv4")));
}

void NetworkCheckTests::dnsAdvertisingTheRealSubnetIsAWarning()
{
    NetworkCheckReport report = baseReport();
    report.dnsEcs = QStringLiteral("171.213.16.0/24/24");
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("real subnet")));
}

void NetworkCheckTests::dnsAdvertisingTheProxySubnetIsOk()
{
    NetworkCheckReport report = baseReport();
    report.dnsEcs = QStringLiteral("202.78.172.0/24/24");
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Ok, QStringLiteral("proxy subnet")));
    QVERIFY(!hasFinding(report, NetworkCheckSeverity::Warning, QStringLiteral("real subnet")));
}

void NetworkCheckTests::nothingMeasuredIsNeverOk()
{
    NetworkCheckReport report;
    report.tunEnabled = true;
    report.udpRouting = QStringLiteral("rule");
    NetworkCheckPolicy::evaluate(report);
    QVERIFY(!report.findings.isEmpty());
    for (const NetworkCheckFinding& finding : report.findings) {
        QVERIFY(finding.severity != NetworkCheckSeverity::Ok);
    }
    // Three measurements were attempted and none answered; each says so, and none of them reads
    // as a clean bill of health.
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Unknown, QStringLiteral("direct baseline is unavailable")));
    QVERIFY(hasFinding(report, NetworkCheckSeverity::Unknown, QStringLiteral("proxy exit is unavailable")));
    QVERIFY(report.findings.size() >= 3);
}

void NetworkCheckTests::plainTextReportCarriesEveryAddress()
{
    NetworkCheckReport report = baseReport();
    report.dnsEcs = QStringLiteral("202.78.172.0/24/24");
    NetworkCheckPolicy::evaluate(report);

    const QString text = NetworkCheckText::buildPlainTextReport(report);
    QVERIFY(text.contains(QStringLiteral("proxy exit     : 202.78.172.69")));
    QVERIFY(text.contains(QStringLiteral("direct baseline: 171.213.16.18")));
    QVERIFY(text.contains(QStringLiteral("udp exit       : 202.78.172.69")));
    QVERIFY(text.contains(QStringLiteral("dns ecs        : 202.78.172.0/24/24")));
    QVERIFY(text.contains(QStringLiteral("udp routing    : rule")));
    QVERIFY(text.contains(QStringLiteral("[OK] ")));
    QVERIFY(!text.contains(QStringLiteral("[W] ")));
}

QTEST_MAIN(NetworkCheckTests)

#include "NetworkCheckTests.moc"
