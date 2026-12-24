#include <QtTest>

#include "appcore/TunSettingsApplyDecision.h"

class TunSettingsApplyDecisionTests : public QObject {
    Q_OBJECT

private slots:
    void enablingTunWhileCoreRunningRequestsRestartWhenElevated();
    void enablingTunWithoutElevationBlocksRuntimeApplyOnWindows();
    void enablingTunWithoutElevationPreservesConfiguredTunForSave();
    void enablingTunWithoutElevationAlsoPersistsProxyOn();
    void changingTunParametersWhileTunDisabledDoesNotCountAsRuntimeChange();
    void configuredTunWithoutElevationBlocksOtherRuntimeHotApply();
    void dnsChangeRequestsRuntimeHotApply();
    void coreFieldChangeRequestsRuntimeHotApply();
    void sniffingChangeRequestsRuntimeHotApply();
    void changingTunRouteExcludeAddressRequestsRestart();
    void tunRouteExcludeAddressComparesNormalized();
    void tunRouteExclusionAcceptsOnlyCidrs();
};

void TunSettingsApplyDecisionTests::enablingTunWhileCoreRunningRequestsRestartWhenElevated()
{
    Config previous;
    Config updated = previous;
    updated.tun().tunModeItem.enableTun = true;

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, true, true);

    QVERIFY(decision.tunSettingsChanged);
    QVERIFY(decision.tunRuntimeChanged);
    QVERIFY(!decision.requiresAdminForConfiguredTun);
    QVERIFY(decision.shouldRestartRunningCore);
}

void TunSettingsApplyDecisionTests::enablingTunWithoutElevationBlocksRuntimeApplyOnWindows()
{
    Config previous;
    Config updated = previous;
    updated.tun().tunModeItem.enableTun = true;

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, false, true);

    QVERIFY(decision.tunSettingsChanged);
    QVERIFY(decision.tunRuntimeChanged);
    QVERIFY(decision.requiresAdminForConfiguredTun);
    QVERIFY(!decision.shouldRestartRunningCore);
    QVERIFY(isTunRuntimeBlocked(updated, true, false));
}

void TunSettingsApplyDecisionTests::enablingTunWithoutElevationPreservesConfiguredTunForSave()
{
    Config previous;
    Config updated = previous;
    updated.tun().tunModeItem.enableTun = true;
    updated.tun().tunModeItem.autoRoute = true;

    const TunSettingsSaveBehavior behavior =
        evaluateTunSettingsSaveBehavior(previous, updated, true, false, true);

    QVERIFY(behavior.configToPersist.tun().tunModeItem.enableTun);
    QVERIFY(behavior.configToPersist.tun().tunModeItem.autoRoute);
    QVERIFY(behavior.applyDecision.requiresAdminForConfiguredTun);
    QVERIFY(!behavior.applyDecision.shouldRestartRunningCore);
    QVERIFY(behavior.shouldPromptForAdminRestart);
}

void TunSettingsApplyDecisionTests::enablingTunWithoutElevationAlsoPersistsProxyOn()
{
    Config previous;

    const Config updated = prepareTunToggleConfigForSave(previous, true, true, false);

    QVERIFY(updated.tun().tunModeItem.enableTun);
    QVERIFY(updated.ui().mainProxyEnabled);
    QCOMPARE(updated.sysProxyType, toLegacySystemProxyModeValue(SystemProxyMode::ForcedChange));

    const TunSettingsSaveBehavior behavior =
        evaluateTunSettingsSaveBehavior(previous, updated, true, false, true);

    QVERIFY(behavior.configToPersist.tun().tunModeItem.enableTun);
    QVERIFY(behavior.configToPersist.ui().mainProxyEnabled);
    QCOMPARE(
        behavior.configToPersist.sysProxyType,
        toLegacySystemProxyModeValue(SystemProxyMode::ForcedChange));
    QVERIFY(behavior.shouldPromptForAdminRestart);
}

void TunSettingsApplyDecisionTests::changingTunParametersWhileTunDisabledDoesNotCountAsRuntimeChange()
{
    Config previous;
    Config updated = previous;
    updated.tun().tunModeItem.mtu = 1500;
    updated.tun().tunModeItem.autoRoute = true;

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, true, true);

    QVERIFY(decision.tunSettingsChanged);
    QVERIFY(!decision.tunRuntimeChanged);
    QVERIFY(!decision.requiresAdminForConfiguredTun);
    QVERIFY(!decision.shouldRestartRunningCore);
}

void TunSettingsApplyDecisionTests::configuredTunWithoutElevationBlocksOtherRuntimeHotApply()
{
    Config previous;
    previous.tun().tunModeItem.enableTun = true;

    Config updated = previous;
    updated.localPort = previous.localPort + 1;

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, false, true);

    QVERIFY(!decision.tunSettingsChanged);
    QVERIFY(decision.requiresAdminForConfiguredTun);
    QVERIFY(!shouldHotApplyRuntimeSettings(previous, updated, decision));
}

