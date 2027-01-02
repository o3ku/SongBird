#include "subscription/ClashProxyItemParser.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>

#include "common/PortValidator.h"
#include "subscription/SubscriptionJsonSupport.h"
#include "subscription/SubscriptionSkippedNode.h"

using SubscriptionJsonSupport::firstCredential;
using SubscriptionJsonSupport::firstNonEmpty;
using SubscriptionJsonSupport::joinStringList;
using SubscriptionJsonSupport::objectField;
using SubscriptionJsonSupport::parsePortValue;
using SubscriptionJsonSupport::stringListValue;

namespace {

QString firstHeaderValue(const QJsonObject& headers)
{
    return firstNonEmpty(headers, {"Host", "host"});
}

void applyTransportOptions(const QJsonObject& proxy, VmessItem* item)
{
    if (item == nullptr) {
        return;
    }

    const QJsonObject wsOptions = objectField(proxy, {"ws-opts", "ws_opts"});
    if (!wsOptions.isEmpty()) {
        item->network = QStringLiteral("ws");
        if (item->path.isEmpty()) {
            item->path = firstNonEmpty(wsOptions, {"path"});
        }
        if (item->requestHost.isEmpty()) {
            item->requestHost = firstHeaderValue(wsOptions.value(QStringLiteral("headers")).toObject());
        }
    }

    const QJsonObject grpcOptions = objectField(proxy, {"grpc-opts", "grpc_opts"});
    if (!grpcOptions.isEmpty()) {
        item->network = QStringLiteral("grpc");
        if (item->path.isEmpty()) {
            item->path = firstNonEmpty(grpcOptions, {"grpc-service-name", "service-name"});
        }
    }

    const QJsonObject h2Options = objectField(proxy, {"h2-opts", "h2_opts"});
    if (!h2Options.isEmpty()) {
        item->network = QStringLiteral("h2");
        if (item->path.isEmpty()) {
            item->path = firstNonEmpty(h2Options, {"path"});
        }
        if (item->requestHost.isEmpty()) {
            item->requestHost = joinStringList(stringListValue(h2Options.value(QStringLiteral("host"))));
        }
    }

    const QJsonObject httpOptions = objectField(proxy, {"http-opts", "http_opts"});
    if (!httpOptions.isEmpty()) {
        item->network = QStringLiteral("http");
        if (item->path.isEmpty()) {
            const QStringList paths = stringListValue(httpOptions.value(QStringLiteral("path")));
            if (!paths.isEmpty()) {
                item->path = paths.constFirst();
            }
        }
        if (item->requestHost.isEmpty()) {
            item->requestHost = joinStringList(stringListValue(httpOptions.value(QStringLiteral("host"))));
        }
    }

    const QJsonObject realityOptions = objectField(proxy, {"reality-opts", "reality_opts", "realityOpts"});
    if (!realityOptions.isEmpty()) {
        item->streamSecurity = QStringLiteral("reality");
        if (item->publicKey.isEmpty()) {
            item->publicKey = firstNonEmpty(realityOptions, {"public-key", "public_key", "publicKey"});
        }
        if (item->shortId.isEmpty()) {
            item->shortId = firstNonEmpty(realityOptions, {"short-id", "short_id", "shortId"});
        }
    }
}

void applyVmessOptions(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::VMess;
    item->id = firstCredential(proxy, {"uuid"});
    item->alterId = firstNonEmpty(proxy, {"alterId"}).toInt();
    item->security = firstNonEmpty(proxy, {"cipher"});
    if (item->security.isEmpty()) {
        item->security = QStringLiteral("auto");
    }
    item->streamSecurity = firstNonEmpty(proxy, {"tls"});
    if (item->streamSecurity == QStringLiteral("true")) {
        item->streamSecurity = QStringLiteral("tls");
    } else if (item->streamSecurity == QStringLiteral("false")) {
        item->streamSecurity.clear();
    }
    item->sni = firstNonEmpty(proxy, {"sni", "servername"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
    item->fingerprint = firstNonEmpty(proxy, {"client-fingerprint"});
    item->alpn = stringListValue(proxy.value(QStringLiteral("alpn")));

    const QString wsPath = firstNonEmpty(proxy, {"ws-path"});
    if (!wsPath.isEmpty()) {
        item->path = wsPath;
    }
    const QString httpPath = firstNonEmpty(proxy, {"h2-path"});
    if (item->path.isEmpty() && !httpPath.isEmpty()) {
        item->path = httpPath;
    }
}

void applyVlessOptions(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::VLESS;
    item->id = firstCredential(proxy, {"uuid"});
    item->flow = firstNonEmpty(proxy, {"flow"});
    item->security = QStringLiteral("none");
    item->streamSecurity = firstNonEmpty(proxy, {"tls"}) == QStringLiteral("true")
        ? QStringLiteral("tls")
        : QString();
    item->sni = firstNonEmpty(proxy, {"sni", "servername"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
    item->fingerprint = firstNonEmpty(proxy, {"client-fingerprint"});
    item->alpn = stringListValue(proxy.value(QStringLiteral("alpn")));
    item->packetEncoding = firstNonEmpty(proxy, {"packet-encoding", "packet_encoding"});
}

void applyTrojanOptions(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::Trojan;
    item->id = firstCredential(proxy, {"password"});
    item->streamSecurity = QStringLiteral("tls");
    item->sni = firstNonEmpty(proxy, {"sni", "servername"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
    item->fingerprint = firstNonEmpty(proxy, {"client-fingerprint"});
    item->alpn = stringListValue(proxy.value(QStringLiteral("alpn")));
}

void applySocksOrHttpOptions(const QJsonObject& proxy, VmessItem* item, ConfigType type)
{
    item->configType = type;
    item->id = firstNonEmpty(proxy, {"username"});
    item->security = firstCredential(proxy, {"password"});
    item->streamSecurity = firstNonEmpty(proxy, {"tls"}) == QStringLiteral("true")
        ? QStringLiteral("tls")
        : QString();
    // A socks or http proxy may itself be wrapped in TLS, and then it carries the same two fields
    // as every other TLS protocol. Reading them here rather than at the call site matters because
    // the TLS fragment is chosen from streamSecurity alone, not from the protocol: without these
    // the config still comes out as tls, just with the certificate check silently re-enabled.
    item->sni = firstNonEmpty(proxy, {"sni", "servername"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
}

void applyHysteria2Options(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::Hysteria2;
    item->id = firstCredential(proxy, {"password"});
    item->streamSecurity = QStringLiteral("tls");
    item->sni = firstNonEmpty(proxy, {"sni"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
    item->obfsPassword = firstCredential(proxy, {"obfs-password"});
}

void applyTuicOptions(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::TUIC;
    item->id = firstCredential(proxy, {"uuid"});
    item->security = firstCredential(proxy, {"password"});
    item->streamSecurity = QStringLiteral("tls");
    item->sni = firstNonEmpty(proxy, {"sni"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
    item->alpn = stringListValue(proxy.value(QStringLiteral("alpn")));
}

void applyAnytlsOptions(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::AnyTLS;
    item->id = firstCredential(proxy, {"password"});
    item->streamSecurity = QStringLiteral("tls");
    item->sni = firstNonEmpty(proxy, {"sni", "servername"});
    item->allowInsecure = firstNonEmpty(proxy, {"skip-cert-verify"});
    item->fingerprint = firstNonEmpty(proxy, {"client-fingerprint", "fingerprint"});
    item->alpn = stringListValue(proxy.value(QStringLiteral("alpn")));
    item->idleSessionCheckInterval = firstNonEmpty(proxy, {"idle-session-check-interval", "idle_session_check_interval"});
    item->idleSessionTimeout = firstNonEmpty(proxy, {"idle-session-timeout", "idle_session_timeout"});
    item->minIdleSession = firstNonEmpty(proxy, {"min-idle-session", "min_idle_session"});
}

void applyWireguardOptions(const QJsonObject& proxy, VmessItem* item)
{
    item->configType = ConfigType::WireGuard;
    item->privateKey = firstCredential(proxy, {"private-key", "private_key"});
    item->peerPublicKey = firstNonEmpty(proxy, {"public-key", "public_key"});
    item->reserved = joinStringList(stringListValue(proxy.value(QStringLiteral("reserved"))));
    item->localAddress = joinStringList(
        QStringList{firstNonEmpty(proxy, {"ip"}), firstNonEmpty(proxy, {"ipv6"})});

    const QString mtu = firstNonEmpty(proxy, {"mtu"});
    if (!mtu.isEmpty()) {
        bool okMtu = false;
        const int parsedMtu = mtu.toInt(&okMtu);
        if (okMtu && parsedMtu > 0) {
            item->wireguardMtu = parsedMtu;
        }
    }
}

bool applyProtocolOptions(const QJsonObject& proxy, const QString& type, VmessItem* item)
{
    if (type == QStringLiteral("vmess")) {
        applyVmessOptions(proxy, item);
    } else if (type == QStringLiteral("vless")) {
        applyVlessOptions(proxy, item);
    } else if (type == QStringLiteral("trojan")) {
        applyTrojanOptions(proxy, item);
    } else if (type == QStringLiteral("ss")) {
        item->configType = ConfigType::Shadowsocks;
        item->id = firstCredential(proxy, {"password"});
        item->security = firstNonEmpty(proxy, {"cipher"});
    } else if (type == QStringLiteral("socks5") || type == QStringLiteral("socks")) {
        applySocksOrHttpOptions(proxy, item, ConfigType::Socks);
    } else if (type == QStringLiteral("http")) {
        applySocksOrHttpOptions(proxy, item, ConfigType::HTTP);
    } else if (type == QStringLiteral("hysteria2")) {
        applyHysteria2Options(proxy, item);
    } else if (type == QStringLiteral("tuic")) {
        applyTuicOptions(proxy, item);
    } else if (type == QStringLiteral("anytls")) {
        applyAnytlsOptions(proxy, item);
    } else if (type == QStringLiteral("wireguard")) {
        applyWireguardOptions(proxy, item);
    } else {
        return false;
    }

    return true;
}

VmessItem baseItemFromProxy(const QJsonObject& proxy)
{
    VmessItem item;
    item.remarks = firstNonEmpty(proxy, {"name"});
    item.address = firstNonEmpty(proxy, {"server"});
    parsePortValue(proxy.value(QStringLiteral("port")), &item.port);
    item.network = firstNonEmpty(proxy, {"network"});
    if (item.network.isEmpty()) {
        item.network = QStringLiteral("tcp");
    }
    if (proxy.contains(QStringLiteral("udp"))
        && proxy.value(QStringLiteral("udp")).isBool()) {
        item.udpSupported = proxy.value(QStringLiteral("udp")).toBool();
    }
    item.headerType = QStringLiteral("none");
    item.requestHost = firstNonEmpty(proxy, {"host"});
    item.path = firstNonEmpty(proxy, {"path"});
    return item;
}

// The name travels with the type: it is the only handle a user has on the node he
// is being told was dropped, and this parser has it in hand -- the entry is right
// there. Leaving it out here was what made a Clash subscription read as `hysteria`
// when served as JSON and as `hysteria "h1"` when served as YAML.
void recordSkipped(QStringList* skippedTypes, const QString& type, const QString& name)
{
    if (skippedTypes != nullptr) {
        skippedTypes->append(SubscriptionSkippedNode::label(type, name));
    }
}

} // namespace

namespace ClashProxyItemParser {

QList<VmessItem> parseProxyArray(const QJsonArray& proxies, QStringList* skippedTypes)
{
    QList<VmessItem> items;
    for (const QJsonValue& value : proxies) {
        if (!value.isObject()) {
            recordSkipped(skippedTypes, {}, {});
            continue;
        }

        const QJsonObject proxy = value.toObject();
        VmessItem item = baseItemFromProxy(proxy);
        const QString type = firstNonEmpty(proxy, {"type"}).toLower();
        const QString name = firstNonEmpty(proxy, {"name"});
        if (!applyProtocolOptions(proxy, type, &item)) {
            recordSkipped(skippedTypes, type, name);
            continue;
        }

        applyTransportOptions(proxy, &item);
        if (item.headerType.isEmpty()) {
            item.headerType = QStringLiteral("none");
        }
        if (!item.address.isEmpty() && isValidTcpPort(item.port)) {
            items.append(item);
        } else {
            recordSkipped(skippedTypes, type, name);
        }
    }

    return items;
}

} // namespace ClashProxyItemParser
