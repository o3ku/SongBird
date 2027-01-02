#include "subscription/SubscriptionSingBoxParser.h"

#include <algorithm>

#include <QCoreApplication>
#include <QJsonArray>
#include <QSet>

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

// Built-in outbounds and policy groups carry no proxy protocol, so dropping
// them is expected and must not be reported as a skipped node.
bool isNonProxyOutboundType(const QString& type)
{
    static const QSet<QString> nonProxyTypes{
        QStringLiteral("direct"),
        QStringLiteral("block"),
        QStringLiteral("dns"),
        QStringLiteral("selector"),
        QStringLiteral("urltest")};
    return nonProxyTypes.contains(type);
}

// The tag is this format's name for the node, and it is right there in the object
// being dropped. Reporting the type alone made the same airport read with a name
// when Clash served it and without one when sing-box did.
void recordSkipped(QStringList* skippedTypes, const QString& type, const QJsonObject& object)
{
    if (skippedTypes != nullptr && !isNonProxyOutboundType(type)) {
        skippedTypes->append(SubscriptionSkippedNode::label(
            type, SubscriptionJsonSupport::firstNonEmpty(object, {"tag", "name"})));
    }
}

QString headerHost(const QJsonObject& headers)
{
    return firstNonEmpty(headers, {"Host", "host"});
}

// In this format the top-level `network` is not the transport: it is the set
// of networks the outbound may carry ("tcp", "udp" or "tcp,udp"), while the
// transport lives in the nested `transport` object. Reading `network` into
// VmessItem::network (the transport vocabulary every other parser fills)
// made a plain "tcp,udp" node fail core validation as an unsupported
// transport, and dropped the UDP declaration with it. The declaration maps
// to udpSupported, the same field Clash's `udp:` fills; a value outside the
// tcp/udp set is a legacy document naming its transport here, so it is kept
// as the transport until a `transport` object overrides it.
void applyNetworkField(const QJsonObject& object, VmessItem* item)
{
    const QString declared = firstNonEmpty(object, {"network"}).toLower();
    if (!declared.isEmpty()) {
        QStringList tokens;
        for (const QString& token : declared.split(QChar(','), Qt::SkipEmptyParts)) {
            tokens.append(token.trimmed());
        }
        const bool tcpUdpOnly = !tokens.isEmpty()
            && std::all_of(tokens.constBegin(), tokens.constEnd(), [](const QString& token) {
                   return token == QStringLiteral("tcp") || token == QStringLiteral("udp");
               });
        if (tcpUdpOnly) {
            item->udpSupported = tokens.contains(QStringLiteral("udp"));
        } else {
            item->network = declared;
        }
    }
    if (item->network.isEmpty()) {
        item->network = QStringLiteral("tcp");
    }
}

// The nested `transport` object is where this format puts what Clash spells
// ws-opts/grpc-opts/h2-opts and the share URLs spell type/path/host. It used
// to be stored verbatim in VmessItem::extra -- the Xray xhttp settings
// field -- so a ws/grpc node imported as plain tcp and the transport JSON
// surfaced in the node dialog as if it were xhttp configuration.
void applyTransportOptions(const QJsonObject& object, VmessItem* item)
{
    const QJsonObject transport = objectField(object, {"transport"});
    if (!transport.isEmpty()) {
        QString type = firstNonEmpty(transport, {"type"}).toLower();
        // The generator emits an "http" transport for network "h2" (and for
        // tcp with an http header type); "h2" is the name the rest of the
        // app -- Clash import, share URLs, the other cores -- uses.
        if (type == QStringLiteral("http")) {
            type = QStringLiteral("h2");
        }
        if (!type.isEmpty()) {
            item->network = type;
        }

        QString path = firstNonEmpty(transport, {"path", "service_name"});
        if (item->network == QStringLiteral("ws")) {
            // Early data round-trips through the path query: the generator
            // reads ?ed=/?eh= back out of it when building the transport.
            const int maxEarlyData = firstNonEmpty(transport, {"max_early_data"}).toInt();
            if (maxEarlyData > 0 && !path.contains(QStringLiteral("ed="))) {
                path = (path.isEmpty() ? QStringLiteral("/") : path)
                    + (path.contains(QChar('?')) ? QStringLiteral("&ed=") : QStringLiteral("?ed="))
                    + QString::number(maxEarlyData);
            }
            const QString earlyDataHeader = firstNonEmpty(transport, {"early_data_header_name"});
            if (!earlyDataHeader.isEmpty()
                && earlyDataHeader != QStringLiteral("Sec-WebSocket-Protocol")
                && !path.contains(QStringLiteral("eh="))) {
                path = (path.isEmpty() ? QStringLiteral("/") : path)
                    + (path.contains(QChar('?')) ? QStringLiteral("&eh=") : QStringLiteral("?eh="))
                    + earlyDataHeader;
            }
        }
        if (!path.isEmpty()) {
            item->path = path;
        }

        QString host = headerHost(transport.value(QStringLiteral("headers")).toObject());
        if (host.isEmpty()) {
            host = joinStringList(stringListValue(transport.value(QStringLiteral("host"))));
        }
        if (!host.isEmpty()) {
            item->requestHost = host;
        }
    }

    // Legacy flat spellings, for documents that name the fields at the top
    // level instead of nesting them. The http outbound also carries its
    // headers there, with no transport object at all.
    if (item->path.isEmpty()) {
        item->path = firstNonEmpty(object, {"path", "service_name"});
    }
    if (item->requestHost.isEmpty()) {
        item->requestHost = firstNonEmpty(object, {"host"});
    }
    if (item->requestHost.isEmpty()) {
        item->requestHost = headerHost(object.value(QStringLiteral("headers")).toObject());
    }
}

