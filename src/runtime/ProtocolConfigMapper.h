#pragma once

#include <QString>

#include "domain/models/Config.h"
#include "domain/models/VmessItem.h"

class ProtocolConfigMapper {
public:
    // The sing-box outbound `network` value for this server, or empty to omit the
    // field. sing-box reads `network` as "which networks this outbound may carry",
    // not as the transport type VmessItem::network stores -- writing "tcp" for a
    // tcp/ws/grpc transport therefore disabled UDP for the node outright
    // ("UDP is not supported by outbound: proxy"), whatever the node supports.
    // Omitting the field is sing-box's tcp+udp default; only a quic transport,
    // which genuinely cannot carry TCP, still names its network.
    static QString resolveSingBoxNetwork(const VmessItem& server); // empty = omit
    static QString resolveSingBoxOutboundType(ConfigType type);
    static QString normalizeSingBoxLogLevel(const QString& level);
    static QString resolveServerName(const VmessItem& server);
    static QString resolveFingerprint(const Config& config, const VmessItem& server);
    static QString resolveRealityFingerprint(const Config& config, const VmessItem& server);
    static bool isRealityTransport(const QString& value);
    static bool isValidRealityShortId(const QString& value);
    static bool resolveAllowInsecure(const QString& value, bool fallbackValue);
};
