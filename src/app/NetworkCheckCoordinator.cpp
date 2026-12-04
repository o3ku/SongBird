#include "app/NetworkCheckCoordinator.h"

#include <utility>

#include <QCoreApplication>
#include <QDnsLookup>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include "app/UdpRelayProbe.h"
#include "common/LocalInboundPorts.h"
#include "common/NetworkCheckParsing.h"
#include "common/NetworkCheckPolicy.h"

namespace {

// The one endpoint that answers "what address do you see" in a body this program can parse
// without a JSON schema library: `key=value` lines. It is already on the mirror allowlist
// (connectivity checks use it), so the check adds no new host to vouch for.
QUrl traceUrl()
{
    return QUrl(QStringLiteral("https://www.cloudflare.com/cdn-cgi/trace"));
}

// Akamai's whoami answers TXT with the address the authority saw plus the ECS subnet the resolver
// advertised -- exactly the two facts a DNS leak question reduces to. A DNS query rather than an
// HTTP call, so no third party learns that this client exists.
QString dnsWhoamiName()
{
    return QStringLiteral("whoami.ds.akahelp.net");
}

// Whose address a third UDP exit is. `ip-api.com` is already on the mirror allowlist (the
// exit-location probe has used it since before this check existed), and the query is made through
// the proxy so the service learns the node's address rather than this machine's.
QUrl geoLookupUrl(const QString& address)
{
    return QUrl(QStringLiteral("http://ip-api.com/json/%1?fields=status,message,country,countryCode,isp")
                    .arg(address));
}

QStringList globalIpv6Addresses()
{
    QStringList addresses;
    const QList<QHostAddress> all = QNetworkInterface::allAddresses();
    for (const QHostAddress& address : all) {
        if (address.protocol() != QAbstractSocket::IPv6Protocol) {
            continue;
        }
        if (address.isLoopback() || address.isLinkLocal() || address.isMulticast()) {
            continue;
        }
        // Unique local addresses (fc00::/7) are not routable and say nothing about a leak.
        const Q_IPV6ADDR raw = address.toIPv6Address();
        if ((raw[0] & 0xFE) == 0xFC) {
            continue;
        }
        addresses.append(address.toString());
    }
    addresses.sort();
    return addresses;
}

} // namespace

NetworkCheckCoordinator::NetworkCheckCoordinator(Dependencies deps, QObject* parent)
    : QObject(parent)
    , deps_(std::move(deps))
    , network_(new QNetworkAccessManager(this))
{
}

void NetworkCheckCoordinator::start()
{
    if (running_) {
        return;
    }
    running_ = true;
    cancelled_ = false;
    report_ = NetworkCheckReport{};

    // Everything the findings are judged against is read once, up front, so a settings change
    // during the check cannot produce a report that mixes two configurations.
    const Config config = deps_.config ? deps_.config() : Config{};
    report_.tunEnabled = config.tun().tunModeItem.enableTun;
    report_.tunIpv6Enabled = config.tun().tunModeItem.enableIPv6Address;
    report_.autoRoute = config.tun().tunModeItem.autoRoute;
    report_.strictRoute = config.tun().tunModeItem.strictRoute;
    report_.udpRouting = config.tun().tunModeItem.udpRouting;
    report_.systemProxyConfigured = deps_.systemProxyConfigured ? deps_.systemProxyConfigured() : false;
    report_.globalIpv6Addresses = globalIpv6Addresses();

    measureDirect();
}

void NetworkCheckCoordinator::cancel()
{
    if (!running_) {
        return;
    }
    cancelled_ = true;
    if (pendingReply_ != nullptr) {
        pendingReply_->abort();
    }
    if (udpProbe_ != nullptr) {
        udpProbe_->abort();
    }
    running_ = false;
}

void NetworkCheckCoordinator::measureDirect()
{
    emit progress(QCoreApplication::translate("NetworkCheckCoordinator", "Measuring the direct baseline…"));
    fetchTrace(false, [this](const NetworkCheckReport& measured) {
        report_.directIp = measured.directIp;
        report_.directError = measured.directError;
        measureProxyExit(measured.directError);
    });
}

void NetworkCheckCoordinator::measureProxyExit(const QString& directError)
{
    Q_UNUSED(directError);
    emit progress(QCoreApplication::translate("NetworkCheckCoordinator", "Measuring the proxy exit…"));
    fetchTrace(true, [this](const NetworkCheckReport& measured) {
        report_.proxyExitIp = measured.proxyExitIp;
        report_.proxyExitCountry = measured.proxyExitCountry;
        report_.proxyExitColo = measured.proxyExitColo;
        report_.proxyExitError = measured.proxyExitError;
        measureUdp();
    });
}