void TunSettingsApplyDecisionTests::dnsChangeRequestsRuntimeHotApply()
{
    Config previous;
    Config updated = previous;
    updated.dns().remoteDns = QStringLiteral("https://dns.google/dns-query");

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, true, true);

    QVERIFY(!decision.tunSettingsChanged);
    QVERIFY(!decision.requiresAdminForConfiguredTun);
    QVERIFY(shouldHotApplyRuntimeSettings(previous, updated, decision));
}

void TunSettingsApplyDecisionTests::coreFieldChangeRequestsRuntimeHotApply()
{
    Config previous;
    Config updated = previous;
    updated.mux4SboxProtocol = QStringLiteral("smux");

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, true, true);

    QVERIFY(!decision.tunRuntimeChanged);
    QVERIFY(shouldHotApplyRuntimeSettings(previous, updated, decision));
}

void TunSettingsApplyDecisionTests::sniffingChangeRequestsRuntimeHotApply()
{
    Config previous;
    Config updated = previous;
    updated.sniffingEnabled = !previous.sniffingEnabled;

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, true, true);

    QVERIFY(!decision.tunRuntimeChanged);
    QVERIFY(shouldHotApplyRuntimeSettings(previous, updated, decision));
}

void TunSettingsApplyDecisionTests::changingTunRouteExcludeAddressRequestsRestart()
{
    Config previous;
    previous.tun().tunModeItem.enableTun = true;
    Config updated = previous;
    updated.tun().tunModeItem.routeExcludeAddress = QStringList{QStringLiteral("192.168.0.0/16")};

    const TunSettingsApplyDecision decision =
        evaluateTunSettingsApply(previous, updated, true, true, true);

    QVERIFY(decision.tunSettingsChanged);
    QVERIFY(decision.tunRuntimeChanged);
    QVERIFY(decision.shouldRestartRunningCore);
}

void TunSettingsApplyDecisionTests::tunRouteExcludeAddressComparesNormalized()
{
    // Pressing OK on an unchanged page must not restart the core just because the text was
    // spelled differently or carried an entry that is dropped anyway.
    TunModeItem lhs;
    lhs.routeExcludeAddress = QStringList{QStringLiteral("192.168.0.0/16")};
    TunModeItem rhs;
    rhs.routeExcludeAddress = QStringList{
        QStringLiteral(" 192.168.4.4/16"),
        QStringLiteral("garbage"),
        QStringLiteral("192.168.0.0/16")};
    QVERIFY(areTunModeItemsEqual(lhs, rhs));

    rhs.routeExcludeAddress.append(QStringLiteral("10.0.0.0/8"));
    QVERIFY(!areTunModeItemsEqual(lhs, rhs));
}

void TunSettingsApplyDecisionTests::tunRouteExclusionAcceptsOnlyCidrs()
{
    QCOMPARE(TunRouteExclusion::canonicalCidr(QStringLiteral("192.168.1.7/24")), QStringLiteral("192.168.1.0/24"));
    QCOMPARE(TunRouteExclusion::canonicalCidr(QStringLiteral("10.0.0.0/8")), QStringLiteral("10.0.0.0/8"));
    QCOMPARE(TunRouteExclusion::canonicalCidr(QStringLiteral("fd00::/8")), QStringLiteral("fd00::/8"));
    QCOMPARE(TunRouteExclusion::canonicalCidr(QStringLiteral("0.0.0.0/0")), QStringLiteral("0.0.0.0/0"));
    QVERIFY(!TunRouteExclusion::isValidCidr(QStringLiteral("192.168.1.1")));
    QVERIFY(!TunRouteExclusion::isValidCidr(QStringLiteral("192.168.1.0/33")));
    QVERIFY(!TunRouteExclusion::isValidCidr(QStringLiteral("192.168.1.0/255.255.255.0")));
    QVERIFY(!TunRouteExclusion::isValidCidr(QStringLiteral("192.168.1.0/")));
    QVERIFY(!TunRouteExclusion::isValidCidr(QStringLiteral("fd00::/129")));
    QVERIFY(!TunRouteExclusion::isValidCidr(QStringLiteral("example.com/24")));

    QCOMPARE(TunRouteExclusion::splitEntries(QStringLiteral("192.168.0.0/16\n\n 10.0.0.0/8, fd00::/8;x")),
             (QStringList{QStringLiteral("192.168.0.0/16"),
                          QStringLiteral("10.0.0.0/8"),
                          QStringLiteral("fd00::/8"),
                          QStringLiteral("x")}));
    QCOMPARE(TunRouteExclusion::invalidEntries(QStringLiteral("192.168.0.0/16\nbad\nbad\n1.2.3.4")),
             (QStringList{QStringLiteral("bad"), QStringLiteral("1.2.3.4")}));
}

QTEST_MAIN(TunSettingsApplyDecisionTests)

#include "TunSettingsApplyDecisionTests.moc"