// TLS is a nested object here too, with reality and uTLS nested inside it.
// None of it was read: a VLESS+Reality or VMess+ws+tls node imported with no
// stream security, no SNI, no fingerprint and no reality keys, and then
// failed its handshake for reasons invisible in the node list. The mapping
// mirrors the Clash parser's fields (streamSecurity/sni/allowInsecure/
// fingerprint/alpn/publicKey/shortId) so both formats land on the same node.
void applyTlsOptions(const QJsonObject& object, VmessItem* item)
{
    const QJsonObject tls = objectField(object, {"tls"});
    if (!tls.isEmpty()) {
        const QJsonObject reality = objectField(tls, {"reality"});
        const QJsonObject utls = objectField(tls, {"utls"});
        const bool realityEnabled = firstNonEmpty(reality, {"enabled"}) == QStringLiteral("true");
        const bool tlsEnabled = realityEnabled
            || firstNonEmpty(tls, {"enabled"}) == QStringLiteral("true");
        if (tlsEnabled) {
            item->streamSecurity = realityEnabled ? QStringLiteral("reality") : QStringLiteral("tls");
        }

        const QString serverName = firstNonEmpty(tls, {"server_name"});
        if (!serverName.isEmpty()) {
            item->sni = serverName;
        }
        const QString insecure = firstNonEmpty(tls, {"insecure"});
        if (!insecure.isEmpty()) {
            item->allowInsecure = insecure;
        }
        const QStringList alpn = stringListValue(tls.value(QStringLiteral("alpn")));
        if (!alpn.isEmpty()) {
            item->alpn = alpn;
        }
        const QString fingerprint = firstNonEmpty(utls, {"fingerprint"});
        if (!fingerprint.isEmpty()) {
            item->fingerprint = fingerprint;
        }
        const QString publicKey = firstNonEmpty(reality, {"public_key"});
        if (!publicKey.isEmpty()) {
            item->publicKey = publicKey;
        }
        const QString shortId = firstNonEmpty(reality, {"short_id"});
        if (!shortId.isEmpty()) {
            item->shortId = shortId;
        }
        const QString spiderX = firstNonEmpty(reality, {"spider_x"});
        if (!spiderX.isEmpty()) {
            item->spiderX = spiderX;
        }
        const QStringList certificates = stringListValue(tls.value(QStringLiteral("certificate")));
        if (!certificates.isEmpty()) {
            item->cert = certificates.join(QStringLiteral("\n"));
        }
        const QStringList pinnedHashes =
            stringListValue(tls.value(QStringLiteral("certificate_public_key_sha256")));
        if (!pinnedHashes.isEmpty()) {
            item->certSha = joinStringList(pinnedHashes);
        }
        const QJsonObject ech = objectField(tls, {"ech"});
        const QStringList echConfigs = stringListValue(ech.value(QStringLiteral("config")));
        if (!echConfigs.isEmpty()) {
            item->echConfigList = echConfigs.constFirst();
        }
    }

    // Legacy flat spellings. Only a value that actually names a stream
    // security may fill the field: the old code copied the top-level
    // `security` verbatim, which for VMess is the cipher, so every VMess
    // node without a tls object imported with streamSecurity "auto".
    if (item->streamSecurity.isEmpty()) {
        QString legacy = firstNonEmpty(object, {"tls", "security"}).toLower();
        if (legacy == QStringLiteral("true")) {
            legacy = QStringLiteral("tls");
        }
        if (legacy == QStringLiteral("tls") || legacy == QStringLiteral("xtls")
            || legacy == QStringLiteral("reality")) {
            item->streamSecurity = legacy;
        }
    }
    if (item->sni.isEmpty()) {
        item->sni = firstNonEmpty(object, {"server_name", "sni", "tls_server_name", "servername"});
    }
    if (item->allowInsecure.isEmpty()) {
        item->allowInsecure = firstNonEmpty(object, {"insecure", "allow_insecure"});
    }
    if (item->fingerprint.isEmpty()) {
        item->fingerprint = firstNonEmpty(object, {"fingerprint", "client_fingerprint"});
    }
    if (item->publicKey.isEmpty()) {
        item->publicKey = firstNonEmpty(object, {"reality_public_key", "public_key"});
    }
    if (item->shortId.isEmpty()) {
        item->shortId = firstNonEmpty(object, {"reality_short_id", "short_id"});
    }
    if (item->alpn.isEmpty()) {
        item->alpn = stringListValue(object.value(QStringLiteral("alpn")));
    }
}

} // namespace

