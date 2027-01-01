#pragma once

#include "common/LocalPortOption.h"
#include "common/SystemProxyMode.h"
#include "common/TunRouteExclusion.h"
#include "domain/models/Config.h"
#include "runtime/ProtocolCoreCompat.h"

inline QList<CoreTypeItem> normalizedCoreTypeItemsForComparison(const Config& config)
{
    QList<CoreTypeItem> items;
    const QList<ConfigType> protocols = configurableCoreProtocols();
    items.reserve(protocols.size());

    for (const ConfigType configType : protocols) {
        const CoreType configuredCore = configuredCoreTypeForProtocol(config, configType);
        const CoreType effectiveCore = configuredCore == CoreType::Unknown
            ? defaultCoreTypeForProtocol(configType)
            : configuredCore;
        items.append(CoreTypeItem{
            static_cast<int>(configType),
            static_cast<int>(effectiveCore)});
    }

    return items;
}

inline TunModeItem normalizedTunModeItem(TunModeItem item)
{
    item.stack = item.stack.trimmed();
    if (item.stack.isEmpty()) {
        item.stack = QStringLiteral("system");
    }

    if (item.mtu <= 0) {
        item.mtu = 9000;
    }

    item.icmpRouting = item.icmpRouting.trimmed();
    if (item.icmpRouting.isEmpty()) {
        item.icmpRouting = QStringLiteral("rule");
    }

    item.udpRouting = item.udpRouting.trimmed();
    if (item.udpRouting.isEmpty()) {
        item.udpRouting = QStringLiteral("rule");
    }

    item.routeExcludeAddress = TunRouteExclusion::normalizedCidrList(item.routeExcludeAddress);

    return item;
}

struct TunSettingsApplyDecision {
    bool tunSettingsChanged = false;
    bool tunRuntimeChanged = false;
    bool requiresAdminForConfiguredTun = false;
    bool shouldRestartRunningCore = false;
};

struct TunSettingsSaveBehavior {
    Config configToPersist;
    TunSettingsApplyDecision applyDecision;
    bool shouldPromptForAdminRestart = false;
};

inline bool areTunModeItemsEqual(const TunModeItem& lhs, const TunModeItem& rhs)
{
    const TunModeItem normalizedLhs = normalizedTunModeItem(lhs);
    const TunModeItem normalizedRhs = normalizedTunModeItem(rhs);
    return normalizedLhs.enableTun == normalizedRhs.enableTun
        && normalizedLhs.autoRoute == normalizedRhs.autoRoute
        && normalizedLhs.strictRoute == normalizedRhs.strictRoute
        && normalizedLhs.stack == normalizedRhs.stack
        && normalizedLhs.mtu == normalizedRhs.mtu
        && normalizedLhs.enableIPv6Address == normalizedRhs.enableIPv6Address
        && normalizedLhs.icmpRouting == normalizedRhs.icmpRouting
        && normalizedLhs.udpRouting == normalizedRhs.udpRouting
        && normalizedLhs.enableLegacyProtect == normalizedRhs.enableLegacyProtect
        && normalizedLhs.routeExcludeAddress == normalizedRhs.routeExcludeAddress;
}

inline TunSettingsApplyDecision evaluateTunSettingsApply(
    const Config& previous,
    const Config& updated,
    bool isWindows,
    bool isProcessElevated,
    bool isCoreRunning)
{
    TunSettingsApplyDecision decision;
    decision.tunSettingsChanged = !areTunModeItemsEqual(previous.tun().tunModeItem, updated.tun().tunModeItem);
    decision.tunRuntimeChanged = decision.tunSettingsChanged
        && (previous.tun().tunModeItem.enableTun || updated.tun().tunModeItem.enableTun);
    decision.requiresAdminForConfiguredTun =
        isWindows && updated.tun().tunModeItem.enableTun && !isProcessElevated;
    decision.shouldRestartRunningCore =
        decision.tunRuntimeChanged && isCoreRunning && !decision.requiresAdminForConfiguredTun;
    return decision;
}

inline bool isTunRuntimeBlocked(const Config& config, bool isWindows, bool isProcessElevated)
{
    return isWindows && config.tun().tunModeItem.enableTun && !isProcessElevated;
}

inline Config prepareTunToggleConfigForSave(
    Config config,
    bool enabled,
    bool isWindows,
    bool isProcessElevated)
{
    config.tun().tunModeItem.enableTun = enabled;
    if (enabled && isWindows && !isProcessElevated) {
        config.ui().mainProxyEnabled = true;
        config.sysProxyType = toLegacySystemProxyModeValue(SystemProxyMode::ForcedChange);
    }
    return config;
}

