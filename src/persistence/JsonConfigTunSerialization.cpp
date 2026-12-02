#include "persistence/JsonConfigTunSerialization.h"

#include "common/TunRouteExclusion.h"
#include "persistence/JsonConfigUtils.h"

namespace {

using namespace JsonConfigUtils;

TunModeItem parseTunModeItem(const QJsonObject& object)
{
    TunModeItem item;
    item.enableTun = readBool(object, QStringLiteral("enableTun"), false);
    item.autoRoute = readBool(object, QStringLiteral("autoRoute"), true);
    item.strictRoute = readBool(object, QStringLiteral("strictRoute"), true);
    item.stack = readString(object, QStringLiteral("stack"), QStringLiteral("system"));
    item.mtu = readInt(object, QStringLiteral("mtu"), 9000);
    item.enableIPv6Address = readBool(object, QStringLiteral("enableIPv6Address"), false);
    item.icmpRouting = readString(object, QStringLiteral("icmpRouting"), QStringLiteral("rule")).trimmed();
    if (item.icmpRouting.isEmpty()) {
        item.icmpRouting = QStringLiteral("rule");
    }
    // A file written before the default changed carries no "udpRouting" key (the writer
    // skipped the old default), so it now reads as "rule". That flip is deliberate: the
    // old default leaked the real address through WebRTC/QUIC, and the only trace a user
    // gets is the settings-page warning plus the UDP relay diagnosis. "direct" is still
    // one click away for anyone who needs it.
    item.udpRouting = readString(object, QStringLiteral("udpRouting"), QStringLiteral("rule")).trimmed();
    if (item.udpRouting.isEmpty()) {
        item.udpRouting = QStringLiteral("rule");
    }
    item.enableLegacyProtect = readBool(object, QStringLiteral("enableLegacyProtect"), false);
    // A hand-edited entry that is not a CIDR is dropped here rather than handed
    // to the core, which would refuse the whole config over it.
    item.routeExcludeAddress = TunRouteExclusion::normalizedCidrList(
        readStringList(object, QStringLiteral("routeExcludeAddress")));
    return item;
}

QJsonObject toTunModeItem(const TunModeItem& item)
{
    QJsonObject object;
    writeIfTrue(object, QStringLiteral("enableTun"), item.enableTun);
    writeIfNotDefault(object, QStringLiteral("autoRoute"), item.autoRoute, true);
    writeIfNotDefault(object, QStringLiteral("strictRoute"), item.strictRoute, true);
    writeIfNotDefault(object, QStringLiteral("mtu"), item.mtu, 9000);
    writeIfTrue(object, QStringLiteral("enableIPv6Address"), item.enableIPv6Address);
    writeIfTrue(object, QStringLiteral("enableLegacyProtect"), item.enableLegacyProtect);
    writeIfNotDefault(object, QStringLiteral("stack"), item.stack, QStringLiteral("system"));
    if (item.icmpRouting.trimmed() != QStringLiteral("rule")) {
        object.insert(QStringLiteral("icmpRouting"), item.icmpRouting);
    }
    if (item.udpRouting.trimmed() != QStringLiteral("rule")) {
        object.insert(QStringLiteral("udpRouting"), item.udpRouting);
    }
    writeStringListIfNotEmpty(
        object,
        QStringLiteral("routeExcludeAddress"),
        TunRouteExclusion::normalizedCidrList(item.routeExcludeAddress));
    return object;
}

} // namespace

namespace JsonConfigTunSerialization {

void read(const QJsonObject& root, TunConfigState& config)
{
    config.tunModeItem = parseTunModeItem(readObject(root, QStringLiteral("tunModeItem")));
}

void write(QJsonObject& root, const TunConfigState& config)
{
    const QJsonObject tunModeItem = toTunModeItem(config.tunModeItem);
    writeObjectIfNotEmpty(root, QStringLiteral("tunModeItem"), tunModeItem);
}

} // namespace JsonConfigTunSerialization
