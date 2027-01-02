#pragma once

#include <optional>
#include <utility>

#include <QJsonObject>
#include <QList>
#include <QString>

namespace SpeedTestBatchConfig {

struct ProbeEntry {
    QString indexId;
    QString serverName;
    int socksPort = 0;
    QString outboundTag;
    QString inboundTag;
    QJsonObject outbound;
    QString url;
};

enum class BatchFlavor {
    Legacy,
    SingBox,
};

std::optional<std::pair<BatchFlavor, QJsonObject>> extractPrimaryOutbound(const QJsonObject& root);
QJsonObject assembleLegacyConfig(const QList<ProbeEntry>& entries);
// `dnsSection` is the `dns` object of a generated client config the entries'
// outbounds were extracted from. An outbound can name a DNS server (the
// proxy-server resolver) that only exists in that section; the servers it
// references -- and the ones they reference in turn -- are carried into the
// batch config, and a reference with no server behind it is dropped rather
// than emitted dangling for the core to reject.
QJsonObject assembleSingBoxConfig(const QList<ProbeEntry>& entries, const QJsonObject& dnsSection = {});

} // namespace SpeedTestBatchConfig
