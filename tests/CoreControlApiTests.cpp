#include <QtTest>

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>

#include "common/LoopbackControlEndpoint.h"
#include "domain/models/Config.h"
#include "persistence/JsonConfigStateSerialization.h"
#include "services/CoreControlApiClient.h"
#include "services/CoreControlApiParsing.h"

class CoreControlApiTests : public QObject {
    Q_OBJECT

private slots:
    void parseProxyNowReadsCurrentSelection();
    void parseProxyNowRejectsMissingOrMalformedSelection();
    void parseTrafficReadsUpAndDownRates();
    void parseTrafficRejectsMalformedRates();
    void parseConnectionsReadsTotalsAndCount();
    void parseConnectionsTreatsNullConnectionsAsZero();
    void parseConnectionsRejectsMalformedTotals();
    void parseConnectionDetailsNormalisesBothCoreShapes();
    void parseConnectionsSnapshotReadsTotalsAndDetailsTogether();
    void clientSkipsConnectionDetailsWhileUnwanted();
    void generateEndpointProducesUsablePortAndSecret();
    void generateSecretIsHexAndUniquePerCall();
    void findFreeLoopbackPortHonoursExclusions();
    void showRealtimeTrafficDefaultsOffAndRoundTripsThroughState();
    void logToFileDefaultsOnAndOptOutRoundTripsThroughState();
    void autoBackupDefaultsOnAndOptOutRoundTripsThroughState();
    void clientRefusesInvalidBaseUrlAndStopsCleanly();
    void clientTrustsEndpointOnlyAfterSecretValidation();
    void clientIgnoresImpostorEndpointThatAcceptsWrongSecret();
    void clientClearsSelectionWhenSelectionPollFails();
};

namespace {

// A minimal Clash-API stand-in. With enforceSecret on it behaves like
// sing-box/mihomo with a secret configured (401 for anything but the
// exact bearer token); with it off it is the squatter/foreign API that
// answers every request, wrong secret included.
class FakeControlApi : public QObject {
public:
    explicit FakeControlApi(QObject* parent = nullptr)
        : QObject(parent)
        , server_(new QTcpServer(this))
    {
        connect(server_, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket* socket = server_->nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    buffers_[socket] += socket->readAll();
                    if (!buffers_.value(socket).contains("\r\n\r\n")) {
                        return;
                    }
                    const QByteArray request = buffers_.take(socket);
                    respond(socket, request);
                });
                connect(socket, &QTcpSocket::disconnected,
                    socket, &QObject::deleteLater);
            }
        });
    }

    bool listen()
    {
        return server_->listen(QHostAddress::LocalHost, 0);
    }

    int port() const
    {
        return server_->serverPort();
    }

    bool enforceSecret = true;
    int selectionStatus = 200;
    QString secret = QStringLiteral("test-secret");

private:
    void respond(QTcpSocket* socket, const QByteArray& request)
    {
        const QString text = QString::fromLatin1(request);
        const QString path = text.section(QLatin1Char(' '), 1, 1);
        int status = 200;
        QByteArray body;
        if (enforceSecret
            && !text.contains(QStringLiteral("Authorization: Bearer %1\r\n").arg(secret))) {
            status = 401;
            body = QByteArrayLiteral("{\"message\":\"unauthorized\"}");
        } else if (path.startsWith(QStringLiteral("/proxies/"))) {
            status = selectionStatus;
            body = status == 200
                ? QByteArrayLiteral("{\"name\":\"proxy\",\"now\":\"node-a\"}")
                : QByteArrayLiteral("{\"message\":\"not found\"}");
        } else {
            body = QByteArrayLiteral(
                "{\"uploadTotal\":1000,\"downloadTotal\":2000,\"connections\":[]}");
        }
        const QByteArray response = QByteArrayLiteral("HTTP/1.1 ")
            + QByteArray::number(status) + QByteArrayLiteral(" X\r\n")
            + QByteArrayLiteral("Content-Type: application/json\r\n")
            + QByteArrayLiteral("Content-Length: ") + QByteArray::number(body.size())
            + QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + body;
        socket->write(response);
        socket->disconnectFromHost();
    }

    QTcpServer* server_ = nullptr;
    QHash<QTcpSocket*, QByteArray> buffers_;
};

