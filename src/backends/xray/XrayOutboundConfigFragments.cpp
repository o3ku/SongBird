#include "backends/xray/XrayOutboundConfigFragments.h"

#include <QJsonArray>

#include "backends/xray/XrayStreamConfigFragments.h"

namespace {

bool resolveMuxEnabled(const Config& config, const VmessItem& server)
{
    return server.muxEnabled.value_or(config.muxEnabled);
}

} // namespace

namespace XrayOutboundConfigFragments {

// Flat outbound settings: Xray v26.12.22 removed the nested settings.vnext /
// settings.servers forms (hard startup error); the flat form has been accepted
// since v25.10.15 for every protocol below, and the pinned bootstrap core is
// newer than that, so only the flat form is emitted.

QJsonObject buildPrimaryOutbound(const Config& config, const VmessItem& server)
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
    outbound.insert(QStringLiteral("streamSettings"), XrayStreamConfigFragments::buildStreamSettings(config, server));
    if (!config.dns().domainStrategyForProxy.trimmed().isEmpty()
        && server.configType != ConfigType::Socks
        && server.configType != ConfigType::HTTP
        && server.configType != ConfigType::Custom
        && server.configType != ConfigType::Unknown
        && server.configType != ConfigType::Hysteria2
        && server.configType != ConfigType::WireGuard) {
        outbound.insert(QStringLiteral("targetStrategy"), config.dns().domainStrategyForProxy.trimmed());
    }

