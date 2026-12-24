#include "services/SpeedTestBatchConfig.h"

#include <QJsonArray>
#include <QJsonValue>

namespace {

const QString kLoopbackAddress = QStringLiteral("127.0.0.1");

QJsonObject buildLegacySocksInbound(int port, const QString& tag)
{
    QJsonObject inbound;
    inbound.insert(QStringLiteral("tag"), tag);
    inbound.insert(QStringLiteral("port"), port);
    inbound.insert(QStringLiteral("listen"), kLoopbackAddress);
    inbound.insert(QStringLiteral("protocol"), QStringLiteral("socks"));

    QJsonObject settings;
    settings.insert(QStringLiteral("auth"), QStringLiteral("noauth"));
    settings.insert(QStringLiteral("udp"), false);
    settings.insert(QStringLiteral("allowTransparent"), false);
    inbound.insert(QStringLiteral("settings"), settings);
    return inbound;
}

QJsonObject buildLegacyDirectOutbound()
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    outbound.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));
    outbound.insert(QStringLiteral("settings"), QJsonObject{});
    return outbound;
}

QJsonObject buildLegacyBlackholeOutbound()
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("tag"), QStringLiteral("block"));
    outbound.insert(QStringLiteral("protocol"), QStringLiteral("blackhole"));
    outbound.insert(QStringLiteral("settings"), QJsonObject{});
    return outbound;
}

QJsonObject buildLegacyRoutingRule(const QString& inboundTag, const QString& outboundTag)
{
    QJsonObject rule;
    rule.insert(QStringLiteral("type"), QStringLiteral("field"));
    QJsonArray tags;
    tags.append(inboundTag);
    rule.insert(QStringLiteral("inboundTag"), tags);
    rule.insert(QStringLiteral("outboundTag"), outboundTag);
    return rule;
}

QJsonObject buildSingBoxSocksInbound(int port, const QString& tag)
{
    QJsonObject inbound;
    inbound.insert(QStringLiteral("type"), QStringLiteral("socks"));
    inbound.insert(QStringLiteral("tag"), tag);
    inbound.insert(QStringLiteral("listen"), kLoopbackAddress);
    inbound.insert(QStringLiteral("listen_port"), port);
    return inbound;
}

QJsonObject buildSingBoxDirectOutbound()
{
    QJsonObject outbound;
    outbound.insert(QStringLiteral("type"), QStringLiteral("direct"));
    outbound.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    return outbound;
}

QJsonObject buildSingBoxRoutingRule(const QString& inboundTag, const QString& outboundTag)
{
    QJsonObject rule;
    QJsonArray tags;
    tags.append(inboundTag);
    rule.insert(QStringLiteral("inbound"), tags);
    rule.insert(QStringLiteral("outbound"), outboundTag);
    return rule;
}

} // namespace

namespace SpeedTestBatchConfig {

std::optional<std::pair<BatchFlavor, QJsonObject>> extractPrimaryOutbound(const QJsonObject& root)
{
    const QJsonValue outboundsValue = root.value(QStringLiteral("outbounds"));
    if (!outboundsValue.isArray()) {
        return std::nullopt;
    }
    const QJsonArray outboundsArray = outboundsValue.toArray();
    // Not simply the first outbound: with Xray fragment enabled the
    // fragment freedom outbound (tag "frag-proxy") is emitted first and
    // the node second, so taking outbounds[0] probed a direct connection
    // and reported dead nodes as reachable. Skip the auxiliary outbounds
    // the generators add around the node and take the first real one.
    QJsonObject outbound;
    for (const QJsonValue& value : outboundsArray) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject candidate = value.toObject();
        const QString tag = candidate.value(QStringLiteral("tag")).toString();
        const QString protocol = candidate.value(QStringLiteral("protocol")).toString();
        const QString type = candidate.value(QStringLiteral("type")).toString();
        if (tag == QStringLiteral("frag-proxy") || tag == QStringLiteral("direct")
            || tag == QStringLiteral("block") || protocol == QStringLiteral("freedom")
            || protocol == QStringLiteral("blackhole") || type == QStringLiteral("direct")
            || type == QStringLiteral("block")) {
            continue;
        }
        outbound = candidate;
        break;
    }
    if (outbound.isEmpty()) {
        return std::nullopt;
    }
    // The fragment dialer outbound is not carried into the batch config,
    // so a dialerProxy pointing at it would make the probe core reject
    // the config. The batch probe measures the node without fragment;
    // that is the reachability answer it exists to give.
    QJsonObject streamSettings = outbound.value(QStringLiteral("streamSettings")).toObject();
    QJsonObject sockopt = streamSettings.value(QStringLiteral("sockopt")).toObject();
    if (sockopt.value(QStringLiteral("dialerProxy")).toString() == QStringLiteral("frag-proxy")) {
        sockopt.remove(QStringLiteral("dialerProxy"));
        streamSettings.insert(QStringLiteral("sockopt"), sockopt);
        outbound.insert(QStringLiteral("streamSettings"), streamSettings);
    }
    if (outbound.contains(QStringLiteral("type"))) {
        return std::make_pair(BatchFlavor::SingBox, outbound);
    }
    if (outbound.contains(QStringLiteral("protocol"))) {
        return std::make_pair(BatchFlavor::Legacy, outbound);
    }
    return std::nullopt;
}

QJsonObject assembleLegacyConfig(const QList<ProbeEntry>& entries)
{
    QJsonObject root;
    QJsonObject log;
    log.insert(QStringLiteral("loglevel"), QStringLiteral("warning"));
    root.insert(QStringLiteral("log"), log);

    QJsonArray inbounds;
    QJsonArray outbounds;
    QJsonArray rules;
    for (const ProbeEntry& entry : entries) {
        inbounds.append(buildLegacySocksInbound(entry.socksPort, entry.inboundTag));
        outbounds.append(entry.outbound);
        rules.append(buildLegacyRoutingRule(entry.inboundTag, entry.outboundTag));
    }
    outbounds.append(buildLegacyDirectOutbound());
    outbounds.append(buildLegacyBlackholeOutbound());
    root.insert(QStringLiteral("inbounds"), inbounds);
    root.insert(QStringLiteral("outbounds"), outbounds);

    QJsonObject routing;
    routing.insert(QStringLiteral("domainStrategy"), QStringLiteral("AsIs"));
    routing.insert(QStringLiteral("rules"), rules);
    root.insert(QStringLiteral("routing"), routing);

    return root;
}

QJsonObject assembleSingBoxConfig(const QList<ProbeEntry>& entries)
{
    QJsonObject root;
    QJsonObject log;
    log.insert(QStringLiteral("level"), QStringLiteral("warn"));
    root.insert(QStringLiteral("log"), log);

    QJsonArray inbounds;
    QJsonArray outbounds;
    QJsonArray rules;
    for (const ProbeEntry& entry : entries) {
        inbounds.append(buildSingBoxSocksInbound(entry.socksPort, entry.inboundTag));
        outbounds.append(entry.outbound);
        rules.append(buildSingBoxRoutingRule(entry.inboundTag, entry.outboundTag));
    }
    outbounds.append(buildSingBoxDirectOutbound());
    root.insert(QStringLiteral("inbounds"), inbounds);
    root.insert(QStringLiteral("outbounds"), outbounds);

    QJsonObject route;
    route.insert(QStringLiteral("final"), QStringLiteral("direct"));
    route.insert(QStringLiteral("rules"), rules);
    root.insert(QStringLiteral("route"), route);

    return root;
}

} // namespace SpeedTestBatchConfig