CoreControlApiClient::Endpoint endpointFor(const FakeControlApi& api)
{
    CoreControlApiClient::Endpoint endpoint;
    endpoint.baseUrl = QUrl(QStringLiteral("http://127.0.0.1:%1").arg(api.port()));
    endpoint.secret = api.secret;
    endpoint.proxyGroup = QStringLiteral("proxy");
    endpoint.pollIntervalMs = 250;
    return endpoint;
}

} // namespace

void CoreControlApiTests::parseProxyNowReadsCurrentSelection()
{
    const QByteArray payload = QByteArrayLiteral(
        "{\"name\":\"proxy\",\"type\":\"Selector\","
        "\"now\":\"node-a\",\"all\":[\"node-a\",\"node-b\"]}");
    const std::optional<QString> now = CoreControlApiParsing::parseProxyNow(payload);
    QVERIFY(now.has_value());
    QCOMPARE(*now, QStringLiteral("node-a"));
}

void CoreControlApiTests::parseProxyNowRejectsMissingOrMalformedSelection()
{
    QVERIFY(!CoreControlApiParsing::parseProxyNow(QByteArray()).has_value());
    QVERIFY(!CoreControlApiParsing::parseProxyNow(QByteArrayLiteral("not json")).has_value());
    QVERIFY(!CoreControlApiParsing::parseProxyNow(QByteArrayLiteral("[1,2]")).has_value());
    // An error document from the core, and a group with nothing selected.
    QVERIFY(!CoreControlApiParsing::parseProxyNow(
                 QByteArrayLiteral("{\"message\":\"not found\"}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseProxyNow(QByteArrayLiteral("{\"now\":\"\"}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseProxyNow(QByteArrayLiteral("{\"now\":42}"))
                 .has_value());
}

void CoreControlApiTests::parseTrafficReadsUpAndDownRates()
{
    const std::optional<CoreControlApiParsing::TrafficRates> rates =
        CoreControlApiParsing::parseTraffic(QByteArrayLiteral("{\"up\":1024,\"down\":2048}"));
    QVERIFY(rates.has_value());
    QCOMPARE(rates->upBytesPerSecond, qint64(1024));
    QCOMPARE(rates->downBytesPerSecond, qint64(2048));
}

void CoreControlApiTests::parseTrafficRejectsMalformedRates()
{
    QVERIFY(!CoreControlApiParsing::parseTraffic(QByteArrayLiteral("{\"up\":1024}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseTraffic(
                 QByteArrayLiteral("{\"up\":-1,\"down\":0}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseTraffic(
                 QByteArrayLiteral("{\"up\":\"fast\",\"down\":0}"))
                 .has_value());
}

void CoreControlApiTests::parseConnectionsReadsTotalsAndCount()
{
    // Totals past 2^31: a day of traffic outgrows a 32-bit counter, and the
    // rate differencing must not see the value wrap.
    const QByteArray payload = QByteArrayLiteral(
        "{\"uploadTotal\":3000000000,\"downloadTotal\":5000000000,"
        "\"connections\":[{\"id\":\"a\"},{\"id\":\"b\"},{\"id\":\"c\"}]}");
    const std::optional<CoreControlApiParsing::ConnectionsTotals> totals =
        CoreControlApiParsing::parseConnections(payload);
    QVERIFY(totals.has_value());
    QCOMPARE(totals->uploadTotalBytes, qint64(3000000000LL));
    QCOMPARE(totals->downloadTotalBytes, qint64(5000000000LL));
    QCOMPARE(totals->connectionCount, 3);
}

void CoreControlApiTests::parseConnectionsTreatsNullConnectionsAsZero()
{
    const std::optional<CoreControlApiParsing::ConnectionsTotals> totals =
        CoreControlApiParsing::parseConnections(QByteArrayLiteral(
            "{\"uploadTotal\":0,\"downloadTotal\":0,\"connections\":null}"));
    QVERIFY(totals.has_value());
    QCOMPARE(totals->connectionCount, 0);
}

void CoreControlApiTests::parseConnectionsRejectsMalformedTotals()
{
    QVERIFY(!CoreControlApiParsing::parseConnections(
                 QByteArrayLiteral("{\"connections\":[]}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseConnections(QByteArrayLiteral(
                 "{\"uploadTotal\":1,\"downloadTotal\":2}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseConnections(QByteArrayLiteral(
                 "{\"uploadTotal\":-1,\"downloadTotal\":2,\"connections\":[]}"))
                 .has_value());
    QVERIFY(!CoreControlApiParsing::parseConnections(QByteArrayLiteral(
                 "{\"uploadTotal\":1,\"downloadTotal\":2,\"connections\":{}}"))
                 .has_value());
}

// The 1 Hz poll reads totals and detail rows from one parse, and skips
// building the rows while nobody is looking at the table. The count must
// still be real when details are skipped: the status bar shows it.
void CoreControlApiTests::parseConnectionsSnapshotReadsTotalsAndDetailsTogether()
{
    const QByteArray payload = QByteArrayLiteral(
        "{\"uploadTotal\":1000,\"downloadTotal\":2000,\"connections\":["
        "{\"id\":\"a\",\"upload\":10,\"download\":20,"
        "\"metadata\":{\"host\":\"a.example\"}},"
        "{\"id\":\"b\",\"upload\":30,\"download\":40,"
        "\"metadata\":{\"host\":\"b.example\"}}]}");

    const auto withDetails =
        CoreControlApiParsing::parseConnectionsSnapshot(payload, true);
    QVERIFY(withDetails.has_value());
    QCOMPARE(withDetails->totals.uploadTotalBytes, qint64(1000));
    QCOMPARE(withDetails->totals.connectionCount, 2);
    QCOMPARE(withDetails->connections.size(), 2);
    QCOMPARE(withDetails->connections.at(0).host, QStringLiteral("a.example"));
    QCOMPARE(withDetails->connections.at(1).downloadBytes, qint64(40));

    const auto totalsOnly =
        CoreControlApiParsing::parseConnectionsSnapshot(payload, false);
    QVERIFY(totalsOnly.has_value());
    QCOMPARE(totalsOnly->totals.connectionCount, 2);
    QVERIFY(totalsOnly->connections.isEmpty());

    QVERIFY(!CoreControlApiParsing::parseConnectionsSnapshot(
                 QByteArrayLiteral("{\"connections\":[]}"), true)
                 .has_value());
}

// While the connections panel is hidden the client must not emit detail
// rows, but the totals poll (traffic rate, count) keeps running; when the
// panel appears, details flow again without a restart.
void CoreControlApiTests::clientSkipsConnectionDetailsWhileUnwanted()
{
    FakeControlApi api;
    QVERIFY(api.listen());
    CoreControlApiClient client;
    QSignalSpy trafficSpy(&client, &CoreControlApiClient::trafficUpdated);
    QSignalSpy connectionsSpy(&client, &CoreControlApiClient::connectionsUpdated);

    bool detailsWanted = false;
    client.setConnectionDetailsWanted([&detailsWanted]() { return detailsWanted; });
    client.start(endpointFor(api));
    QTRY_VERIFY_WITH_TIMEOUT(trafficSpy.count() >= 2, 3000);
    QCOMPARE(connectionsSpy.count(), 0);

    detailsWanted = true;
    client.pollNow();
    QTRY_VERIFY_WITH_TIMEOUT(connectionsSpy.count() >= 1, 3000);
    client.stop();
}

void CoreControlApiTests::generateEndpointProducesUsablePortAndSecret()
{
    const LoopbackControlEndpoint::Endpoint endpoint = LoopbackControlEndpoint::generate();
    QVERIFY(endpoint.isValid());
    QCOMPARE(endpoint.baseUrl().host(), QStringLiteral("127.0.0.1"));
    QCOMPARE(endpoint.baseUrl().port(), endpoint.port);
    QCOMPARE(endpoint.secret.size(), 64);
}

void CoreControlApiTests::generateSecretIsHexAndUniquePerCall()
{
    const QString first = LoopbackControlEndpoint::generateSecret();
    const QString second = LoopbackControlEndpoint::generateSecret();
    QVERIFY(first != second);
    QVERIFY(QRegularExpression(QStringLiteral("^[0-9a-f]{64}$")).match(first).hasMatch());
    QCOMPARE(LoopbackControlEndpoint::generateSecret(16).size(), 32);
    QVERIFY(LoopbackControlEndpoint::generateSecret(0).isEmpty());
}

void CoreControlApiTests::findFreeLoopbackPortHonoursExclusions()
{
    const int port = LoopbackControlEndpoint::findFreeLoopbackPort();
    QVERIFY(port > 0);
    const int other = LoopbackControlEndpoint::findFreeLoopbackPort({port});
    QVERIFY(other > 0);
    QVERIFY(other != port);
}

void CoreControlApiTests::showRealtimeTrafficDefaultsOffAndRoundTripsThroughState()
{
    Config config;
    QVERIFY(!config.ui().showRealtimeTraffic);

    QJsonObject state;
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(!state.value(QStringLiteral("ui"))
                 .toObject()
                 .contains(QStringLiteral("showRealtimeTraffic")));

    config.ui().showRealtimeTraffic = true;
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(state.value(QStringLiteral("ui"))
                .toObject()
                .value(QStringLiteral("showRealtimeTraffic"))
                .toBool());

    Config restored;
    JsonConfigStateSerialization::read(state, restored);
    QVERIFY(restored.ui().showRealtimeTraffic);

    // A state file from before the field existed leaves the default (off).
    Config legacy;
    JsonConfigStateSerialization::read(QJsonObject(), legacy);
    QVERIFY(!legacy.ui().showRealtimeTraffic);
}

void CoreControlApiTests::logToFileDefaultsOnAndOptOutRoundTripsThroughState()
{
    Config config;
    QVERIFY(config.ui().logToFileEnabled);

    QJsonObject state;
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(!state.value(QStringLiteral("ui"))
                 .toObject()
                 .contains(QStringLiteral("logToFileEnabled")));

    config.ui().logToFileEnabled = false;
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(state.value(QStringLiteral("ui"))
                .toObject()
                .contains(QStringLiteral("logToFileEnabled")));
    QVERIFY(!state.value(QStringLiteral("ui"))
                 .toObject()
                 .value(QStringLiteral("logToFileEnabled"))
                 .toBool());

    Config restored;
    JsonConfigStateSerialization::read(state, restored);
    QVERIFY(!restored.ui().logToFileEnabled);

    // A state file from before the field existed keeps on-disk logging on.
    Config legacy;
    JsonConfigStateSerialization::read(QJsonObject(), legacy);
    QVERIFY(legacy.ui().logToFileEnabled);
}

void CoreControlApiTests::autoBackupDefaultsOnAndOptOutRoundTripsThroughState()
{
    Config config;
    QVERIFY(config.ui().autoBackupConfig);

    QJsonObject state;
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(!state.value(QStringLiteral("ui"))
                 .toObject()
                 .contains(QStringLiteral("autoBackupConfig")));

    config.ui().autoBackupConfig = false;
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(state.value(QStringLiteral("ui"))
                .toObject()
                .contains(QStringLiteral("autoBackupConfig")));
    QVERIFY(!state.value(QStringLiteral("ui"))
                 .toObject()
                 .value(QStringLiteral("autoBackupConfig"))
                 .toBool());

    Config restored;
    JsonConfigStateSerialization::read(state, restored);
    QVERIFY(!restored.ui().autoBackupConfig);

    // A state file from before the field existed keeps the startup backup on.
    Config legacy;
    JsonConfigStateSerialization::read(QJsonObject(), legacy);
    QVERIFY(legacy.ui().autoBackupConfig);
    QCOMPARE(legacy.ui().autoBackupCount, kDefaultAutoBackupCount);

    // The keep-count defaults to 10 and is only written when changed;
    // out-of-range values from a hand-edited state file are clamped.
    QCOMPARE(config.ui().autoBackupCount, 10);
    JsonConfigStateSerialization::write(state, config);
    QVERIFY(!state.value(QStringLiteral("ui"))
                 .toObject()
                 .contains(QStringLiteral("autoBackupCount")));
    config.ui().autoBackupCount = 3;
    JsonConfigStateSerialization::write(state, config);
    QCOMPARE(state.value(QStringLiteral("ui"))
                 .toObject()
                 .value(QStringLiteral("autoBackupCount"))
                 .toInt(),
             3);
    Config countRestored;
    JsonConfigStateSerialization::read(state, countRestored);
    QCOMPARE(countRestored.ui().autoBackupCount, 3);

    QJsonObject ui;
    ui.insert(QStringLiteral("autoBackupCount"), 999);
    QJsonObject oversized;
    oversized.insert(QStringLiteral("ui"), ui);
    Config clampedHigh;
    JsonConfigStateSerialization::read(oversized, clampedHigh);
    QCOMPARE(clampedHigh.ui().autoBackupCount, kMaxAutoBackupCount);
    ui.insert(QStringLiteral("autoBackupCount"), 0);
    oversized.insert(QStringLiteral("ui"), ui);
    Config clampedLow;
    JsonConfigStateSerialization::read(oversized, clampedLow);
    QCOMPARE(clampedLow.ui().autoBackupCount, kMinAutoBackupCount);
}

void CoreControlApiTests::clientRefusesInvalidBaseUrlAndStopsCleanly()
{
    CoreControlApiClient client;
    CoreControlApiClient::Endpoint endpoint;
    endpoint.baseUrl = QUrl(QStringLiteral("not a url"));
    client.start(endpoint);
    QVERIFY(!client.isRunning());

    endpoint.baseUrl = QUrl(QStringLiteral("http://127.0.0.1:1"));
    endpoint.secret = QStringLiteral("test-secret");
    endpoint.proxyGroup = QStringLiteral("proxy");
    client.start(endpoint);
    QVERIFY(client.isRunning());
    client.stop();
    QVERIFY(!client.isRunning());
}

void CoreControlApiTests::clientTrustsEndpointOnlyAfterSecretValidation()
{
    FakeControlApi api;
    QVERIFY(api.listen());
    CoreControlApiClient client;
    QSignalSpy selectionSpy(&client, &CoreControlApiClient::currentSelectionChanged);
    QSignalSpy trafficSpy(&client, &CoreControlApiClient::trafficUpdated);
    QSignalSpy availabilitySpy(&client, &CoreControlApiClient::availabilityChanged);

    client.start(endpointFor(api));
    QTRY_VERIFY_WITH_TIMEOUT(selectionSpy.count() >= 1, 3000);
    QCOMPARE(selectionSpy.constLast().at(1).toString(), QStringLiteral("node-a"));
    QTRY_VERIFY_WITH_TIMEOUT(trafficSpy.count() >= 1, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(availabilitySpy.count() >= 1, 3000);
    QCOMPARE(availabilitySpy.constLast().at(0).toBool(), true);
    client.stop();
}

void CoreControlApiTests::clientIgnoresImpostorEndpointThatAcceptsWrongSecret()
{
    FakeControlApi api;
    api.enforceSecret = false;
    QVERIFY(api.listen());
    CoreControlApiClient client;
    QSignalSpy selectionSpy(&client, &CoreControlApiClient::currentSelectionChanged);
    QSignalSpy trafficSpy(&client, &CoreControlApiClient::trafficUpdated);
    QSignalSpy availabilitySpy(&client, &CoreControlApiClient::availabilityChanged);

    client.start(endpointFor(api));
    // Several poll intervals against an endpoint that answers the
    // wrong-secret probe: nothing it says may be reported.
    QTest::qWait(900);
    QCOMPARE(selectionSpy.count(), 0);
    QCOMPARE(trafficSpy.count(), 0);
    for (const QList<QVariant>& emission : availabilitySpy) {
        QCOMPARE(emission.at(0).toBool(), false);
    }

    // The real core takes the port over: the next probe is rejected and
    // polling starts reporting without a client restart.
    api.enforceSecret = true;
    QTRY_VERIFY_WITH_TIMEOUT(trafficSpy.count() >= 1, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(selectionSpy.count() >= 1, 3000);
    QCOMPARE(selectionSpy.constLast().at(1).toString(), QStringLiteral("node-a"));
    client.stop();
}

void CoreControlApiTests::clientClearsSelectionWhenSelectionPollFails()
{
    FakeControlApi api;
    QVERIFY(api.listen());
    CoreControlApiClient client;
    QSignalSpy selectionSpy(&client, &CoreControlApiClient::currentSelectionChanged);

    client.start(endpointFor(api));
    QTRY_VERIFY_WITH_TIMEOUT(selectionSpy.count() >= 1, 3000);
    QCOMPARE(selectionSpy.constLast().at(1).toString(), QStringLiteral("node-a"));

    // The group disappears (or the core stops answering for it): the
    // stale node must be cleared, not left on screen.
    api.selectionStatus = 404;
    QTRY_VERIFY_WITH_TIMEOUT(
        selectionSpy.count() >= 2
            && selectionSpy.constLast().at(1).toString().isEmpty(),
        3000);

    // And it comes back when the group answers again.
    api.selectionStatus = 200;
    QTRY_VERIFY_WITH_TIMEOUT(
        selectionSpy.constLast().at(1).toString() == QStringLiteral("node-a"), 3000);
    client.stop();
}

void CoreControlApiTests::parseConnectionDetailsNormalisesBothCoreShapes()
{
    // mihomo shape: process + rulePayload, numeric ports.
    const auto mihomo = CoreControlApiParsing::parseConnectionDetails(QByteArrayLiteral(
        "{\"uploadTotal\":1,\"downloadTotal\":2,\"connections\":[{"
        "\"id\":\"a\",\"upload\":10,\"download\":20,"
        "\"start\":\"2027-01-01T10:00:00.000+08:00\","
        "\"chains\":[\"Select\",\"HK-01\"],\"rule\":\"DomainSuffix\","
        "\"rulePayload\":\"example.com\","
        "\"metadata\":{\"host\":\"www.example.com\",\"destinationIP\":\"1.2.3.4\","
        "\"destinationPort\":443,\"sourceIP\":\"127.0.0.1\",\"sourcePort\":5000,"
        "\"network\":\"tcp\",\"process\":\"chrome.exe\"}}]}"));
    QVERIFY(mihomo.has_value());
    QCOMPARE(mihomo->size(), 1);
    QCOMPARE(mihomo->at(0).host, QStringLiteral("www.example.com"));
    QCOMPARE(mihomo->at(0).destination, QStringLiteral("1.2.3.4:443"));
    QCOMPARE(mihomo->at(0).process, QStringLiteral("chrome.exe"));
    QCOMPARE(mihomo->at(0).rule, QStringLiteral("DomainSuffix example.com"));
    QCOMPARE(mihomo->at(0).uploadBytes, qint64(10));
    QVERIFY(mihomo->at(0).startTime.isValid());

    // sing-box shape: processPath, string ports, free-form rule.
    const auto singbox = CoreControlApiParsing::parseConnectionDetails(QByteArrayLiteral(
        "{\"connections\":[{\"id\":\"b\",\"upload\":0,\"download\":5,"
        "\"chains\":[\"proxy\"],\"rule\":\"domain_suffix=example.com => route(proxy)\","
        "\"metadata\":{\"host\":\"api.example.com\",\"destinationIP\":\"5.6.7.8\","
        "\"destinationPort\":\"443\",\"network\":\"tcp\","
        "\"processPath\":\"/usr/bin/curl\"}}]}"));
    QVERIFY(singbox.has_value());
    QCOMPARE(singbox->size(), 1);
    QCOMPARE(singbox->at(0).destination, QStringLiteral("5.6.7.8:443"));
    QCOMPARE(singbox->at(0).process, QStringLiteral("/usr/bin/curl"));

    // Null reads as empty; a wrongly-typed array is malformed.
    const auto nullConnections =
        CoreControlApiParsing::parseConnectionDetails(QByteArrayLiteral(
            "{\"connections\":null}"));
    QVERIFY(nullConnections.has_value());
    QVERIFY(nullConnections->isEmpty());
    QVERIFY(!CoreControlApiParsing::parseConnectionDetails(
                 QByteArrayLiteral("{\"connections\":42}"))
                 .has_value());
}

QTEST_MAIN(CoreControlApiTests)
#include "CoreControlApiTests.moc"

