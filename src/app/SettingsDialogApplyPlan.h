#pragma once

#include <QString>
#include <QStringList>

#include "appcore/TunSettingsApplyDecision.h"
#include "common/LocalPortOption.h"
#include "domain/models/Config.h"
#include "domain/models/SubItem.h"

struct SettingsDialogApplyPlan {
    TunSettingsSaveBehavior tunSaveBehavior;
    bool dirty = false;
    bool autoRunChanged = false;
    bool systemProxySettingsChanged = false;
    bool languageChanged = false;
    bool themeChanged = false;
    bool runtimeSettingsChanged = false;
};

inline QString normalizeSettingsLanguageCode(QString value)
{
    value = value.trimmed().toLower();
    value.replace(QChar('-'), QChar('_'));
    return value;
}

inline QString normalizeSettingsThemeName(QString value)
{
    value = value.trimmed();
    if (value.compare(QStringLiteral("Dark"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("Dark");
    }

    // "System" is a preference, not a palette: it has to stay distinct here or the
    // comparison below folds Light and Follow-system together, the plan reports
    // "nothing changed", and the save step skips persisting the new choice -- the
    // user picks Follow system, sees the dialog close, and the setting is lost on
    // restart. The aliases match AppTheme::isSystemThemeName().
    if (value.compare(QStringLiteral("System"), Qt::CaseInsensitive) == 0
        || value.compare(QStringLiteral("Follow"), Qt::CaseInsensitive) == 0
        || value.compare(QStringLiteral("Auto"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("System");
    }

    return QStringLiteral("Light");
}

inline QStringList normalizedSettingsStringList(QStringList values)
{
    for (QString& value : values) {
        value = value.trimmed();
    }
    values.removeAll(QString());
    return values;
}

// Identity as well as content. The list comparison walks both lists in order, so a reorder is
// caught by the id mismatch at some index -- the id has always taken part in this comparison, and
// that is what keeps an edit which only swaps two rows from reading as "nothing changed" and being
// dropped while the dialog closes as if saved. `SettingsDialogTests` pins the behaviour now that
// reordering is something the settings page can actually express.
inline bool areSettingsSubItemsEqual(const SubItem& lhs, const SubItem& rhs)
{
    return lhs.id.trimmed() == rhs.id.trimmed()
        && lhs.remarks.trimmed() == rhs.remarks.trimmed()
        && lhs.url.trimmed() == rhs.url.trimmed()
        && lhs.enabled == rhs.enabled
        && lhs.userAgent.trimmed() == rhs.userAgent.trimmed();
}

inline bool areSettingsSubscriptionsEqual(const QList<SubItem>& lhs, const QList<SubItem>& rhs)
{
    if (lhs.size() != rhs.size()) {
        return false;
    }

    for (int index = 0; index < lhs.size(); ++index) {
        if (!areSettingsSubItemsEqual(lhs.at(index), rhs.at(index))) {
            return false;
        }
    }
    return true;
}

inline bool areSettingsDnsFieldsEqual(const DnsConfigState& lhs, const DnsConfigState& rhs)
{
    return areDnsConfigFieldsEqual(lhs, rhs);
}

inline bool areSettingsRoutingRulesEqual(const RoutingRule& lhs, const RoutingRule& rhs)
{
    return lhs.type.trimmed() == rhs.type.trimmed()
        && lhs.enabled == rhs.enabled
        && lhs.outboundTag.trimmed() == rhs.outboundTag.trimmed()
        && normalizedSettingsStringList(lhs.domain) == normalizedSettingsStringList(rhs.domain)
        && normalizedSettingsStringList(lhs.ip) == normalizedSettingsStringList(rhs.ip)
        && normalizedSettingsStringList(lhs.protocol) == normalizedSettingsStringList(rhs.protocol)
        && normalizedSettingsStringList(lhs.process) == normalizedSettingsStringList(rhs.process)
        && lhs.port.trimmed() == rhs.port.trimmed()
        && lhs.network.trimmed() == rhs.network.trimmed()
        && normalizedSettingsStringList(lhs.inboundTag) == normalizedSettingsStringList(rhs.inboundTag);
}

inline bool areSettingsRoutingRuleListsEqual(const QList<RoutingRule>& lhs, const QList<RoutingRule>& rhs)
{
    if (lhs.size() != rhs.size()) {
        return false;
    }

    for (int index = 0; index < lhs.size(); ++index) {
        if (!areSettingsRoutingRulesEqual(lhs.at(index), rhs.at(index))) {
            return false;
        }
    }
    return true;
}

inline bool areSettingsRoutingItemsEqual(const RoutingItem& lhs, const RoutingItem& rhs)
{
    return lhs.id.trimmed() == rhs.id.trimmed()
        && lhs.remarks.trimmed() == rhs.remarks.trimmed()
        && lhs.url.trimmed() == rhs.url.trimmed()
        && lhs.enabled == rhs.enabled
        && lhs.builtin == rhs.builtin
        && lhs.customIcon.trimmed() == rhs.customIcon.trimmed()
        && areSettingsRoutingRuleListsEqual(lhs.rules, rhs.rules);
}

inline bool areSettingsRoutingItemListsEqual(const QList<RoutingItem>& lhs, const QList<RoutingItem>& rhs)
{
    if (lhs.size() != rhs.size()) {
        return false;
    }

    for (int index = 0; index < lhs.size(); ++index) {
        if (!areSettingsRoutingItemsEqual(lhs.at(index), rhs.at(index))) {
            return false;
        }
    }
    return true;
}

// Every field the General page writes must be listed here. The apply step treats
// "nothing this dialog owns changed" as a reason to return without saving, so a
// field missing from this list makes a lone edit vanish: the checkbox is checked,
// OK is pressed, nothing is persisted, and the dialog reopens with it cleared.
inline bool areSettingsGeneralFieldsEqual(const Config& previousConfig, const Config& updatedConfig)
{
    return previousConfig.ui().showMainOnStartup == updatedConfig.ui().showMainOnStartup
        && previousConfig.ui().autoRunEnabled == updatedConfig.ui().autoRunEnabled
        && previousConfig.allowLanConnection == updatedConfig.allowLanConnection
        && previousConfig.sniffingEnabled == updatedConfig.sniffingEnabled
        && previousConfig.routeOnly == updatedConfig.routeOnly
        && effectiveLocalPort(previousConfig.localPort) == effectiveLocalPort(updatedConfig.localPort)
        && previousConfig.dns().defaultAllowInsecure == updatedConfig.dns().defaultAllowInsecure
        && previousConfig.dns().defaultFingerprint.trimmed() == updatedConfig.dns().defaultFingerprint.trimmed()
        && previousConfig.defaults().speedPingTestUrl.trimmed() == updatedConfig.defaults().speedPingTestUrl.trimmed()
        && previousConfig.skipOutboundCheck == updatedConfig.skipOutboundCheck
        && previousConfig.subscriptionAutoUpdateEnabled == updatedConfig.subscriptionAutoUpdateEnabled
        && previousConfig.subscriptionAutoUpdateIntervalHours == updatedConfig.subscriptionAutoUpdateIntervalHours
        && previousConfig.ui().terminalProxyEnabled == updatedConfig.ui().terminalProxyEnabled
        && previousConfig.ui().showRealtimeTraffic == updatedConfig.ui().showRealtimeTraffic
        && previousConfig.ui().logToFileEnabled == updatedConfig.ui().logToFileEnabled
        && previousConfig.ui().autoBackupConfig == updatedConfig.ui().autoBackupConfig
        && clampedAutoBackupCount(previousConfig.ui().autoBackupCount)
            == clampedAutoBackupCount(updatedConfig.ui().autoBackupCount)
        && normalizeSettingsLanguageCode(previousConfig.ui().languageCode)
            == normalizeSettingsLanguageCode(updatedConfig.ui().languageCode)
        && normalizeSettingsThemeName(previousConfig.ui().themeName)
            == normalizeSettingsThemeName(updatedConfig.ui().themeName);
}

inline bool areSettingsCoreFieldsEqual(const Config& previousConfig, const Config& updatedConfig)
{
    return areCoreConfigFieldsEqual(previousConfig, updatedConfig);
}

inline bool areSettingsTunFieldsEqual(const Config& previousConfig, const Config& updatedConfig)
{
    return areTunModeItemsEqual(previousConfig.tun().tunModeItem, updatedConfig.tun().tunModeItem);
}

inline bool areSettingsRoutingFieldsEqual(const Config& previousConfig, const Config& updatedConfig)
{
    return previousConfig.collection().routingModeId.trimmed() == updatedConfig.collection().routingModeId.trimmed()
        && areSettingsRoutingItemListsEqual(
            previousConfig.collection().customRoutingItems,
            updatedConfig.collection().customRoutingItems)
        && areSettingsRoutingRuleListsEqual(
            previousConfig.collection().routingCustomRules,
            updatedConfig.collection().routingCustomRules)
        && previousConfig.ui().settingsRoutingRuleTabKey.trimmed()
            == updatedConfig.ui().settingsRoutingRuleTabKey.trimmed();
}

inline bool areSettingsOwnedFieldsEqual(const Config& previousConfig, const Config& updatedConfig)
{
    return areSettingsGeneralFieldsEqual(previousConfig, updatedConfig)
        && areSettingsCoreFieldsEqual(previousConfig, updatedConfig)
        && areSettingsTunFieldsEqual(previousConfig, updatedConfig)
        && areSettingsDnsFieldsEqual(previousConfig.dns(), updatedConfig.dns())
        && areSettingsRoutingFieldsEqual(previousConfig, updatedConfig)
        && areSettingsSubscriptionsEqual(
            previousConfig.collection().subscriptions,
            updatedConfig.collection().subscriptions);
}

inline SettingsDialogApplyPlan evaluateSettingsDialogApplyPlan(
    const Config& previousConfig,
    const Config& updatedConfig,
    bool isWindows,
    bool isProcessElevated,
    bool isCoreRunning)
{
    SettingsDialogApplyPlan plan;
    plan.dirty = !areSettingsOwnedFieldsEqual(previousConfig, updatedConfig);
    plan.tunSaveBehavior = evaluateTunSettingsSaveBehavior(
        previousConfig,
        updatedConfig,
        isWindows,
        isProcessElevated,
        isCoreRunning);
    // showRealtimeTraffic is baked into the generated core config: the
    // control API section (sing-box clash_api / mihomo external-controller)
    // only appears while it is on, so toggling it either way has to
    // regenerate the config and restart a running core, exactly like the
    // other runtime fields. terminalProxyEnabled deliberately does not
    // join it: the terminal variables are applied and restored by the app
    // layer on activation/stop and immediately on toggle, so a toggle
    // takes effect without touching the core -- it only has to reach the
    // dirty comparison above so the choice persists. The elevation gate
    // matches shouldHotApplyRuntimeSettings: when the configured TUN needs an
    // admin restart, that restart regenerates the config anyway.
    plan.runtimeSettingsChanged = shouldHotApplyRuntimeSettings(
                                     previousConfig,
                                     updatedConfig,
                                     plan.tunSaveBehavior.applyDecision)
        || (!plan.tunSaveBehavior.applyDecision.requiresAdminForConfiguredTun
            && previousConfig.ui().showRealtimeTraffic != updatedConfig.ui().showRealtimeTraffic);
    plan.autoRunChanged = previousConfig.ui().autoRunEnabled != updatedConfig.ui().autoRunEnabled;
    // Normalised the same way as the general-page comparison above. An unset port and the default
    // it stands for are one value; treating them as two made a save with nothing edited reapply
    // the system proxy and restart the core.
    plan.systemProxySettingsChanged =
        effectiveLocalPort(previousConfig.localPort) != effectiveLocalPort(updatedConfig.localPort)
        || previousConfig.systemProxyAdvancedProtocol != updatedConfig.systemProxyAdvancedProtocol;
    plan.languageChanged =
        normalizeSettingsLanguageCode(previousConfig.ui().languageCode)
        != normalizeSettingsLanguageCode(updatedConfig.ui().languageCode);
    plan.themeChanged =
        normalizeSettingsThemeName(previousConfig.ui().themeName)
        != normalizeSettingsThemeName(updatedConfig.ui().themeName);
    return plan;
}