    if (server.configType == ConfigType::Shadowsocks) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("shadowsocks"));
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), server.address);
        settings.insert(QStringLiteral("port"), server.port);
        settings.insert(QStringLiteral("method"), server.security.trimmed().isEmpty() ? QStringLiteral("aes-128-gcm") : server.security);
        settings.insert(QStringLiteral("password"), server.id);
        outbound.insert(QStringLiteral("settings"), settings);
        return outbound;
    }

    if (server.configType == ConfigType::Socks) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("socks"));
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), server.address);
        settings.insert(QStringLiteral("port"), server.port);
        if (!server.id.trimmed().isEmpty()) {
            settings.insert(QStringLiteral("user"), server.id);
            settings.insert(QStringLiteral("pass"), server.security);
        }
        outbound.insert(QStringLiteral("settings"), settings);
        return outbound;
    }

    if (server.configType == ConfigType::HTTP) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("http"));
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), server.address);
        settings.insert(QStringLiteral("port"), server.port);
        if (!server.id.trimmed().isEmpty()) {
            settings.insert(QStringLiteral("user"), server.id);
            settings.insert(QStringLiteral("pass"), server.security);
        }
        outbound.insert(QStringLiteral("settings"), settings);
        return outbound;
    }

    if (server.configType == ConfigType::Trojan) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("trojan"));
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), server.address);
        settings.insert(QStringLiteral("port"), server.port);
        settings.insert(QStringLiteral("password"), server.id);
        // No flow: current Xray trojan settings have no flow field at all.
        outbound.insert(QStringLiteral("settings"), settings);
        return outbound;
    }

    if (server.configType == ConfigType::Hysteria2) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("hysteria"));
        QJsonObject settings;
        settings.insert(QStringLiteral("version"), 2);
        settings.insert(QStringLiteral("address"), server.address);
        settings.insert(QStringLiteral("port"), server.port);
        outbound.insert(QStringLiteral("settings"), settings);
        return outbound;
    }

    if (server.configType == ConfigType::WireGuard) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("wireguard"));
        QJsonObject settings;
        QJsonArray peers;
        QJsonObject peer;
        if (!server.peerPublicKey.trimmed().isEmpty()) {
            peer.insert(QStringLiteral("publicKey"), server.peerPublicKey);
        }
        if (!server.reserved.trimmed().isEmpty()) {
            QJsonArray reservedArr;
            const QStringList parts = server.reserved.split(QChar(','), Qt::SkipEmptyParts);
            for (const QString& part : parts) {
                bool okR = false;
                const int val = part.trimmed().toInt(&okR);
                if (okR) {
                    reservedArr.append(val);
                }
            }
            if (!reservedArr.isEmpty()) {
                peer.insert(QStringLiteral("reserved"), reservedArr);
            }
        }
        peer.insert(QStringLiteral("endpoint"), server.address + QStringLiteral(":") + QString::number(server.port));
        peers.append(peer);
        settings.insert(QStringLiteral("peers"), peers);
        if (!server.localAddress.trimmed().isEmpty()) {
            const QJsonArray addresses = QJsonArray::fromStringList(
                server.localAddress.split(QChar(','), Qt::SkipEmptyParts));
            settings.insert(QStringLiteral("address"), addresses);
        }
        if (!server.privateKey.trimmed().isEmpty()) {
            settings.insert(QStringLiteral("secretKey"), server.privateKey);
        }
        if (server.wireguardMtu > 0) {
            settings.insert(QStringLiteral("mtu"), server.wireguardMtu);
        }
        outbound.insert(QStringLiteral("settings"), settings);
        return outbound;
    }

    QJsonObject settings;
    settings.insert(QStringLiteral("address"), server.address);
    settings.insert(QStringLiteral("port"), server.port);
    settings.insert(QStringLiteral("id"), server.id);

    if (server.configType == ConfigType::VLESS) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("vless"));
        settings.insert(QStringLiteral("encryption"), QStringLiteral("none"));
        if (!server.flow.trimmed().isEmpty()) {
            settings.insert(QStringLiteral("flow"), server.flow);
        }
        // No packetEncoding: current Xray vless settings no longer parse it.
    } else if (server.configType == ConfigType::VMess) {
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("vmess"));
        // No alterId: current Xray vmess settings no longer parse it.
        settings.insert(QStringLiteral("security"), server.security.trimmed().isEmpty() ? QStringLiteral("auto") : server.security);
        if (resolveMuxEnabled(config, server)) {
            // settings.multiplex replaces the top-level outbound mux object,
            // which Xray v26.12.22 ignores; a positive concurrency enables it
            // and there is no enabled key, so disabled means omitted.
            QJsonObject multiplex;
            multiplex.insert(QStringLiteral("concurrency"), 8);
            settings.insert(QStringLiteral("multiplex"), multiplex);
        }
    } else {
        // This core has no outbound implementation for the protocol. Returning
        // an empty object makes the caller fail with a clear message instead of
        // silently emitting a VMess outbound for an unrelated protocol.
        return {};
    }

    outbound.insert(QStringLiteral("settings"), settings);
    return outbound;
}

QJsonObject buildDirectOutbound(const Config& config)
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    outbound.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));

    QJsonObject settings;
    if (!config.dns().domainStrategyForFreedom.trimmed().isEmpty()) {
        settings.insert(QStringLiteral("domainStrategy"), config.dns().domainStrategyForFreedom.trimmed());
        settings.insert(QStringLiteral("userLevel"), 0);
    }

    outbound.insert(QStringLiteral("settings"), settings);
    return outbound;
}

QJsonObject buildBlackholeOutbound()
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("tag"), QStringLiteral("block"));
    outbound.insert(QStringLiteral("protocol"), QStringLiteral("blackhole"));
    outbound.insert(QStringLiteral("settings"), QJsonObject());
    return outbound;
}

QJsonObject buildFragmentOutbound()
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("tag"), QStringLiteral("frag-proxy"));
    outbound.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));

    QJsonObject settings;
    QJsonObject fragment;
    fragment.insert(QStringLiteral("packets"), QStringLiteral("tlshello"));
    fragment.insert(QStringLiteral("length"), QStringLiteral("100-200"));
    fragment.insert(QStringLiteral("interval"), QStringLiteral("10-20"));
    settings.insert(QStringLiteral("fragment"), fragment);
    outbound.insert(QStringLiteral("settings"), settings);
    return outbound;
}

} // namespace XrayOutboundConfigFragments