void NetworkCheckCoordinator::fetchTrace(
    bool throughProxy,
    const std::function<void(const NetworkCheckReport&)>& done)
{
    QNetworkRequest request(traceUrl());
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setTransferTimeout(kRequestTimeoutMs);

    if (throughProxy) {
        const Config config = deps_.config ? deps_.config() : Config{};
        const int port = LocalInboundPorts::locationProbePort(config);
        // The dedicated inbound exists so a probe can never be confused with the user's own
        // traffic: its routing rule pins it to the proxy whatever the rules would say.
        network_->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), port));
    } else {
        // Explicitly no proxy. The host process is routed direct by the generated config, so this
        // really is the machine's own address -- which is why a baseline equal to the exit IP is
        // reported as "cannot judge" instead of silently believed.
        network_->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    }

    QNetworkReply* reply = network_->get(request);
    pendingReply_ = reply;

    // A reply can arrive after the coordinator was cancelled or destroyed; both connections use
    // `this` as the context so Qt drops them with the object.
    connect(reply, &QNetworkReply::finished, this, [this, reply, throughProxy, done]() {
        reply->deleteLater();
        if (pendingReply_ == reply) {
            pendingReply_ = nullptr;
        }
        if (cancelled_) {
            return;
        }

        NetworkCheckReport measured;
        if (reply->error() != QNetworkReply::NoError) {
            const QString error = reply->errorString();
            if (throughProxy) {
                measured.proxyExitError = error;
            } else {
                measured.directError = error;
            }
            done(measured);
            return;
        }

        const QMap<QString, QString> values = NetworkCheckParsing::parseTrace(reply->readAll());
        const QString ip = values.value(QStringLiteral("ip")).trimmed();
        if (ip.isEmpty()) {
            const QString error =
                QCoreApplication::translate("NetworkCheckCoordinator", "The trace answer carried no address.");
            if (throughProxy) {
                measured.proxyExitError = error;
            } else {
                measured.directError = error;
            }
            done(measured);
            return;
        }
        if (throughProxy) {
            measured.proxyExitIp = ip;
            measured.proxyExitCountry = values.value(QStringLiteral("loc"));
            measured.proxyExitColo = values.value(QStringLiteral("colo"));
        } else {
            measured.directIp = ip;
        }
        done(measured);
    });
}

void NetworkCheckCoordinator::measureUdp()
{
    emit progress(QCoreApplication::translate("NetworkCheckCoordinator", "Measuring the UDP exit…"));
    if (udpProbe_ == nullptr) {
        udpProbe_ = new UdpRelayProbe(this);
        connect(udpProbe_, &UdpRelayProbe::finished, this, [this](const UdpRelayProbe::Result& result) {
            if (cancelled_) {
                return;
            }
            report_.udpMappedIp = result.mappedIp;
            report_.udpEndpoint = result.endpoint;
            report_.udpLatencyMs = result.latencyMs;
            report_.udpError = result.error;
            if (udpGeoLookupWanted()) {
                measureUdpGeo();
                return;
            }
            measureDns();
        });
    }
    udpProbe_->start();
}

bool NetworkCheckCoordinator::udpGeoLookupWanted() const
{
    // Nothing to look up when there is no answer, when the answer is one of the two addresses
    // already explained, or when the two are the same address (then "a third one" means nothing).
    return !report_.udpMappedIp.isEmpty()
        && report_.udpMappedIp != report_.proxyExitIp
        && report_.udpMappedIp != report_.directIp
        && report_.directIp != report_.proxyExitIp;
}

void NetworkCheckCoordinator::measureUdpGeo()
{
    emit progress(QCoreApplication::translate("NetworkCheckCoordinator", "Looking up whose address the UDP exit is…"));

    const Config config = deps_.config ? deps_.config() : Config{};
    const int port = LocalInboundPorts::locationProbePort(config);
    network_->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), port));

    QNetworkRequest request(geoLookupUrl(report_.udpMappedIp));
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setTransferTimeout(kRequestTimeoutMs);

    QNetworkReply* reply = network_->get(request);
    pendingReply_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (pendingReply_ == reply) {
            pendingReply_ = nullptr;
        }
        if (cancelled_) {
            return;
        }
        // A failed lookup is not a finding: the verdict falls back to "a third address, two
        // possible explanations" instead of guessing.
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
            if (object.value(QStringLiteral("status")).toString() == QLatin1String("success")) {
                report_.udpMappedCountryCode =
                    object.value(QStringLiteral("countryCode")).toString().trimmed().toUpper();
                report_.udpMappedCountry = object.value(QStringLiteral("country")).toString().trimmed();
                report_.udpMappedIsp = object.value(QStringLiteral("isp")).toString().trimmed();
            }
        }
        measureDns();
    });
}

void NetworkCheckCoordinator::measureDns()
{
    emit progress(QCoreApplication::translate("NetworkCheckCoordinator", "Asking what the resolver tells the authorities…"));
    if (dnsLookup_ != nullptr) {
        dnsLookup_->deleteLater();
    }
    dnsLookup_ = new QDnsLookup(QDnsLookup::TXT, dnsWhoamiName(), this);
    connect(dnsLookup_, &QDnsLookup::finished, this, [this]() {
        if (cancelled_) {
            return;
        }
        if (dnsLookup_->error() != QDnsLookup::NoError) {
            report_.dnsError = dnsLookup_->errorString();
            finish();
            return;
        }

        // One TXT record carries the pairs as separate strings, in wire order; `values()` keeps
        // them apart, which is exactly what the key/value pairing needs.
        QStringList values;
        const QList<QDnsTextRecord> records = dnsLookup_->textRecords();
        for (const QDnsTextRecord& record : records) {
            for (const QByteArray& value : record.values()) {
                values.append(QString::fromUtf8(value));
            }
        }

        const NetworkCheckParsing::AkahelpAnswer answer = NetworkCheckParsing::parseAkahelpTxt(values);
        report_.dnsEcs = answer.ecs;
        report_.dnsResolvedIp = answer.ip;
        if (answer.ecs.isEmpty() && answer.ip.isEmpty()) {
            report_.dnsError = QCoreApplication::translate(
                "NetworkCheckCoordinator", "The whoami answer carried neither an address nor a subnet.");
        }
        finish();
    });
    dnsLookup_->lookup();
}

void NetworkCheckCoordinator::finish()
{
    if (!running_) {
        return;
    }
    running_ = false;
    NetworkCheckPolicy::evaluate(report_);
    emit finished(report_);
}