QList<VmessItem> SubscriptionSingBoxParser::parseOutboundObject(
    const QJsonObject& object,
    QStringList* skippedTypes)
{
    QList<VmessItem> items;
    const QString type = object.value(QStringLiteral("type")).toString().trimmed().toLower();
    if (type.isEmpty()) {
        recordSkipped(skippedTypes, type, object);
        return items;
    }

    VmessItem item;
    item.coreType = CoreType::SingBox;
    item.remarks = firstNonEmpty(object, {"tag", "name"});
    item.address = firstNonEmpty(object, {"server"});
    parsePortValue(object.value(QStringLiteral("server_port")), &item.port);
    if (item.port <= 0) {
        parsePortValue(object.value(QStringLiteral("server-port")), &item.port);
    }
    if (item.port <= 0) {
        parsePortValue(object.value(QStringLiteral("port")), &item.port);
    }

    if (type == QStringLiteral("vmess")) {
        item.configType = ConfigType::VMess;
        item.id = firstCredential(object, {"uuid", "id"});
        item.security = firstNonEmpty(object, {"security"});
        if (item.security.isEmpty()) {
            item.security = QStringLiteral("auto");
        }
        item.alterId = firstNonEmpty(object, {"alter_id", "alterId"}).toInt();
    } else if (type == QStringLiteral("vless")) {
        item.configType = ConfigType::VLESS;
        item.id = firstCredential(object, {"uuid"});
        item.flow = firstNonEmpty(object, {"flow"});
        item.security = firstNonEmpty(object, {"encryption"});
        if (item.security.isEmpty()) {
            item.security = QStringLiteral("none");
        }
    } else if (type == QStringLiteral("trojan")) {
        item.configType = ConfigType::Trojan;
        item.id = firstCredential(object, {"password"});
    } else if (type == QStringLiteral("shadowsocks")) {
        item.configType = ConfigType::Shadowsocks;
        item.id = firstCredential(object, {"password"});
        item.security = firstNonEmpty(object, {"method"});
    } else if (type == QStringLiteral("socks")) {
        item.configType = ConfigType::Socks;
        item.id = firstCredential(object, {"username"});
        item.security = firstCredential(object, {"password"});
    } else if (type == QStringLiteral("http")) {
        item.configType = ConfigType::HTTP;
        item.id = firstCredential(object, {"username"});
        item.security = firstCredential(object, {"password"});
    } else if (type == QStringLiteral("hysteria2")) {
        item.configType = ConfigType::Hysteria2;
        item.id = firstCredential(object, {"password"});
        item.streamSecurity = QStringLiteral("tls");
        item.sni = firstNonEmpty(object, {"server_name", "sni"});
        item.obfsPassword = firstCredential(object, {"obfs-password", "obfs_password"});
        if (item.obfsPassword.isEmpty()) {
            // This format nests it: "obfs": {"type": "salamander", "password": ...}.
            item.obfsPassword = firstCredential(objectField(object, {"obfs"}), {"password"});
        }
        item.upMbps = firstNonEmpty(object, {"up_mbps", "upmbps"});
        item.downMbps = firstNonEmpty(object, {"down_mbps", "downmbps"});
    } else if (type == QStringLiteral("tuic")) {
        item.configType = ConfigType::TUIC;
        item.id = firstCredential(object, {"uuid"});
        item.security = firstCredential(object, {"password"});
        item.streamSecurity = QStringLiteral("tls");
        item.sni = firstNonEmpty(object, {"server_name", "sni"});
        item.alpn = stringListValue(object.value(QStringLiteral("alpn")));
        item.congestionControl = firstNonEmpty(object, {"congestion_control"});
        item.udpRelayMode = firstNonEmpty(object, {"udp_relay_mode"});
        item.zeroRttHandshake = firstNonEmpty(object, {"zero_rtt_handshake"}) == QStringLiteral("true");
    } else if (type == QStringLiteral("wireguard")) {
        item.configType = ConfigType::WireGuard;
        item.privateKey = firstNonEmpty(object, {"private_key"});
        item.peerPublicKey = firstNonEmpty(object, {"peer_public_key"});
        item.localAddress = joinStringList(stringListValue(object.value(QStringLiteral("local_address"))));
        item.reserved = joinStringList(stringListValue(object.value(QStringLiteral("reserved"))));
        item.wireguardMtu = firstNonEmpty(object, {"mtu"}).toInt();
        // Current sing-box spells the peer as peers[0] and puts the endpoint
        // there too; the flat peer_public_key form is the older spelling.
        const QJsonArray peers = object.value(QStringLiteral("peers")).toArray();
        if (!peers.isEmpty() && peers.at(0).isObject()) {
            const QJsonObject peer = peers.at(0).toObject();
            if (item.peerPublicKey.isEmpty()) {
                item.peerPublicKey = firstNonEmpty(peer, {"public_key"});
            }
            if (item.reserved.isEmpty()) {
                item.reserved = joinStringList(stringListValue(peer.value(QStringLiteral("reserved"))));
            }
            if (item.address.isEmpty()) {
                item.address = firstNonEmpty(peer, {"address"});
            }
            if (item.port <= 0) {
                parsePortValue(peer.value(QStringLiteral("port")), &item.port);
            }
        }
    } else if (type == QStringLiteral("anytls")) {
        item.configType = ConfigType::AnyTLS;
        item.id = firstCredential(object, {"password"});
        item.streamSecurity = QStringLiteral("tls");
        item.sni = firstNonEmpty(object, {"server_name", "sni"});
        item.fingerprint = firstNonEmpty(object, {"fingerprint"});
        item.alpn = stringListValue(object.value(QStringLiteral("alpn")));
        item.idleSessionCheckInterval = firstNonEmpty(object, {"idle_session_check_interval"});
        item.idleSessionTimeout = firstNonEmpty(object, {"idle_session_timeout"});
        item.minIdleSession = firstNonEmpty(object, {"min_idle_session"});
    } else if (type == QStringLiteral("naive")) {
        item.configType = ConfigType::Naive;
        item.username = firstCredential(object, {"username"});
        item.id = firstCredential(object, {"password"});
        item.streamSecurity = QStringLiteral("tls");
        item.naiveQuic = firstNonEmpty(object, {"quic"}) == QStringLiteral("true");
        item.congestionControl = firstNonEmpty(object, {"quic_congestion_control"});
        item.insecureConcurrency = firstNonEmpty(object, {"insecure_concurrency"}).toInt();
    } else {
        recordSkipped(skippedTypes, type, object);
        return items;
    }

    applyNetworkField(object, &item);
    applyTransportOptions(object, &item);
    applyTlsOptions(object, &item);

    // packet_encoding is the VLESS UDP packet encoding (xudp/packetaddr),
    // not a header type: storing it in headerType both lost the encoding
    // the generator writes back as packet_encoding and fed "xudp" to the
    // transport builders as a header type none of them recognise.
    item.packetEncoding = firstNonEmpty(object, {"packet_encoding", "packetEncoding"});
    item.headerType = firstNonEmpty(object, {"headerType"});
    if (item.headerType.isEmpty()) {
        item.headerType = QStringLiteral("none");
    }

    if (!item.address.isEmpty() && isValidTcpPort(item.port)) {
        items.append(item);
    } else {
        recordSkipped(skippedTypes, type, object);
    }
    return items;
}