inline TunSettingsSaveBehavior evaluateTunSettingsSaveBehavior(
    const Config& previous,
    const Config& updated,
    bool isWindows,
    bool isProcessElevated,
    bool isCoreRunning)
{
    TunSettingsSaveBehavior behavior;
    behavior.applyDecision = evaluateTunSettingsApply(
        previous,
        updated,
        isWindows,
        isProcessElevated,
        isCoreRunning);
    behavior.shouldPromptForAdminRestart = behavior.applyDecision.requiresAdminForConfiguredTun;
    behavior.configToPersist = updated;
    if (behavior.shouldPromptForAdminRestart) {
        // Same normalization as prepareTunToggleConfigForSave: persist the
        // proxy preference together with TUN so the elevated restart actually
        // enables the core and system proxy via applyStartupSystemProxyPreference.
        behavior.configToPersist.ui().mainProxyEnabled = true;
        behavior.configToPersist.sysProxyType =
            toLegacySystemProxyModeValue(SystemProxyMode::ForcedChange);
    }
    return behavior;
}

// Field-by-field equality for the DNS page. Kept here rather than in
// SettingsDialogApplyPlan.h so the shared runtime hot-apply decision can use
// it too; the settings plan reuses it instead of duplicating the field list.
inline bool areDnsConfigFieldsEqual(const DnsConfigState& lhs, const DnsConfigState& rhs)
{
    return lhs.enableFragment == rhs.enableFragment
        && lhs.enableCacheFile4Sbox == rhs.enableCacheFile4Sbox
        && lhs.defaultFingerprint.trimmed() == rhs.defaultFingerprint.trimmed()
        && lhs.defaultUserAgent.trimmed() == rhs.defaultUserAgent.trimmed()
        && lhs.directDns.trimmed() == rhs.directDns.trimmed()
        && lhs.remoteDns.trimmed() == rhs.remoteDns.trimmed()
        && lhs.bootstrapDns.trimmed() == rhs.bootstrapDns.trimmed()
        && lhs.proxyServerDns.trimmed() == rhs.proxyServerDns.trimmed()
        && lhs.fakeIp == rhs.fakeIp
        && lhs.globalFakeIp == rhs.globalFakeIp
        && lhs.serveStale == rhs.serveStale
        && lhs.parallelQuery == rhs.parallelQuery
        && lhs.directExpectedIps.trimmed() == rhs.directExpectedIps.trimmed()
        && lhs.useSystemHosts == rhs.useSystemHosts
        && lhs.addCommonHosts == rhs.addCommonHosts
        && lhs.blockBindingQuery == rhs.blockBindingQuery
        && lhs.domainStrategyForFreedom.trimmed() == rhs.domainStrategyForFreedom.trimmed()
        && lhs.domainStrategyForProxy.trimmed() == rhs.domainStrategyForProxy.trimmed()
        && lhs.dnsHosts.trimmed() == rhs.dnsHosts.trimmed()
        && lhs.defaultAllowInsecure == rhs.defaultAllowInsecure;
}

// Core-page fields that are baked into the generated core config. Every one of
// these is read by a backend fragment, so changing it must regenerate the config.
inline bool areCoreConfigFieldsEqual(const Config& previous, const Config& updated)
{
    return previous.dns().enableCacheFile4Sbox == updated.dns().enableCacheFile4Sbox
        && previous.mux4SboxProtocol.trimmed() == updated.mux4SboxProtocol.trimmed()
        && previous.dns().enableFragment == updated.dns().enableFragment
        && previous.dns().defaultUserAgent.trimmed() == updated.dns().defaultUserAgent.trimmed()
        && normalizedCoreTypeItemsForComparison(previous)
            == normalizedCoreTypeItemsForComparison(updated)
        && previous.tun().tunModeItem.enableLegacyProtect
            == updated.tun().tunModeItem.enableLegacyProtect
        // Exact matrix on top of the normalised comparison above: picking
        // Automatic over a mixed matrix whose effective cores already match
        // the defaults is still a deliberate rewrite worth saving. The
        // dialog returns the stored matrix verbatim while the dropdown is
        // untouched, so this cannot false-positive on a no-op save.
        && previous.policy().coreTypeItems == updated.policy().coreTypeItems;
}

inline bool shouldHotApplyRuntimeSettings(
    const Config& previous,
    const Config& updated,
    const TunSettingsApplyDecision& tunDecision)
{
    return !tunDecision.requiresAdminForConfiguredTun
        && (effectiveLocalPort(previous.localPort) != effectiveLocalPort(updated.localPort)
            || previous.sniffingEnabled != updated.sniffingEnabled
            || previous.routeOnly != updated.routeOnly
            || previous.allowLanConnection != updated.allowLanConnection
            || !areDnsConfigFieldsEqual(previous.dns(), updated.dns())
            || !areCoreConfigFieldsEqual(previous, updated)
            || previous.collection().routingModeId != updated.collection().routingModeId
            || previous.collection().routingCustomRules != updated.collection().routingCustomRules
            || tunDecision.tunRuntimeChanged);
}
