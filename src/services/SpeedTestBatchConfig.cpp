#include "services/SpeedTestBatchConfig.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QSet>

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

// The DNS server tag an outbound or DNS server names in its
// `domain_resolver`, in either spelling: a bare tag string (DNS servers) or
// an object with a `server` field (outbounds).
QString domainResolverTag(const QJsonObject& object)
{
    const QJsonValue resolver = object.value(QStringLiteral("domain_resolver"));
    if (resolver.isString()) {
        return resolver.toString().trimmed();
    }
    return resolver.toObject().value(QStringLiteral("server")).toString().trimmed();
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

QJsonObject assembleSingBoxConfig(const QList<ProbeEntry>& entries, const QJsonObject& dnsSection)
{
    // Which DNS servers the extracted outbounds name. With a proxy-server
    // DNS configured, every sing-box outbound carries
    // domain_resolver: proxy_server_dns, and that server only exists in the
    // generated config's dns section. The batch config used to drop the
    // section and keep the reference, so the probe core rejected the whole
    // batch over a dangling tag.
    QStringList referencedTags;
    for (const ProbeEntry& entry : entries) {
        const QString tag = domainResolverTag(entry.outbound);
        if (!tag.isEmpty() && !referencedTags.contains(tag)) {
            referencedTags.append(tag);
        }
    }

    // Carry the referenced servers, plus whatever they reference in turn
    // (a hostname-addressed proxy-server resolver names the bootstrap
    // server as its own domain_resolver). The rest of the section -- remote
    // DNS detouring through a "proxy" outbound the batch does not have,
    // routing rules, fake IP -- stays behind: the probe only needs the node
    // hostname resolved the way the real session resolves it.
    QSet<QString> carriedTags;
    QJsonArray dnsServers;
    if (!referencedTags.isEmpty()) {
        const QJsonArray sourceServers = dnsSection.value(QStringLiteral("servers")).toArray();
        QStringList pendingTags = referencedTags;
        while (!pendingTags.isEmpty()) {
            const QString tag = pendingTags.takeFirst();
            if (carriedTags.contains(tag)) {
                continue;
            }
            for (const QJsonValue& value : sourceServers) {
                const QJsonObject server = value.toObject();
                if (server.value(QStringLiteral("tag")).toString() != tag) {
                    continue;
                }
                carriedTags.insert(tag);
                const QString resolverTag = domainResolverTag(server);
                if (!resolverTag.isEmpty() && !carriedTags.contains(resolverTag)) {
                    pendingTags.append(resolverTag);
                }
                break;
            }
        }

        QSet<QString> batchOutboundTags{QStringLiteral("direct")};
        for (const ProbeEntry& entry : entries) {
            batchOutboundTags.insert(entry.outboundTag);
        }
        for (const QJsonValue& value : sourceServers) {
            QJsonObject server = value.toObject();
            if (!carriedTags.contains(server.value(QStringLiteral("tag")).toString())) {
                continue;
            }
            // A detour or resolver naming something the batch does not
            // carry is the same dangling reference one level down.
            const QString detour = server.value(QStringLiteral("detour")).toString().trimmed();
            if (!detour.isEmpty() && !batchOutboundTags.contains(detour)) {
                server.remove(QStringLiteral("detour"));
            }
            const QString resolverTag = domainResolverTag(server);
            if (!resolverTag.isEmpty() && !carriedTags.contains(resolverTag)) {
                server.remove(QStringLiteral("domain_resolver"));
            }
            dnsServers.append(server);
        }
    }

    QJsonObject root;
    QJsonObject log;
    log.insert(QStringLiteral("level"), QStringLiteral("warn"));
    root.insert(QStringLiteral("log"), log);

    QJsonArray inbounds;
    QJsonArray outbounds;
    QJsonArray rules;
    for (const ProbeEntry& entry : entries) {
        inbounds.append(buildSingBoxSocksInbound(entry.socksPort, entry.inboundTag));
        QJsonObject outbound = entry.outbound;
        const QString resolverTag = domainResolverTag(outbound);
        if (!resolverTag.isEmpty() && !carriedTags.contains(resolverTag)) {
            // No server behind the reference (no dns section was handed
            // over, or it did not declare the tag): drop the reference so
            // the node hostname resolves through the core default instead
            // of the batch failing to start at all.
            outbound.remove(QStringLiteral("domain_resolver"));
        }
        outbounds.append(outbound);
        rules.append(buildSingBoxRoutingRule(entry.inboundTag, entry.outboundTag));
    }
    outbounds.append(buildSingBoxDirectOutbound());
    root.insert(QStringLiteral("inbounds"), inbounds);
    root.insert(QStringLiteral("outbounds"), outbounds);

    if (!dnsServers.isEmpty()) {
        QJsonObject dns;
        dns.insert(QStringLiteral("servers"), dnsServers);
        root.insert(QStringLiteral("dns"), dns);
    }

    QJsonObject route;
    route.insert(QStringLiteral("final"), QStringLiteral("direct"));
    route.insert(QStringLiteral("rules"), rules);
    if (!dnsServers.isEmpty()) {
        // sing-box refuses a config with more than one DNS server and no
        // default resolver; the referenced server is the one meant for
        // outbound hostnames.
        QString defaultResolverTag;
        for (const QString& tag : referencedTags) {
            if (carriedTags.contains(tag)) {
                defaultResolverTag = tag;
                break;
            }
        }
        if (defaultResolverTag.isEmpty()) {
            defaultResolverTag = dnsServers.at(0).toObject().value(QStringLiteral("tag")).toString();
        }
        QJsonObject defaultResolver;
        defaultResolver.insert(QStringLiteral("server"), defaultResolverTag);
        route.insert(QStringLiteral("default_domain_resolver"), defaultResolver);
    }
    root.insert(QStringLiteral("route"), route);

    return root;
}

} // namespace SpeedTestBatchConfig
