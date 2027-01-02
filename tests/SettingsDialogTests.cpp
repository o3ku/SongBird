#include <QtTest>

#include <cmath>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QPalette>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QStackedLayout>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTranslator>

#include "ui/dialogs/RoutingCustomRuleSupport.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/dialogs/SubscriptionSettingsPageWidget.h"
#include "ui/theme/AppTheme.h"

class SettingsDialogTests : public QObject {
    Q_OBJECT

private slots:
    void downloadButtonStartsInlineUpdate_data();
    void downloadButtonStartsInlineUpdate();
    void coreUpdateProgressRefreshesInlineStatus();
    void coreUpdateDownloadProgressDrivesProgressBar();
    void coreUpdateCancelRequestsAndDisablesButton();
    void failedCoreUpdateOffersRetryWithReason();
    void coreUpdateProgressBarTooltipReportsBytes();
    void successfulCoreUpdateFinishRestoresIdleStatus();
    void installedCoreVersionShowsUpdateAction();
    void sniffingEnabledCheckboxRoundTripsConfig();
    void sniffingToggleControlsRouteOnlyCheckbox();
    void routeOnlyCheckboxRoundTripsConfig();
    void enableFragmentCheckboxRoundTripsConfig();
    void enableCacheFile4SboxCheckboxRoundTripsConfig();
    void defaultAllowInsecureCheckboxRoundTripsConfig();
    void defaultAllowInsecureTooltipExplainsNodeOverridesAndUsesTranslation();
    void defaultUserAgentComboRoundTripsConfig();
    void defaultFingerprintComboRoundTripsConfig();
    void speedPingTestUrlRoundTripsConfig();
    void skipOutboundCheckRoundTripsConfig();
    void autoBackupCheckboxAndButtonRoundTripConfig();
    void themeComboRoundTripsConfig();
    void themeComboStoresFollowSystemPreference();
    void tunSettingsRoundTripsConfig();
    void tunToggleControlsDependentFields();
    void tunRouteExcludeAddressRoundTripsAndFollowsAutoRoute();
    void tunToggleControlsCoreLegacyProtect();
    void mux4SboxProtocolComboRoundTripsConfig();
    void updateTabDoesNotExposeRemovedTls13Option();
    void preferredCoreShowsAutomaticForDefaultMatrix();
    void preferredCoreShowsUnifiedCoreForEquivalentMatrix();
    void preferredCoreMixedMatrixShowsAutomaticAndSurvivesSave();
    void preferredCoreChangeWritesUnifiedMatrix();
    void settingsDialogOpenAndOkIsNoOpForLegacyConfig();
    void corePageUsesPlainContentWithoutGroupBoxes();
    void corePageShowsPreferredCoreAndDownloadTabs();
    void routingRuleNetworkAndProcessRoundTripConfig();
    void routingCustomRuleProcessRoundTripsThroughListEditor();
    void routingCustomRuleWithMultipleFieldKindsIsPreservedVerbatim();
    void routingCustomRuleWithMultipleFieldKindsRoundTripsThroughDialog();
    void routingCustomRuleOrderSurvivesPartitionAndCollect();
    void routingCustomRuleOrderSurvivesTheDialog();
    void routingCustomRuleListsRoundTripConfig();
    void routingPageShowsThreeAlwaysListsAndNoBaseRoute();
    void settingsDialogUsesCompactUiFontBaseline();
    void fakeIpToggleControlsGlobalFakeIpCheckbox();
    void dnsPageRoundTripsFields();
    void dnsPageBootstrapHintFollowsTheAddressesAboveIt();
    void dnsPageKeepsTheSameRowRhythmAsTheOtherFormPages();
    void dnsPageOwnsTheSingleCoreDnsOptionsInAdvanced();
    void subscriptionTableUsesServerTableStyle();
    void subscriptionTableUsesDarkThemePalette();
    void serverTableDarkThemePaintsAlternateRowsDark();
    void applicationThemeLoadsResourceStyleSheet();
    void subscriptionPageRoundTripsSelectedRowsAndItems();
    void subscriptionPageRemoveAsksBeforeRemovingSavedSubscription();
    void subscriptionPageKeepsServerStateTheTableNeverShows();
    void subscriptionPageRecalculatesLastUpdatedWhenShownAgain();
    void subscriptionPageNewRowDefaultsEmptyUserAgentAndAllowsCustomInput();
    void subscriptionRowMoveActionsReorderRowsAndPersistOrder();
    void subscriptionRowMoveActionsKeepTheMovedRowsSelected();
    void subscriptionRowMoveActionsMoveRowsWithoutIds();
    void subscriptionRowMoveActionsDisableAtTheEdges();
    void updateSelectedKeepsTheSubscriptionsThatWereSelectedBeforeAMove();
    void settingsDialogTabBarUsesImageReferenceStyleHooks();
    void settingsDialogSelectedTabReservesBoldTextWidth();
    void settingsDialogWidthRangeIs420To960();
    void selectTabOpensRoutingPage();
};

void SettingsDialogTests::downloadButtonStartsInlineUpdate_data()
{
    QTest::addColumn<QString>("buttonObjectName");
    QTest::addColumn<int>("expectedCoreType");

    QTest::newRow("xray") << QStringLiteral("coreDownloadButton_%1").arg(static_cast<int>(CoreType::Xray)) << static_cast<int>(CoreType::Xray);
    QTest::newRow("sing-box") << QStringLiteral("coreDownloadButton_%1").arg(static_cast<int>(CoreType::SingBox)) << static_cast<int>(CoreType::SingBox);
}

void SettingsDialogTests::downloadButtonStartsInlineUpdate()
{
    QFETCH(QString, buttonObjectName);
    QFETCH(int, expectedCoreType);

    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.setCoreVersion(CoreType::Xray, QString());
    dialog.setCoreVersion(CoreType::SingBox, QString());

    auto* button = dialog.findChild<QPushButton*>(buttonObjectName);
    QVERIFY(button != nullptr);
    QSignalSpy spy(&dialog, SIGNAL(coreDownloadRequested(int)));
    QVERIFY(spy.isValid());

    button->click();

    QCOMPARE(spy.count(), 1);
    QVERIFY(dialog.wasCoreDownloadRequested());
    QCOMPARE(static_cast<int>(dialog.requestedCoreDownload()), expectedCoreType);
    QCOMPARE(dialog.result(), 0);
    QVERIFY(!button->isHidden());
    QVERIFY(button->isEnabled());
}

void SettingsDialogTests::coreUpdateProgressRefreshesInlineStatus()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.setCoreVersion(CoreType::Xray, QString());
    dialog.setCoreVersion(CoreType::SingBox, QString());

    auto* xrayButton = dialog.findChild<QPushButton*>(QStringLiteral("coreDownloadButton_%1").arg(static_cast<int>(CoreType::Xray)));
    auto* xrayLabel = dialog.findChild<QLabel*>(QStringLiteral("coreVersionLabel_%1").arg(static_cast<int>(CoreType::Xray)));
    auto* xrayStatusLabel = dialog.findChild<QLabel*>(QStringLiteral("coreStatusLabel_%1").arg(static_cast<int>(CoreType::Xray)));
    QVERIFY(xrayButton != nullptr);
    QVERIFY(xrayLabel != nullptr);
    QVERIFY(xrayStatusLabel != nullptr);

    dialog.beginCoreUpdate(CoreType::Xray);
    dialog.setCoreUpdateProgress(CoreType::Xray, QStringLiteral("Downloading Xray package..."));

    QVERIFY(!xrayButton->isVisible());
    QCOMPARE(xrayLabel->text(), QStringLiteral("Downloading..."));
    QVERIFY(!xrayStatusLabel->isVisible());
}

void SettingsDialogTests::coreUpdateDownloadProgressDrivesProgressBar()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.setCoreVersion(CoreType::Xray, QString());

    const int xrayKey = static_cast<int>(CoreType::Xray);
    auto* xrayLabel = dialog.findChild<QLabel*>(QStringLiteral("coreVersionLabel_%1").arg(xrayKey));
    auto* xrayBar = dialog.findChild<QProgressBar*>(QStringLiteral("coreDownloadProgress_%1").arg(xrayKey));
    QVERIFY(xrayLabel != nullptr);
    QVERIFY(xrayBar != nullptr);
    QVERIFY(xrayBar->isHidden());

    // While the release is being resolved no byte count exists yet, so the bar runs as a busy
    // indicator instead of pretending to know a percentage.
    dialog.beginCoreUpdate(CoreType::Xray);
    QVERIFY(!xrayBar->isHidden());
    QCOMPARE(xrayBar->minimum(), 0);
    QCOMPARE(xrayBar->maximum(), 0);
    QVERIFY(xrayLabel->isHidden());

    // First bytes with a known content length switch the bar to a real percentage.
    dialog.setCoreUpdateDownloadProgress(CoreType::Xray, 25, 100);
    QCOMPARE(xrayBar->minimum(), 0);
    QCOMPARE(xrayBar->maximum(), 100);
    QCOMPARE(xrayBar->value(), 25);

    // Progress keeps advancing as more bytes arrive.
    dialog.setCoreUpdateDownloadProgress(CoreType::Xray, 60, 100);
    QCOMPARE(xrayBar->value(), 60);

    // An unknown total falls back to the busy indicator rather than a bogus percent.
    dialog.setCoreUpdateDownloadProgress(CoreType::Xray, 60, 0);
    QCOMPARE(xrayBar->maximum(), 0);

    // Finishing hides the bar, resets it, and brings the version line back.
    dialog.finishCoreUpdate(CoreType::Xray, true);
    QVERIFY(xrayBar->isHidden());
    QCOMPARE(xrayBar->value(), 0);
    QCOMPARE(xrayBar->maximum(), 100);
    QVERIFY(!xrayLabel->isHidden());
}

void SettingsDialogTests::coreUpdateCancelRequestsAndDisablesButton()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    const int xrayKey = static_cast<int>(CoreType::Xray);
    auto* cancelButton = dialog.findChild<QPushButton*>(QStringLiteral("coreCancelButton_%1").arg(xrayKey));
    QVERIFY(cancelButton != nullptr);
    // The cancel affordance is only meaningful mid-update.
    QVERIFY(cancelButton->isHidden());

    QSignalSpy cancelSpy(&dialog, SIGNAL(coreUpdateCancelRequested(int)));
    QVERIFY(cancelSpy.isValid());

    dialog.beginCoreUpdate(CoreType::Xray);
    QVERIFY(!cancelButton->isHidden());
    QVERIFY(cancelButton->isEnabled());

    cancelButton->click();
    QCOMPARE(cancelSpy.count(), 1);
    QCOMPARE(cancelSpy.at(0).at(0).toInt(), xrayKey);

    // Pressing it again would be a no-op, so the UI stops offering it while the
    // worker is still winding down.
    dialog.markCoreUpdateCancelRequested(CoreType::Xray);
    QVERIFY(!cancelButton->isEnabled());

    dialog.finishCoreUpdate(CoreType::Xray, true);
    QVERIFY(cancelButton->isHidden());
}

void SettingsDialogTests::failedCoreUpdateOffersRetryWithReason()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    const int xrayKey = static_cast<int>(CoreType::Xray);
    auto* xrayButton = dialog.findChild<QPushButton*>(
        QStringLiteral("coreDownloadButton_%1").arg(xrayKey));
    QVERIFY(xrayButton != nullptr);

    dialog.beginCoreUpdate(CoreType::Xray);
    dialog.finishCoreUpdate(CoreType::Xray, false, QStringLiteral("HTTP 404"));

    // The button becomes a retry, and its tooltip carries the reason so the user
    // does not have to open the log to find out what went wrong.
    QVERIFY(!xrayButton->isHidden());
    QVERIFY(xrayButton->isEnabled());
    QCOMPARE(xrayButton->text(), QStringLiteral("Retry"));
    QVERIFY(xrayButton->toolTip().contains(QStringLiteral("HTTP 404")));

    // Starting again clears the stale reason.
    dialog.beginCoreUpdate(CoreType::Xray);
    QCOMPARE(xrayButton->text(), QStringLiteral("Install"));
    QVERIFY(xrayButton->toolTip().isEmpty());
}

void SettingsDialogTests::coreUpdateProgressBarTooltipReportsBytes()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    const int xrayKey = static_cast<int>(CoreType::Xray);
    auto* xrayBar = dialog.findChild<QProgressBar*>(QStringLiteral("coreDownloadProgress_%1").arg(xrayKey));
    QVERIFY(xrayBar != nullptr);

    dialog.beginCoreUpdate(CoreType::Xray);
    dialog.setCoreUpdateDownloadProgress(CoreType::Xray, 512 * 1024, 1024 * 1024);

    // The bar itself only has room for the percentage, so the byte counts live in
    // the tooltip -- the only place the download size is visible.
    QVERIFY(xrayBar->toolTip().contains(QStringLiteral("512.0 KB")));
    QVERIFY(xrayBar->toolTip().contains(QStringLiteral("1.0 MB")));
    QVERIFY(xrayBar->toolTip().contains(QStringLiteral("50%")));
}

void SettingsDialogTests::successfulCoreUpdateFinishRestoresIdleStatus()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.setCoreVersion(CoreType::Xray, QString());

    auto* xrayButton = dialog.findChild<QPushButton*>(
        QStringLiteral("coreDownloadButton_%1").arg(static_cast<int>(CoreType::Xray)));
    auto* xrayLabel = dialog.findChild<QLabel*>(
        QStringLiteral("coreVersionLabel_%1").arg(static_cast<int>(CoreType::Xray)));
    auto* xrayStatusLabel = dialog.findChild<QLabel*>(
        QStringLiteral("coreStatusLabel_%1").arg(static_cast<int>(CoreType::Xray)));
    QVERIFY(xrayButton != nullptr);
    QVERIFY(xrayLabel != nullptr);
    QVERIFY(xrayStatusLabel != nullptr);

    dialog.beginCoreUpdate(CoreType::Xray);
    dialog.finishCoreUpdate(CoreType::Xray, true, QStringLiteral("Xray update was canceled."));

    QVERIFY(!xrayButton->isHidden());
    QVERIFY(xrayButton->isEnabled());
    QCOMPARE(xrayLabel->text(), QStringLiteral("Not found"));
    QVERIFY(xrayStatusLabel->isHidden());
    QVERIFY(xrayStatusLabel->text().isEmpty());
}

void SettingsDialogTests::installedCoreVersionShowsUpdateAction()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.setExistingCoreTypes({CoreType::SingBox});
    dialog.setCoreVersion(CoreType::SingBox, QStringLiteral("v1.11.0"));

    auto* singBoxButton = dialog.findChild<QPushButton*>(
        QStringLiteral("coreDownloadButton_%1").arg(static_cast<int>(CoreType::SingBox)));
    auto* singBoxLabel = dialog.findChild<QLabel*>(
        QStringLiteral("coreVersionLabel_%1").arg(static_cast<int>(CoreType::SingBox)));

    QVERIFY(singBoxButton != nullptr);
    QVERIFY(singBoxLabel != nullptr);
    QCOMPARE(singBoxLabel->text(), QStringLiteral("v1.11.0"));
    QCOMPARE(singBoxButton->text(), QStringLiteral("Update"));
}

void SettingsDialogTests::selectTabOpensRoutingPage()
{
    SettingsDialog dialog;
    dialog.selectTab(2);
    dialog.setConfig(Config());

    auto* tabBar = dialog.findChild<QTabBar*>(QStringLiteral("settingsTabBar"));
    auto* stackLayout = dialog.findChild<QStackedLayout*>(QStringLiteral("settingsStackLayout"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(stackLayout != nullptr);

    QCOMPARE(tabBar->currentIndex(), 2);
    QCOMPARE(tabBar->tabText(2), QStringLiteral("Routing"));
    QCOMPARE(stackLayout->currentIndex(), 2);
}

void SettingsDialogTests::sniffingEnabledCheckboxRoundTripsConfig()
{
    Config config;
    config.sniffingEnabled = false;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* sniffingCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsSniffingEnabledCheck"));
    QVERIFY(sniffingCheck != nullptr);
    QVERIFY(!sniffingCheck->isChecked());

    sniffingCheck->setChecked(true);

    const Config updated = dialog.config();
    QVERIFY(updated.sniffingEnabled);
}

void SettingsDialogTests::sniffingToggleControlsRouteOnlyCheckbox()
{
    Config config;
    config.sniffingEnabled = false;
    config.routeOnly = true;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* sniffingCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsSniffingEnabledCheck"));
    auto* routeOnlyCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsRouteOnlyCheck"));
    QVERIFY(sniffingCheck != nullptr);
    QVERIFY(routeOnlyCheck != nullptr);

    QVERIFY(!sniffingCheck->isChecked());
    QVERIFY(!routeOnlyCheck->isEnabled());

    sniffingCheck->setChecked(true);
    QVERIFY(routeOnlyCheck->isEnabled());
}

void SettingsDialogTests::routeOnlyCheckboxRoundTripsConfig()
{
    Config config;
    config.routeOnly = true;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* routeOnlyCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsRouteOnlyCheck"));
    QVERIFY(routeOnlyCheck != nullptr);
    QVERIFY(routeOnlyCheck->isChecked());

    routeOnlyCheck->setChecked(false);

    const Config updated = dialog.config();
    QVERIFY(!updated.routeOnly);
}

void SettingsDialogTests::enableFragmentCheckboxRoundTripsConfig()
{
    Config config;
    config.dns().enableFragment = true;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* enableFragmentCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsEnableFragmentCheck"));
    QVERIFY(enableFragmentCheck != nullptr);
    QVERIFY(enableFragmentCheck->isChecked());

    enableFragmentCheck->setChecked(false);

    const Config updated = dialog.config();
    QVERIFY(!updated.dns().enableFragment);
}

void SettingsDialogTests::enableCacheFile4SboxCheckboxRoundTripsConfig()
{
    Config config;
    config.dns().enableCacheFile4Sbox = false;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* enableCacheFileCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsEnableCacheFile4SboxCheck"));
    QVERIFY(enableCacheFileCheck != nullptr);
    QVERIFY(!enableCacheFileCheck->isChecked());

    enableCacheFileCheck->setChecked(true);

    const Config updated = dialog.config();
    QVERIFY(updated.dns().enableCacheFile4Sbox);
}

void SettingsDialogTests::defaultAllowInsecureCheckboxRoundTripsConfig()
{
    Config config;
    config.dns().defaultAllowInsecure = true;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* defaultAllowInsecureCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsDefaultAllowInsecureCheck"));
    QVERIFY(defaultAllowInsecureCheck != nullptr);
    QVERIFY(defaultAllowInsecureCheck->isChecked());

    defaultAllowInsecureCheck->setChecked(false);

    const Config updated = dialog.config();
    QVERIFY(!updated.dns().defaultAllowInsecure);
}

void SettingsDialogTests::defaultAllowInsecureTooltipExplainsNodeOverridesAndUsesTranslation()
{
    class TooltipTranslator : public QTranslator {
    public:
        bool isEmpty() const override { return false; }
        QString translate(const char* context, const char* sourceText, const char*, int) const override
        {
            return qstrcmp(context, "GeneralSettingsPageWidget") == 0
                ? QStringLiteral("[zh]%1").arg(QString::fromUtf8(sourceText)) : QString();
        }
    } translator;
    QCoreApplication::installTranslator(&translator);
    SettingsDialog dialog;
    const auto* check = dialog.findChild<QCheckBox*>(QStringLiteral("settingsDefaultAllowInsecureCheck"));
    QVERIFY(check != nullptr);
    QVERIFY(check->toolTip().startsWith(QStringLiteral("[zh]")));
    QVERIFY(check->toolTip().contains(QStringLiteral("node")));
    QVERIFY(check->toolTip().contains(QStringLiteral("Xray")));
    QCoreApplication::removeTranslator(&translator);
}

void SettingsDialogTests::defaultUserAgentComboRoundTripsConfig()
{
    Config config;
    config.dns().defaultUserAgent = QStringLiteral("Mozilla/5.0");

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* defaultUserAgentCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsDefaultUserAgentCombo"));
    QVERIFY(defaultUserAgentCombo != nullptr);
    QCOMPARE(defaultUserAgentCombo->currentText(), QStringLiteral("Mozilla/5.0"));

    defaultUserAgentCombo->setCurrentText(QStringLiteral("curl/8.0"));

    const Config updated = dialog.config();
    QCOMPARE(updated.dns().defaultUserAgent, QStringLiteral("curl/8.0"));
}

void SettingsDialogTests::defaultFingerprintComboRoundTripsConfig()
{
    Config config;
    config.dns().defaultFingerprint = QStringLiteral("firefox");

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* defaultFingerprintCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsDefaultFingerprintCombo"));
    QVERIFY(defaultFingerprintCombo != nullptr);
    QCOMPARE(defaultFingerprintCombo->currentText(), QStringLiteral("firefox"));

    defaultFingerprintCombo->setCurrentText(QStringLiteral("edge"));

    const Config updated = dialog.config();
    QCOMPARE(updated.dns().defaultFingerprint, QStringLiteral("edge"));
}

// The endpoint the availability checks probe has existed in the config since it was added, but
// there was no field to set it -- so a user whose network blocks the built-in hosts had no way to
// point the check somewhere it works.
void SettingsDialogTests::speedPingTestUrlRoundTripsConfig()
{
    Config config;
    config.defaults().speedPingTestUrl = QStringLiteral("https://example.com/generate_204");

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* speedPingTestUrlEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsSpeedPingTestUrlEdit"));
    QVERIFY(speedPingTestUrlEdit != nullptr);
    QCOMPARE(speedPingTestUrlEdit->text(), QStringLiteral("https://example.com/generate_204"));

    // Trimmed on the way back in: a stray space in a URL is a silent failure at probe time.
    speedPingTestUrlEdit->setText(QStringLiteral("  https://mirror.example/probe  "));

    const Config updated = dialog.config();
    QCOMPARE(updated.defaults().speedPingTestUrl, QStringLiteral("https://mirror.example/probe"));
}

// The advanced escape hatch past the startup outbound gate. Off by default; the point of the test is
// that the checkbox is wired to the config field the session actually reads.
void SettingsDialogTests::skipOutboundCheckRoundTripsConfig()
{
    Config config;
    QVERIFY(!config.skipOutboundCheck);

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* skipOutboundCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsSkipOutboundCheck"));
    QVERIFY(skipOutboundCheck != nullptr);
    QVERIFY(!skipOutboundCheck->isChecked());

    skipOutboundCheck->setChecked(true);
    QVERIFY(dialog.config().skipOutboundCheck);

    skipOutboundCheck->setChecked(false);
    QVERIFY(!dialog.config().skipOutboundCheck);
}

void SettingsDialogTests::autoBackupCheckboxAndButtonRoundTripConfig()
{
    Config config;
    QVERIFY(config.ui().autoBackupConfig);

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.setBackupInfo(QStringLiteral("/tmp/backups"), QDateTime());

    auto* autoBackupCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsAutoBackupCheck"));
    QVERIFY(autoBackupCheck != nullptr);
    QVERIFY(autoBackupCheck->isChecked());

    auto* backupNowButton = dialog.findChild<QPushButton*>(QStringLiteral("settingsBackupNowButton"));
    QVERIFY(backupNowButton != nullptr);
    QSignalSpy backupSpy(&dialog, &SettingsDialog::backupNowRequested);
    backupNowButton->click();
    QCOMPARE(backupSpy.count(), 1);

    auto* backupInfoLabel = dialog.findChild<QLabel*>(QStringLiteral("settingsBackupInfoLabel"));
    QVERIFY(backupInfoLabel != nullptr);
    QVERIFY(backupInfoLabel->text().contains(QStringLiteral("/tmp/backups")));

    // The keep-count defaults to 10, is editable while backup is on, and
    // round-trips through the dialog config.
    auto* autoBackupCountSpin = dialog.findChild<QSpinBox*>(
        QStringLiteral("settingsAutoBackupCountSpin"));
    QVERIFY(autoBackupCountSpin != nullptr);
    QCOMPARE(autoBackupCountSpin->value(), 10);
    QCOMPARE(autoBackupCountSpin->minimum(), kMinAutoBackupCount);
    QCOMPARE(autoBackupCountSpin->maximum(), kMaxAutoBackupCount);
    QVERIFY(autoBackupCountSpin->isEnabled());
    autoBackupCountSpin->setValue(3);
    QCOMPARE(dialog.config().ui().autoBackupCount, 3);

    // The bottom-bar restore entry: requested flag set, dialog accepted.
    // (Edits above make it dirty, so reset to a clean config first -- no
    // discard prompt.)
    dialog.setConfig(config);
    auto* restoreBackupButton = dialog.findChild<QPushButton*>(
        QStringLiteral("settingsRestoreBackupButton"));
    QVERIFY(restoreBackupButton != nullptr);
    restoreBackupButton->click();
    QVERIFY(dialog.wasRestoreBackupRequested());
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));

    autoBackupCheck->setChecked(false);
    QVERIFY(!dialog.config().ui().autoBackupConfig);
    QVERIFY(!autoBackupCountSpin->isEnabled());
    autoBackupCheck->setChecked(true);
    QVERIFY(autoBackupCountSpin->isEnabled());
}

void SettingsDialogTests::themeComboRoundTripsConfig()
{
    Config config;
    config.ui().themeName = AppTheme::darkThemeName();

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* themeCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsThemeCombo"));
    QVERIFY(themeCombo != nullptr);
    QCOMPARE(themeCombo->currentData().toString(), AppTheme::darkThemeName());
    // "Follow system" leads the list so it is the visible default, with the two
    // explicit palettes after it. The stored preference round-trips through data,
    // not the index, so the order is a presentation choice.
    QCOMPARE(themeCombo->findData(AppTheme::systemThemeName()), 0);
    QCOMPARE(themeCombo->findData(AppTheme::lightThemeName()), 1);
    QCOMPARE(themeCombo->findData(AppTheme::darkThemeName()), 2);

    themeCombo->setCurrentIndex(themeCombo->findData(AppTheme::lightThemeName()));

    const Config updated = dialog.config();
    QCOMPARE(updated.ui().themeName, AppTheme::lightThemeName());
}

void SettingsDialogTests::themeComboStoresFollowSystemPreference()
{
    SettingsDialog dialog;

    auto* themeCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsThemeCombo"));
    QVERIFY(themeCombo != nullptr);

    themeCombo->setCurrentIndex(themeCombo->findData(AppTheme::systemThemeName()));
    // "System" survives the round-trip: it is a preference, not a palette, so it
    // must not be folded to Light the way an unrecognised value would be.
    QCOMPARE(dialog.config().ui().themeName, AppTheme::systemThemeName());

    Config config;
    config.ui().themeName = AppTheme::systemThemeName();
    dialog.setConfig(config);
    QCOMPARE(themeCombo->currentData().toString(), AppTheme::systemThemeName());
}

void SettingsDialogTests::tunSettingsRoundTripsConfig()
{
    Config config;
    config.tun().tunModeItem.enableTun = true;
    config.tun().tunModeItem.autoRoute = true;
    config.tun().tunModeItem.strictRoute = false;
    config.tun().tunModeItem.mtu = 1400;
    config.tun().tunModeItem.stack = QStringLiteral("gvisor");
    config.tun().tunModeItem.enableIPv6Address = true;
    config.tun().tunModeItem.icmpRouting = QStringLiteral("tcp");
    config.tun().tunModeItem.udpRouting = QStringLiteral("direct");

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* enableCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunEnableCheck"));
    auto* autoRouteCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunAutoRouteCheck"));
    auto* strictRouteCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunStrictRouteCheck"));
    auto* mtuSpin = dialog.findChild<QSpinBox*>(QStringLiteral("settingsTunMtuSpin"));
    auto* stackCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsTunStackCombo"));
    auto* ipv6Check = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunEnableIPv6AddressCheck"));
    auto* icmpCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsTunIcmpRoutingCombo"));
    auto* udpCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsTunUdpRoutingCombo"));
    auto* udpHint = dialog.findChild<QLabel*>(QStringLiteral("settingsTunUdpRoutingHint"));
    QVERIFY(enableCheck != nullptr);
    QVERIFY(autoRouteCheck != nullptr);
    QVERIFY(strictRouteCheck != nullptr);
    QVERIFY(mtuSpin != nullptr);
    QVERIFY(stackCombo != nullptr);
    QVERIFY(ipv6Check != nullptr);
    QVERIFY(icmpCombo != nullptr);
    QVERIFY(udpCombo != nullptr);
    QVERIFY(udpHint != nullptr);
    QVERIFY(enableCheck->isChecked());
    QVERIFY(autoRouteCheck->isEnabled());
    QCOMPARE(mtuSpin->value(), 1400);
    QCOMPARE(stackCombo->currentText(), QStringLiteral("gvisor"));

    // "direct" is the policy that hands the real public address to WebRTC and QUIC, so the row
    // has to say out loud what it means -- a user who never hears about the leak cannot weigh it.
    QCOMPARE(udpCombo->currentText(), QStringLiteral("Send directly (direct)"));
    QVERIFY(!udpHint->text().isEmpty());
    QVERIFY(udpHint->text().contains(QStringLiteral("WebRTC")));

    mtuSpin->setValue(1500);
    stackCombo->setCurrentText(QStringLiteral("mixed"));
    icmpCombo->setCurrentText(QStringLiteral("udp"));
    udpCombo->setCurrentText(QStringLiteral("rule"));
    QVERIFY(!udpHint->text().isEmpty());
    QVERIFY(!udpHint->text().contains(QStringLiteral("WebRTC")));
    strictRouteCheck->setChecked(true);
    ipv6Check->setChecked(false);

    const Config updated = dialog.config();
    QVERIFY(updated.tun().tunModeItem.enableTun);
    QVERIFY(updated.tun().tunModeItem.autoRoute);
    QVERIFY(updated.tun().tunModeItem.strictRoute);
    QCOMPARE(updated.tun().tunModeItem.mtu, 1500);
    QCOMPARE(updated.tun().tunModeItem.stack, QStringLiteral("mixed"));
    QVERIFY(!updated.tun().tunModeItem.enableIPv6Address);
    QCOMPARE(updated.tun().tunModeItem.icmpRouting, QStringLiteral("udp"));
    QCOMPARE(updated.tun().tunModeItem.udpRouting, QStringLiteral("rule"));
}

void SettingsDialogTests::tunToggleControlsDependentFields()
{
    Config config;
    config.tun().tunModeItem.enableTun = false;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* enableCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunEnableCheck"));
    auto* autoRouteCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunAutoRouteCheck"));
    auto* mtuSpin = dialog.findChild<QSpinBox*>(QStringLiteral("settingsTunMtuSpin"));
    QVERIFY(enableCheck != nullptr);
    QVERIFY(autoRouteCheck != nullptr);
    QVERIFY(mtuSpin != nullptr);

    QVERIFY(!autoRouteCheck->isEnabled());
    QVERIFY(!mtuSpin->isEnabled());

    enableCheck->setChecked(true);
    QVERIFY(autoRouteCheck->isEnabled());
    QVERIFY(mtuSpin->isEnabled());
}

void SettingsDialogTests::tunRouteExcludeAddressRoundTripsAndFollowsAutoRoute()
{
    Config config;
    config.tun().tunModeItem.enableTun = true;
    config.tun().tunModeItem.autoRoute = true;
    config.tun().tunModeItem.routeExcludeAddress = QStringList{QStringLiteral("192.168.0.0/16")};

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* autoRouteCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunAutoRouteCheck"));
    auto* excludeEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("settingsTunRouteExcludeEdit"));
    auto* warningLabel = dialog.findChild<QLabel*>(QStringLiteral("settingsTunRouteExcludeWarningLabel"));
    QVERIFY(autoRouteCheck != nullptr);
    QVERIFY(excludeEdit != nullptr);
    QVERIFY(warningLabel != nullptr);

    QCOMPARE(excludeEdit->toPlainText(), QStringLiteral("192.168.0.0/16"));
    QVERIFY(excludeEdit->isEnabled());
    QVERIFY(warningLabel->isHidden());
    // The private ranges are a hint, not a value: an empty list stays empty.
    QVERIFY(excludeEdit->placeholderText().contains(QStringLiteral("10.0.0.0/8")));

    excludeEdit->setPlainText(QStringLiteral("192.168.1.0/24\nnot-a-cidr\n fd00::/8 \n"));
    QVERIFY(!warningLabel->isHidden());
    QVERIFY(warningLabel->text().contains(QStringLiteral("not-a-cidr")));

    const Config updated = dialog.config();
    QCOMPARE(updated.tun().tunModeItem.routeExcludeAddress,
             (QStringList{QStringLiteral("192.168.1.0/24"), QStringLiteral("fd00::/8")}));

    autoRouteCheck->setChecked(false);
    QVERIFY(!excludeEdit->isEnabled());
    autoRouteCheck->setChecked(true);
    QVERIFY(excludeEdit->isEnabled());
}

void SettingsDialogTests::tunToggleControlsCoreLegacyProtect()
{
    Config config;
    config.tun().tunModeItem.enableTun = false;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* enableCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunEnableCheck"));
    auto* legacyProtectCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsTunEnableLegacyProtectCheck"));
    QVERIFY(enableCheck != nullptr);
    QVERIFY(legacyProtectCheck != nullptr);
    QVERIFY(!legacyProtectCheck->isEnabled());

    enableCheck->setChecked(true);
    QVERIFY(legacyProtectCheck->isEnabled());
}

void SettingsDialogTests::mux4SboxProtocolComboRoundTripsConfig()
{
    Config config;
    config.mux4SboxProtocol = QStringLiteral("yamux");

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* muxProtocolCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsMux4SboxProtocolCombo"));
    QVERIFY(muxProtocolCombo != nullptr);
    QCOMPARE(muxProtocolCombo->currentText(), QStringLiteral("yamux"));

    muxProtocolCombo->setCurrentText(QStringLiteral("smux"));

    const Config updated = dialog.config();
    QCOMPARE(updated.mux4SboxProtocol, QStringLiteral("smux"));
}

void SettingsDialogTests::updateTabDoesNotExposeRemovedTls13Option()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    const QList<QCheckBox*> checkboxes = dialog.findChildren<QCheckBox*>();
    for (QCheckBox* checkbox : checkboxes) {
        QVERIFY(checkbox->text() != QStringLiteral("Enable TLS 1.3 for downloads"));
    }
}


void SettingsDialogTests::preferredCoreShowsAutomaticForDefaultMatrix()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    auto* preferredCombo = dialog.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    QVERIFY(preferredCombo != nullptr);
    QCOMPARE(preferredCombo->currentText(), QStringLiteral("Automatic"));
    // The per-protocol matrix and Set All buttons are gone.
    QVERIFY(dialog.findChild<QComboBox*>(QStringLiteral("coreTypeCombo_1")) == nullptr);
    QVERIFY(dialog.findChild<QPushButton*>(
        QStringLiteral("coreSetAllButton_%1").arg(static_cast<int>(CoreType::SingBox))) == nullptr);
}


void SettingsDialogTests::preferredCoreShowsUnifiedCoreForEquivalentMatrix()
{
    // A matrix that already equals "Xray everywhere it can run, default
    // elsewhere" reads back as the Xray choice. Build it through the
    // dialog itself: pick Xray, save, reopen.
    SettingsDialog dialog;
    dialog.setConfig(Config());
    auto* preferredCombo = dialog.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    QVERIFY(preferredCombo != nullptr);
    preferredCombo->setCurrentText(QStringLiteral("Xray"));
    const Config unified = dialog.config();

    SettingsDialog reopened;
    reopened.setConfig(unified);
    auto* reopenedCombo = reopened.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    QVERIFY(reopenedCombo != nullptr);
    QCOMPARE(reopenedCombo->currentText(), QStringLiteral("Xray"));
    // Untouched on reopen: the matrix round-trips byte-for-byte.
    QVERIFY(reopened.config().policy().coreTypeItems == unified.policy().coreTypeItems);
}


void SettingsDialogTests::preferredCoreMixedMatrixShowsAutomaticAndSurvivesSave()
{
    Config config;
    config.policy().coreTypeItems = {
        CoreTypeItem{static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)},
        CoreTypeItem{static_cast<int>(ConfigType::VLESS), static_cast<int>(CoreType::Mihomo)},
        CoreTypeItem{static_cast<int>(ConfigType::Trojan), static_cast<int>(CoreType::SingBox)}};

    SettingsDialog dialog;
    dialog.setConfig(config);
    auto* preferredCombo = dialog.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    QVERIFY(preferredCombo != nullptr);
    QCOMPARE(preferredCombo->currentText(), QStringLiteral("Automatic"));

    // Saving without touching the dropdown must not rewrite the matrix.
    const Config updated = dialog.config();
    QVERIFY(updated.policy().coreTypeItems == config.policy().coreTypeItems);
}

void SettingsDialogTests::preferredCoreChangeWritesUnifiedMatrix()
{
    Config config;
    config.policy().coreTypeItems = {
        CoreTypeItem{static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)}};

    SettingsDialog dialog;
    dialog.setConfig(config);
    auto* preferredCombo = dialog.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    QVERIFY(preferredCombo != nullptr);
    preferredCombo->setCurrentText(QStringLiteral("Mihomo"));

    const Config updated = dialog.config();
    const auto coreFor = [&updated](ConfigType configType) {
        for (const CoreTypeItem& item : updated.policy().coreTypeItems) {
            if (item.configType == static_cast<int>(configType)) {
                return item.coreType;
            }
        }
        return -1;
    };
    QCOMPARE(coreFor(ConfigType::VMess), static_cast<int>(CoreType::Mihomo));
    QCOMPARE(coreFor(ConfigType::VLESS), static_cast<int>(CoreType::Mihomo));
    // AnyTLS is sing-box only: it keeps its default instead of Mihomo.
    QCOMPARE(coreFor(ConfigType::AnyTLS), static_cast<int>(CoreType::SingBox));
}

void SettingsDialogTests::settingsDialogOpenAndOkIsNoOpForLegacyConfig()
{
    // Hard compatibility gate: a legacy config full of non-default values
    // (mixed core matrix, every DNS/TUN/General long-tail field) must come
    // back from the dialog field-for-field identical, and the dialog must
    // not report unsaved changes.
    Config config;
    config.localPort = 0; // sentinel: built-in default
    config.allowLanConnection = true;
    config.sniffingEnabled = true;
    config.routeOnly = true;
    config.skipOutboundCheck = true;
    config.mux4SboxProtocol = QStringLiteral("yamux");
    config.ui().showMainOnStartup = false;
    config.ui().autoRunEnabled = true;
    config.ui().languageCode = QStringLiteral("zh_CN");
    config.ui().themeName = QStringLiteral("Dark");
    config.ui().terminalProxyEnabled = true;
    config.ui().showRealtimeTraffic = false;
    config.ui().logToFileEnabled = false;
    config.ui().autoBackupConfig = false;
    config.ui().autoBackupCount = 3;
    config.defaults().speedPingTestUrl = QStringLiteral("https://example.com/generate_204");
    config.dns().enableFragment = true;
    config.dns().enableCacheFile4Sbox = false;
    config.dns().defaultFingerprint = QStringLiteral("firefox");
    config.dns().defaultUserAgent = QStringLiteral("edge");
    config.dns().directDns = QStringLiteral("https://dns.example/dns-query");
    config.dns().remoteDns = QStringLiteral("tls://9.9.9.9");
    config.dns().bootstrapDns = QStringLiteral("1.1.1.1");
    config.dns().proxyServerDns = QStringLiteral("https://node-dns.example/dns-query");
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = true;
    config.dns().serveStale = true;
    config.dns().parallelQuery = true;
    config.dns().directExpectedIps = QStringLiteral("geoip:private");
    config.dns().useSystemHosts = true;
    config.dns().addCommonHosts = false;
    config.dns().blockBindingQuery = false;
    config.dns().domainStrategyForFreedom = QStringLiteral("UseIPv6");
    config.dns().domainStrategyForProxy = QStringLiteral("UseIPv4");
    config.dns().dnsHosts = QStringLiteral("example.com 1.2.3.4");
    config.dns().defaultAllowInsecure = true;
    config.tun().tunModeItem.enableTun = true;
    config.tun().tunModeItem.autoRoute = false;
    config.tun().tunModeItem.strictRoute = false;
    config.tun().tunModeItem.stack = QStringLiteral("gvisor");
    config.tun().tunModeItem.mtu = 1400;
    config.tun().tunModeItem.enableIPv6Address = true;
    config.tun().tunModeItem.icmpRouting = QStringLiteral("drop");
    config.tun().tunModeItem.udpRouting = QStringLiteral("direct");
    config.tun().tunModeItem.enableLegacyProtect = true;
    config.tun().tunModeItem.routeExcludeAddress = QStringList{
        QStringLiteral("192.168.0.0/16"), QStringLiteral("10.0.0.0/8")};
    config.policy().coreTypeItems = {
        CoreTypeItem{static_cast<int>(ConfigType::VMess), static_cast<int>(CoreType::Xray)},
        CoreTypeItem{static_cast<int>(ConfigType::VLESS), static_cast<int>(CoreType::Mihomo)}};

    SettingsDialog dialog;
    dialog.setConfig(config);
    QCOMPARE(dialog.windowTitle(), QStringLiteral("Settings"));

    const Config updated = dialog.config();
    QCOMPARE(updated.localPort, config.localPort);
    QCOMPARE(updated.allowLanConnection, config.allowLanConnection);
    QCOMPARE(updated.sniffingEnabled, config.sniffingEnabled);
    QCOMPARE(updated.routeOnly, config.routeOnly);
    QCOMPARE(updated.skipOutboundCheck, config.skipOutboundCheck);
    QCOMPARE(updated.mux4SboxProtocol, config.mux4SboxProtocol);
    QCOMPARE(updated.ui().showMainOnStartup, config.ui().showMainOnStartup);
    QCOMPARE(updated.ui().autoRunEnabled, config.ui().autoRunEnabled);
    QCOMPARE(updated.ui().languageCode, config.ui().languageCode);
    QCOMPARE(updated.ui().themeName, config.ui().themeName);
    QCOMPARE(updated.ui().terminalProxyEnabled, config.ui().terminalProxyEnabled);
    QCOMPARE(updated.ui().showRealtimeTraffic, config.ui().showRealtimeTraffic);
    QCOMPARE(updated.ui().logToFileEnabled, config.ui().logToFileEnabled);
    QCOMPARE(updated.ui().autoBackupConfig, config.ui().autoBackupConfig);
    QCOMPARE(updated.ui().autoBackupCount, config.ui().autoBackupCount);
    QCOMPARE(updated.defaults().speedPingTestUrl, config.defaults().speedPingTestUrl);
    QCOMPARE(updated.dns().enableFragment, config.dns().enableFragment);
    QCOMPARE(updated.dns().enableCacheFile4Sbox, config.dns().enableCacheFile4Sbox);
    QCOMPARE(updated.dns().defaultFingerprint, config.dns().defaultFingerprint);
    QCOMPARE(updated.dns().defaultUserAgent, config.dns().defaultUserAgent);
    QCOMPARE(updated.dns().directDns, config.dns().directDns);
    QCOMPARE(updated.dns().remoteDns, config.dns().remoteDns);
    QCOMPARE(updated.dns().bootstrapDns, config.dns().bootstrapDns);
    QCOMPARE(updated.dns().proxyServerDns, config.dns().proxyServerDns);
    QCOMPARE(updated.dns().fakeIp, config.dns().fakeIp);
    QCOMPARE(updated.dns().globalFakeIp, config.dns().globalFakeIp);
    QCOMPARE(updated.dns().serveStale, config.dns().serveStale);
    QCOMPARE(updated.dns().parallelQuery, config.dns().parallelQuery);
    QCOMPARE(updated.dns().directExpectedIps, config.dns().directExpectedIps);
    QCOMPARE(updated.dns().useSystemHosts, config.dns().useSystemHosts);
    QCOMPARE(updated.dns().addCommonHosts, config.dns().addCommonHosts);
    QCOMPARE(updated.dns().blockBindingQuery, config.dns().blockBindingQuery);
    QCOMPARE(updated.dns().domainStrategyForFreedom, config.dns().domainStrategyForFreedom);
    QCOMPARE(updated.dns().domainStrategyForProxy, config.dns().domainStrategyForProxy);
    QCOMPARE(updated.dns().dnsHosts, config.dns().dnsHosts);
    QCOMPARE(updated.dns().defaultAllowInsecure, config.dns().defaultAllowInsecure);
    QCOMPARE(updated.tun().tunModeItem.enableTun, config.tun().tunModeItem.enableTun);
    QCOMPARE(updated.tun().tunModeItem.autoRoute, config.tun().tunModeItem.autoRoute);
    QCOMPARE(updated.tun().tunModeItem.strictRoute, config.tun().tunModeItem.strictRoute);
    QCOMPARE(updated.tun().tunModeItem.stack, config.tun().tunModeItem.stack);
    QCOMPARE(updated.tun().tunModeItem.mtu, config.tun().tunModeItem.mtu);
    QCOMPARE(updated.tun().tunModeItem.enableIPv6Address, config.tun().tunModeItem.enableIPv6Address);
    QCOMPARE(updated.tun().tunModeItem.icmpRouting, config.tun().tunModeItem.icmpRouting);
    QCOMPARE(updated.tun().tunModeItem.udpRouting, config.tun().tunModeItem.udpRouting);
    QCOMPARE(updated.tun().tunModeItem.enableLegacyProtect, config.tun().tunModeItem.enableLegacyProtect);
    QCOMPARE(updated.tun().tunModeItem.routeExcludeAddress, config.tun().tunModeItem.routeExcludeAddress);
    QVERIFY(updated.policy().coreTypeItems == config.policy().coreTypeItems);

    // Changing one main-area field leaves every stored long-tail value alone.
    auto* localPortSpin = dialog.findChild<QSpinBox*>(
        QStringLiteral("settingsLocalPortSpin"));
    QVERIFY(localPortSpin != nullptr);
    localPortSpin->setValue(10809);
    const Config edited = dialog.config();
    QCOMPARE(edited.localPort, 10809);
    QCOMPARE(edited.dns().proxyServerDns, config.dns().proxyServerDns);
    QCOMPARE(edited.dns().domainStrategyForProxy, config.dns().domainStrategyForProxy);
    QCOMPARE(edited.tun().tunModeItem.stack, config.tun().tunModeItem.stack);
    QCOMPARE(edited.tun().tunModeItem.routeExcludeAddress,
        config.tun().tunModeItem.routeExcludeAddress);
    QVERIFY(edited.policy().coreTypeItems == config.policy().coreTypeItems);
}

void SettingsDialogTests::corePageUsesPlainContentWithoutGroupBoxes()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    auto* preferredCombo = dialog.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    QVERIFY(preferredCombo != nullptr);

    const QList<QGroupBox*> groups = dialog.findChildren<QGroupBox*>();
    for (QGroupBox* group : groups) {
        QVERIFY(group->title() != QStringLiteral("Per-Protocol Override"));
        QVERIFY(group->title() != QStringLiteral("Installed Cores"));
    }
}


void SettingsDialogTests::corePageShowsPreferredCoreAndDownloadTabs()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    auto* preferredCombo = dialog.findChild<QComboBox*>(
        QStringLiteral("settingsPreferredCoreCombo"));
    auto* coreTabs = dialog.findChild<QTabWidget*>(QStringLiteral("coreDetailTabs"));
    QVERIFY(preferredCombo != nullptr);
    QVERIFY(coreTabs != nullptr);
    QCOMPARE(preferredCombo->count(), 4);
    QCOMPARE(preferredCombo->itemText(0), QStringLiteral("Automatic"));
    QVERIFY(coreTabs->count() >= 3);
    // Long-tail core options start collapsed.
    auto* advancedToggle = dialog.findChild<QToolButton*>(
        QStringLiteral("settingsCoreAdvancedSectionToggle"));
    QVERIFY(advancedToggle != nullptr);
    QVERIFY(!advancedToggle->isChecked());
}

void SettingsDialogTests::routingRuleNetworkAndProcessRoundTripConfig()
{
    // A rule carrying network+process cannot be expressed in the lists; it
    // is preserved verbatim through the dialog.
    Config config;
    RoutingRule rule;
    rule.type = QStringLiteral("field");
    rule.enabled = true;
    rule.outboundTag = QStringLiteral("proxy");
    rule.network = QStringLiteral("tcp,udp");
    rule.process = QStringList{
        QStringLiteral("self/"),
        QStringLiteral("C:/Program Files/Test/test.exe")};
    config.collection().routingCustomRules = {rule};

    SettingsDialog dialog;
    dialog.setConfig(config);

    const Config updated = dialog.config();
    QCOMPARE(updated.collection().routingCustomRules.size(), 1);
    const RoutingRule updatedRule = updated.collection().routingCustomRules.constFirst();
    QCOMPARE(updatedRule.network, QStringLiteral("tcp,udp"));
    QCOMPARE(
        updatedRule.process,
        QStringList({QStringLiteral("self/"), QStringLiteral("C:/Program Files/Test/test.exe")}));
}

void SettingsDialogTests::routingCustomRuleProcessRoundTripsThroughListEditor()
{
    Config config;
    RoutingRule proxyProcessRule;
    proxyProcessRule.type = QStringLiteral("field");
    proxyProcessRule.enabled = true;
    proxyProcessRule.outboundTag = QStringLiteral("proxy");
    proxyProcessRule.process = QStringList{
        QStringLiteral("chrome.exe"),
        QStringLiteral("C:/Program Files/Test/test.exe")};
    config.collection().routingCustomRules = {proxyProcessRule};

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* proxyEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("routingCustomproxyEdit"));
    QVERIFY(proxyEdit != nullptr);
    QCOMPARE(
        proxyEdit->toPlainText().trimmed(),
        QStringLiteral("process:chrome.exe\nprocess:C:/Program Files/Test/test.exe"));

    // All three lists exist side by side.
    QVERIFY(dialog.findChild<QPlainTextEdit*>(QStringLiteral("routingCustomdirectEdit")) != nullptr);
    QVERIFY(dialog.findChild<QPlainTextEdit*>(QStringLiteral("routingCustomblockEdit")) != nullptr);

    proxyEdit->setPlainText(QStringLiteral("process:firefox.exe"));

    const Config updated = dialog.config();
    QCOMPARE(updated.collection().routingCustomRules.size(), 1);
    QCOMPARE(updated.collection().routingCustomRules.constFirst().outboundTag, QStringLiteral("proxy"));
    QCOMPARE(
        updated.collection().routingCustomRules.constFirst().process,
        QStringList{QStringLiteral("firefox.exe")});
}

void SettingsDialogTests::routingCustomRuleWithMultipleFieldKindsIsPreservedVerbatim()
{
    // The custom-rule editor is three plain lists. A rule that
    // combines kinds cannot be expressed there, and flattening it would turn its AND into an
    // OR -- `{domain: X, process: Y}` would come back as two rules, widening what is routed.
    // Such a rule must therefore survive the partition/collect round trip untouched.
    RoutingRule combined;
    combined.type = QStringLiteral("field");
    combined.enabled = true;
    combined.outboundTag = QStringLiteral("proxy");
    combined.domain = QStringList{QStringLiteral("domain:example.com")};
    combined.process = QStringList{QStringLiteral("chrome.exe")};

    const RoutingCustomRuleSupport::PartitionedRules partitioned =
        RoutingCustomRuleSupport::partitionEditableRules({combined});
    QVERIFY(partitioned.linesByAction.isEmpty());
    QCOMPARE(partitioned.preservedRules.size(), 1);

    const QList<RoutingRule> collected =
        RoutingCustomRuleSupport::collectRules(partitioned.preservedRules, partitioned.linesByAction);
    QCOMPARE(collected.size(), 1);
    QCOMPARE(collected.constFirst().domain, combined.domain);
    QCOMPARE(collected.constFirst().process, combined.process);

    // Dropping one of the two kinds makes it expressible again, so it goes through the
    // editor rather than being preserved -- this is what keeps the process column usable.
    RoutingRule processOnly = combined;
    processOnly.domain.clear();
    const RoutingCustomRuleSupport::PartitionedRules single =
        RoutingCustomRuleSupport::partitionEditableRules({processOnly});
    QCOMPARE(single.preservedRules.size(), 0);
    QCOMPARE(
        single.linesByAction.value(QStringLiteral("proxy")),
        QStringList{QStringLiteral("process:chrome.exe")});

    const QList<RoutingRule> singleCollected =
        RoutingCustomRuleSupport::collectRules(single.preservedRules, single.linesByAction);
    QCOMPARE(singleCollected.size(), 1);
    QCOMPARE(singleCollected.constFirst().process, QStringList{QStringLiteral("chrome.exe")});
}

void SettingsDialogTests::routingCustomRuleWithMultipleFieldKindsRoundTripsThroughDialog()
{
    // Same guarantee as above, but through the real dialog so the fix is proven to reach the
    // path a user actually takes (open Settings, press OK).
    Config config;
    RoutingRule combined;
    combined.type = QStringLiteral("field");
    combined.enabled = true;
    combined.outboundTag = QStringLiteral("proxy");
    combined.domain = QStringList{QStringLiteral("domain:example.com")};
    combined.process = QStringList{QStringLiteral("chrome.exe")};
    config.collection().routingCustomRules = {combined};

    SettingsDialog dialog;
    dialog.setConfig(config);

    const Config updated = dialog.config();
    QCOMPARE(updated.collection().routingCustomRules.size(), 1);
    const RoutingRule result = updated.collection().routingCustomRules.constFirst();
    QCOMPARE(result.domain, combined.domain);
    QCOMPARE(result.process, combined.process);
}

namespace {

// A rule reduced to the fields the round trip is expected to preserve, so the assertions can
// compare whole sequences rather than one field at a time -- order is the thing under test here,
// and a per-field comparison would pass just as happily against a reordered list.
QStringList ruleSignatures(const QList<RoutingRule>& rules)
{
    QStringList signatures;
    for (const RoutingRule& rule : rules) {
        signatures.append(QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8")
                              .arg(rule.type,
                                   rule.enabled ? QStringLiteral("enabled") : QStringLiteral("disabled"),
                                   rule.outboundTag,
                                   rule.protocol.join(QChar(',')),
                                   rule.port,
                                   rule.ip.join(QChar(',')),
                                   rule.domain.join(QChar(',')),
                                   rule.process.join(QChar(','))));
    }
    return signatures;
}

// One editable domain rule, one rule that combines two field kinds (so the lists cannot express it
// and has to preserve it), and one editable process rule -- all on the same action, so the only
// thing that can move is the preserved one.
QList<RoutingRule> mixedEditableAndPreservedRules()
{
    RoutingRule editableDomain;
    editableDomain.type = QStringLiteral("field");
    editableDomain.enabled = true;
    editableDomain.outboundTag = QStringLiteral("direct");
    editableDomain.domain = QStringList{QStringLiteral("domain:first.example.com")};

    RoutingRule preservedBoth;
    preservedBoth.type = QStringLiteral("field");
    preservedBoth.enabled = true;
    preservedBoth.outboundTag = QStringLiteral("direct");
    preservedBoth.domain = QStringList{QStringLiteral("domain:middle.example.com")};
    preservedBoth.process = QStringList{QStringLiteral("middle.exe")};

    RoutingRule editableProcess;
    editableProcess.type = QStringLiteral("field");
    editableProcess.enabled = true;
    editableProcess.outboundTag = QStringLiteral("direct");
    editableProcess.process = QStringList{QStringLiteral("last.exe")};

    return {editableDomain, preservedBoth, editableProcess};
}

} // namespace

void SettingsDialogTests::routingCustomRuleOrderSurvivesPartitionAndCollect()
{
    // The lists cannot express a rule that combines field kinds, so those are preserved verbatim
    // -- but they used to be re-emitted ahead of every editable rule. Route rules are matched in
    // order, so a preserved rule that sat between two editable ones started being evaluated
    // before the rule it used to follow.
    const QList<RoutingRule> input = mixedEditableAndPreservedRules();
    const RoutingCustomRuleSupport::PartitionedRules partitioned =
        RoutingCustomRuleSupport::partitionEditableRules(input);

    QCOMPARE(partitioned.preservedRules.size(), 1);
    QCOMPARE(partitioned.preservedRules.constFirst().originalIndex, 1);
    QCOMPARE(partitioned.linesByAction.value(QStringLiteral("direct")),
             QStringList({QStringLiteral("domain:first.example.com"),
                 QStringLiteral("process:last.exe")}));

    const QList<RoutingRule> collected =
        RoutingCustomRuleSupport::collectRules(partitioned.preservedRules, partitioned.linesByAction);
    QCOMPARE(ruleSignatures(collected), ruleSignatures(input));
}

void SettingsDialogTests::routingCustomRuleOrderSurvivesTheDialog()
{
    // Same guarantee as above, through the path a user actually takes (open Settings, press OK),
    // so the ordering fix is proven to reach the widget's own partition/collect pair.
    const QList<RoutingRule> input = mixedEditableAndPreservedRules();
    Config config;
    config.collection().routingCustomRules = input;

    SettingsDialog dialog;
    dialog.setConfig(config);

    const Config updated = dialog.config();
    QCOMPARE(ruleSignatures(updated.collection().routingCustomRules), ruleSignatures(input));
}

void SettingsDialogTests::routingCustomRuleListsRoundTripConfig()
{
    Config config;
    RoutingRule blockRule;
    blockRule.type = QStringLiteral("field");
    blockRule.enabled = true;
    blockRule.outboundTag = QStringLiteral("block");
    blockRule.domain = QStringList{QStringLiteral("geosite:category-ads-all")};
    RoutingRule directRule;
    directRule.type = QStringLiteral("field");
    directRule.enabled = true;
    directRule.outboundTag = QStringLiteral("direct");
    directRule.ip = QStringList{QStringLiteral("geoip:private"), QStringLiteral("10.0.0.0/8")};
    // Port/protocol rules have no list syntax: preserved, not edited.
    RoutingRule proxyRule;
    proxyRule.type = QStringLiteral("field");
    proxyRule.enabled = true;
    proxyRule.outboundTag = QStringLiteral("proxy");
    proxyRule.port = QStringLiteral("443");
    proxyRule.protocol = QStringList{QStringLiteral("tls")};
    config.collection().routingCustomRules = {blockRule, directRule, proxyRule};

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* blockEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("routingCustomblockEdit"));
    auto* directEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("routingCustomdirectEdit"));
    auto* proxyEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("routingCustomproxyEdit"));
    QVERIFY(blockEdit != nullptr);
    QVERIFY(directEdit != nullptr);
    QVERIFY(proxyEdit != nullptr);
    QCOMPARE(blockEdit->toPlainText().trimmed(), QStringLiteral("geosite:category-ads-all"));
    QCOMPARE(directEdit->toPlainText().trimmed(), QStringLiteral("geoip:private\n10.0.0.0/8"));
    QVERIFY(proxyEdit->toPlainText().trimmed().isEmpty());

    blockEdit->setPlainText(QStringLiteral("domain:ads.example.com"));
    directEdit->setPlainText(QStringLiteral("192.168.0.0/16\nintranet.local"));
    proxyEdit->setPlainText(QStringLiteral("example.com\nprocess:Telegram.exe"));

    const Config updated = dialog.config();
    const QList<RoutingRule>& rules = updated.collection().routingCustomRules;
    // Editable rules collect in action order; the preserved port/protocol
    // rule keeps its original slot (index 2).
    QCOMPARE(rules.size(), 6);
    QCOMPARE(rules.at(0).outboundTag, QStringLiteral("proxy"));
    QCOMPARE(rules.at(0).domain, QStringList{QStringLiteral("example.com")});
    QCOMPARE(rules.at(1).outboundTag, QStringLiteral("proxy"));
    QCOMPARE(rules.at(1).process, QStringList{QStringLiteral("Telegram.exe")});
    QCOMPARE(rules.at(2).outboundTag, QStringLiteral("proxy"));
    QCOMPARE(rules.at(2).protocol, QStringList{QStringLiteral("tls")});
    QCOMPARE(rules.at(2).port, QStringLiteral("443"));
    QCOMPARE(rules.at(3).outboundTag, QStringLiteral("direct"));
    QCOMPARE(rules.at(3).domain, QStringList{QStringLiteral("intranet.local")});
    QCOMPARE(rules.at(4).outboundTag, QStringLiteral("direct"));
    QCOMPARE(rules.at(4).ip, QStringList{QStringLiteral("192.168.0.0/16")});
    QCOMPARE(rules.at(5).outboundTag, QStringLiteral("block"));
    QCOMPARE(rules.at(5).domain, QStringList{QStringLiteral("domain:ads.example.com")});
}

void SettingsDialogTests::routingPageShowsThreeAlwaysListsAndNoBaseRoute()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    // No base-route cards and no rule tabs: the mode lives on the toolbar
    // capsule, the page is only the three lists.
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("routingBaseRouteTitle")) == nullptr);
    QVERIFY(dialog.findChild<QTabWidget*>(QStringLiteral("routingCustomRuleTabs")) == nullptr);
    auto* proxyTitle = dialog.findChild<QLabel*>(QStringLiteral("routingCustomproxyTitle"));
    auto* directTitle = dialog.findChild<QLabel*>(QStringLiteral("routingCustomdirectTitle"));
    auto* blockTitle = dialog.findChild<QLabel*>(QStringLiteral("routingCustomblockTitle"));
    QVERIFY(proxyTitle != nullptr);
    QVERIFY(directTitle != nullptr);
    QVERIFY(blockTitle != nullptr);
    QCOMPARE(proxyTitle->text(), QStringLiteral("Always Proxy"));
    QCOMPARE(directTitle->text(), QStringLiteral("Always Direct"));
    QCOMPARE(blockTitle->text(), QStringLiteral("Always Block"));
    auto* note = dialog.findChild<QLabel*>(QStringLiteral("routingCustomRulesNote"));
    QVERIFY(note != nullptr);
    QVERIFY(note->text().contains(QStringLiteral("geosite:/geoip:/process:")));
}

void SettingsDialogTests::settingsDialogUsesCompactUiFontBaseline()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    const qreal baseline = dialog.font().pointSizeF();
    // The compact baseline is the 9pt design anchor, scaled up only when
    // the system font is larger; Qt's 8.25pt Windows system font must not
    // shrink the whole UI below the design size.
    QCOMPARE(baseline, AppTheme::compactFontPointSizeF());
    QCOMPARE(baseline, qMax<qreal>(9.0, QApplication::font().pointSizeF()));

    auto* settingsTabBar = dialog.findChild<QTabBar*>(QStringLiteral("settingsTabBar"));
    auto* subTable = dialog.findChild<QTableWidget*>();
    auto* languageCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsLanguageCombo"));
    QVERIFY(settingsTabBar != nullptr);
    QVERIFY(subTable != nullptr);
    QVERIFY(languageCombo != nullptr);

    QVERIFY(settingsTabBar->font().pointSizeF() <= baseline);
    QVERIFY(subTable->font().pointSizeF() <= baseline);
    QVERIFY(languageCombo->font().pointSizeF() <= baseline);

    // Short-content fields are capped at their content width instead of
    // stretching across the form row.
    auto* localPortSpin = dialog.findChild<QSpinBox*>(QStringLiteral("settingsLocalPortSpin"));
    QVERIFY(localPortSpin != nullptr);
    QVERIFY(localPortSpin->maximumWidth() < 200);
    QVERIFY(languageCombo->maximumWidth() < 300);
}

void SettingsDialogTests::fakeIpToggleControlsGlobalFakeIpCheckbox()
{
    Config config;
    config.dns().fakeIp = false;
    config.dns().globalFakeIp = true;

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* fakeIpCheck = dialog.findChild<QCheckBox*>(QStringLiteral("dnsFakeIpCheck"));
    auto* globalFakeIpCheck = dialog.findChild<QCheckBox*>(QStringLiteral("dnsGlobalFakeIpCheck"));
    QVERIFY(fakeIpCheck != nullptr);
    QVERIFY(globalFakeIpCheck != nullptr);

    QVERIFY(!fakeIpCheck->isChecked());
    QVERIFY(!globalFakeIpCheck->isEnabled());

    fakeIpCheck->setChecked(true);
    QVERIFY(globalFakeIpCheck->isEnabled());

    fakeIpCheck->setChecked(false);
    QVERIFY(!globalFakeIpCheck->isEnabled());
}

void SettingsDialogTests::dnsPageRoundTripsFields()
{
    Config config;
    config.dns().remoteDns = QStringLiteral("https://one.example/dns-query");
    config.dns().directDns = QStringLiteral("https://two.example/dns-query");
    config.dns().bootstrapDns = QStringLiteral("1.1.1.1");
    config.dns().proxyServerDns = QStringLiteral("https://node-dns.example/dns-query");
    config.dns().domainStrategyForFreedom = QStringLiteral("UseIPv6");
    config.dns().domainStrategyForProxy = QStringLiteral("UseIPv4");
    config.dns().useSystemHosts = true;
    config.dns().addCommonHosts = true;
    config.dns().blockBindingQuery = true;
    config.dns().fakeIp = true;
    config.dns().globalFakeIp = true;
    config.dns().serveStale = true;
    config.dns().parallelQuery = true;
    config.dns().directExpectedIps = QStringLiteral("geoip:private");
    config.dns().dnsHosts = QStringLiteral("example.com 1.2.3.4");

    SettingsDialog dialog;
    dialog.setConfig(config);

    auto* remoteDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsRemoteDnsEdit"));
    auto* proxyServerDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsProxyServerDnsEdit"));
    auto* freedomCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsDomainStrategyForFreedomCombo"));
    auto* proxyCombo = dialog.findChild<QComboBox*>(QStringLiteral("settingsDomainStrategyForProxyCombo"));
    auto* directExpectedIpsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsDirectExpectedIpsEdit"));
    auto* dnsHostsEdit = dialog.findChild<QTextEdit*>(QStringLiteral("settingsDnsHostsEdit"));
    auto* useSystemHostsCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsUseSystemHostsCheck"));
    auto* addCommonHostsCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsAddCommonHostsCheck"));
    auto* blockBindingQueryCheck = dialog.findChild<QCheckBox*>(QStringLiteral("settingsBlockBindingQueryCheck"));
    auto* fakeIpCheck = dialog.findChild<QCheckBox*>(QStringLiteral("dnsFakeIpCheck"));
    auto* globalFakeIpCheck = dialog.findChild<QCheckBox*>(QStringLiteral("dnsGlobalFakeIpCheck"));
    QVERIFY(remoteDnsEdit != nullptr);
    QVERIFY(proxyServerDnsEdit != nullptr);
    QVERIFY(freedomCombo != nullptr);
    QVERIFY(proxyCombo != nullptr);

    // Xray's routing-only values must not be on offer: this combo's value is written into the
    // outbound strategy verbatim, where Xray does not accept them.
    QCOMPARE(freedomCombo->findText(QStringLiteral("IPIfNonMatch")), -1);
    QCOMPARE(freedomCombo->findText(QStringLiteral("IPOnDemand")), -1);
    QVERIFY(freedomCombo->findText(QStringLiteral("UseIPv4v6")) >= 0);
    QVERIFY(directExpectedIpsEdit != nullptr);
    QVERIFY(dnsHostsEdit != nullptr);
    QVERIFY(useSystemHostsCheck != nullptr);
    QVERIFY(addCommonHostsCheck != nullptr);
    QVERIFY(blockBindingQueryCheck != nullptr);
    QVERIFY(fakeIpCheck != nullptr);
    QVERIFY(globalFakeIpCheck != nullptr);

    QCOMPARE(remoteDnsEdit->text(), QStringLiteral("https://one.example/dns-query"));
    QCOMPARE(proxyServerDnsEdit->text(), QStringLiteral("https://node-dns.example/dns-query"));
    QCOMPARE(freedomCombo->currentText(), QStringLiteral("UseIPv6"));
    QCOMPARE(proxyCombo->currentText(), QStringLiteral("UseIPv4"));
    QVERIFY(useSystemHostsCheck->isChecked());
    QVERIFY(addCommonHostsCheck->isChecked());
    QVERIFY(blockBindingQueryCheck->isChecked());
    QVERIFY(fakeIpCheck->isChecked());
    QVERIFY(globalFakeIpCheck->isChecked());
    QCOMPARE(directExpectedIpsEdit->text(), QStringLiteral("geoip:private"));
    QCOMPARE(dnsHostsEdit->toPlainText(), QStringLiteral("example.com 1.2.3.4"));

    remoteDnsEdit->setText(QStringLiteral("https://changed.example/dns-query"));
    proxyServerDnsEdit->setText(QStringLiteral("https://changed-node.example/dns-query"));
    freedomCombo->setCurrentText(QStringLiteral("ForceIPv4"));
    proxyCombo->setCurrentText(QStringLiteral("ForceIPv6"));
    useSystemHostsCheck->setChecked(false);
    addCommonHostsCheck->setChecked(false);
    blockBindingQueryCheck->setChecked(false);
    directExpectedIpsEdit->setText(QStringLiteral("1.2.3.0/24"));
    dnsHostsEdit->setPlainText(QStringLiteral("full:full.example.com 5.6.7.8"));

    const Config updated = dialog.config();
    QCOMPARE(updated.dns().remoteDns, QStringLiteral("https://changed.example/dns-query"));
    QCOMPARE(updated.dns().proxyServerDns, QStringLiteral("https://changed-node.example/dns-query"));
    QCOMPARE(updated.dns().domainStrategyForFreedom, QStringLiteral("ForceIPv4"));
    QCOMPARE(updated.dns().domainStrategyForProxy, QStringLiteral("ForceIPv6"));
    QVERIFY(!updated.dns().useSystemHosts);
    QVERIFY(!updated.dns().addCommonHosts);
    QVERIFY(!updated.dns().blockBindingQuery);
    QCOMPARE(updated.dns().directExpectedIps, QStringLiteral("1.2.3.0/24"));
    QCOMPARE(updated.dns().dnsHosts, QStringLiteral("full:full.example.com 5.6.7.8"));
}

// A QFormLayout spends a row's surplus height on the rows it thinks are resizable, and the
// hosts editor used to be capped at 120px. That made every gap on this page 35-37px while
// General and TUN read 24-26px, and the leftover space never reached the bottom. The box now
// expands instead, so the rhythm matches and the hosts text gets the room. This measures the
// row pitch on both pages, because a comment cannot catch the next person who adds a
// maximumHeight back.
void SettingsDialogTests::dnsPageKeepsTheSameRowRhythmAsTheOtherFormPages()
{
    SettingsDialog dialog;
    dialog.selectTab(5);
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    // The hosts editor lives in the collapsed Advanced section now.
    auto* dnsAdvancedToggle = dialog.findChild<QToolButton*>(
        QStringLiteral("settingsDnsAdvancedSectionToggle"));
    QVERIFY(dnsAdvancedToggle != nullptr);
    QVERIFY(!dnsAdvancedToggle->isChecked());
    dnsAdvancedToggle->setChecked(true);
    QCoreApplication::processEvents();

    auto* hostsEdit = dialog.findChild<QTextEdit*>(QStringLiteral("settingsDnsHostsEdit"));
    QVERIFY(hostsEdit != nullptr);
    QVERIFY(hostsEdit->maximumHeight() == QWIDGETSIZE_MAX);
    QCOMPARE(hostsEdit->sizePolicy().verticalPolicy(), QSizePolicy::Expanding);

    // The filler absorbs the form's leftover height; pinned to zero it
    // absorbed nothing and every row stretched to fill the page.
    auto* filler = dialog.findChild<QWidget*>(QStringLiteral("settingsBottomFiller"));
    QVERIFY(filler != nullptr);
    QCOMPARE(filler->sizePolicy().verticalPolicy(), QSizePolicy::Expanding);
    QVERIFY(filler->maximumHeight() == QWIDGETSIZE_MAX);

    // The other form pages carry the same filler, or their rows stretch
    // whenever the dialog is taller than their content.
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("settingsGeneralBottomFiller")) != nullptr);
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("settingsTunBottomFiller")) != nullptr);

    auto* remoteDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsRemoteDnsEdit"));
    auto* directDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsDirectDnsEdit"));
    QVERIFY(remoteDnsEdit != nullptr);
    QVERIFY(directDnsEdit != nullptr);
    // The hosts editor sits inside the Advanced section; the page itself is
    // the remote-DNS field's parent, and mapTo needs a real ancestor.
    QWidget* dnsPage = remoteDnsEdit->parentWidget();
    QVERIFY(dnsPage != nullptr);
    // Direct sits above Remote in the simplified page, so the pitch is
    // the distance between the two rows, not a signed difference.
    const int dnsPitch = std::abs(directDnsEdit->mapTo(dnsPage, QPoint(0, 0)).y()
                       - remoteDnsEdit->mapTo(dnsPage, QPoint(0, 0)).y());

    SettingsDialog generalDialog;
    generalDialog.selectTab(0);
    generalDialog.setConfig(Config());
    generalDialog.show();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    auto* generalPortSpin = generalDialog.findChild<QSpinBox*>(QStringLiteral("settingsLocalPortSpin"));
    auto* generalLanguageCombo = generalDialog.findChild<QComboBox*>(QStringLiteral("settingsLanguageCombo"));
    QVERIFY(generalPortSpin != nullptr);
    QVERIFY(generalLanguageCombo != nullptr);
    QWidget* generalPage = generalPortSpin->parentWidget();
    const int generalPitch = generalLanguageCombo->mapTo(generalPage, QPoint(0, 0)).y()
                           - generalPortSpin->mapTo(generalPage, QPoint(0, 0)).y();

    // Subtracting the field height is kept as a diagnostic only (printed below): it turns
    // out not to equalise the two pages on macOS, where the 2px lives in the row height
    // rather than in the field itself.
    const int dnsGap = dnsPitch - remoteDnsEdit->height();
    const int generalGap = generalPitch - generalPortSpin->height();

    const auto* dnsForm = qobject_cast<const QFormLayout*>(dnsPage->layout());
    const auto* generalForm = qobject_cast<const QFormLayout*>(generalPage->layout());
    const QWidget* dnsLabel = dnsForm != nullptr ? dnsForm->labelForField(remoteDnsEdit) : nullptr;
    const QWidget* generalLabel = generalForm != nullptr ? generalForm->labelForField(generalPortSpin) : nullptr;
    qWarning("row rhythm: dns=%d general=%d (gap %d vs %d; label %d/%d field %d/%d spacing %d/%d)",
             dnsPitch,
             generalPitch,
             dnsGap,
             generalGap,
             dnsLabel != nullptr ? dnsLabel->height() : -1,
             generalLabel != nullptr ? generalLabel->height() : -1,
             remoteDnsEdit->height(),
             generalPortSpin->height(),
             dnsForm != nullptr ? dnsForm->verticalSpacing() : -1,
             generalForm != nullptr ? generalForm->verticalSpacing() : -1);
    // The pitch is a row height plus the layout's spacing, and a row is as tall as the
    // taller of its label and its field -- so two pages built from different field widgets
    // never measure pixel-equal on every platform. Windows reads dns=26 general=26, but
    // both macOS runners read dns=31 general=29: a stable 2px (label, field and spacing are
    // all printed above to pin where a future difference comes from). No platform-
    // independent pixel equality exists here; what this test guards is the hosts-box
    // regression, which inflated every gap on the DNS page by 9-11px, so 3 fails that by a
    // wide margin while accepting the platform's own row-height difference.
    QVERIFY2(std::abs(dnsPitch - generalPitch) <= 3,
             qPrintable(QStringLiteral("DNS row pitch %1 does not match General %2")
                            .arg(dnsPitch)
                            .arg(generalPitch)));

    // The filler, not the row gaps, holds whatever height the page has
    // beyond its content: it sits below the Advanced section and takes
    // the surplus the pitch assertion above proves the rows did not.
    QVERIFY(filler->mapTo(dnsPage, QPoint(0, 0)).y() > hostsEdit->mapTo(dnsPage, QPoint(0, 0)).y());
}


// The six single-core DNS options (sing-box: Proxy Server DNS / Block binding query /
// Global FakeIP; Xray: Serve stale / Parallel query / Direct Expected IPs) live in the
// DNS page's collapsed Advanced section, so the main area stays at three rows for a
// first-time user while stored values keep round-tripping.

void SettingsDialogTests::dnsPageOwnsTheSingleCoreDnsOptionsInAdvanced()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());

    auto* coreTabs = dialog.findChild<QTabWidget*>(QStringLiteral("coreDetailTabs"));
    QVERIFY(coreTabs != nullptr);
    auto* dnsAdvanced = dialog.findChild<QWidget*>(
        QStringLiteral("settingsDnsAdvancedSectionContent"));
    QVERIFY(dnsAdvanced != nullptr);

    // The six single-core DNS options moved back to the DNS page's
    // collapsed Advanced section; none of them sits on a core tab page.
    const QList<QWidget*> moved = {
        dialog.findChild<QLineEdit*>(QStringLiteral("settingsProxyServerDnsEdit")),
        dialog.findChild<QCheckBox*>(QStringLiteral("settingsBlockBindingQueryCheck")),
        dialog.findChild<QCheckBox*>(QStringLiteral("dnsGlobalFakeIpCheck")),
        dialog.findChild<QCheckBox*>(QStringLiteral("settingsServeStaleCheck")),
        dialog.findChild<QCheckBox*>(QStringLiteral("settingsParallelQueryCheck")),
        dialog.findChild<QLineEdit*>(QStringLiteral("settingsDirectExpectedIpsEdit"))};
    for (QWidget* widget : moved) {
        QVERIFY(widget != nullptr);
        QVERIFY(dnsAdvanced->isAncestorOf(widget));
        QVERIFY(!coreTabs->isAncestorOf(widget));
    }

    // FakeIP itself is a main-area row, outside the Advanced section.
    auto* fakeIp = dialog.findChild<QCheckBox*>(QStringLiteral("dnsFakeIpCheck"));
    QVERIFY(fakeIp != nullptr);
    QVERIFY(!dnsAdvanced->isAncestorOf(fakeIp));
}

void SettingsDialogTests::subscriptionTableUsesServerTableStyle()
{
    AppTheme::applyApplicationTheme(*qApp, AppTheme::lightThemeName());

    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);

    QVERIFY(subTable->property("serverTableStyle").toBool());
    QCOMPARE(
        subTable->palette().color(QPalette::AlternateBase),
        QColor(AppTheme::tableAlternateBaseColor(AppTheme::lightThemeName())));
    QVERIFY(!subTable->showGrid());
}

void SettingsDialogTests::subscriptionTableUsesDarkThemePalette()
{
    AppTheme::applyApplicationTheme(*qApp, AppTheme::darkThemeName());

    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);

    QCOMPARE(
        subTable->palette().color(QPalette::AlternateBase),
        QColor(AppTheme::tableAlternateBaseColor(AppTheme::darkThemeName())));

    AppTheme::applyApplicationTheme(*qApp, AppTheme::lightThemeName());
}

void SettingsDialogTests::serverTableDarkThemePaintsAlternateRowsDark()
{
    struct ThemeResetter {
        ~ThemeResetter()
        {
            AppTheme::applyApplicationTheme(*qApp, AppTheme::lightThemeName());
        }
    } resetter;

    AppTheme::applyApplicationTheme(*qApp, AppTheme::darkThemeName());

    QTableWidget table(2, 1);
    table.setObjectName(QStringLiteral("serverTableView"));
    table.setItem(0, 0, new QTableWidgetItem(QStringLiteral("First")));
    table.setItem(1, 0, new QTableWidgetItem(QStringLiteral("Second")));
    table.horizontalHeader()->hide();
    table.verticalHeader()->hide();
    table.setColumnWidth(0, 180);
    table.setRowHeight(0, 28);
    table.setRowHeight(1, 28);
    table.setFixedSize(180, 56);
    AppTheme::applyServerTableStyle(&table);

    table.show();
    QCoreApplication::processEvents();

    const QImage rendered = table.viewport()->grab().toImage();
    QVERIFY(!rendered.isNull());

    const QModelIndex alternateIndex = table.model()->index(1, 0);
    const QRect alternateRect = table.visualRect(alternateIndex);
    QVERIFY(alternateRect.isValid());

    const QPoint samplePoint(alternateRect.right() - 8, alternateRect.center().y());
    const QColor alternatePixel = rendered.pixelColor(samplePoint);
    const QColor expectedAlternate(AppTheme::tableAlternateBaseColor(AppTheme::darkThemeName()));
    QCOMPARE(alternatePixel, expectedAlternate);
}

void SettingsDialogTests::applicationThemeLoadsResourceStyleSheet()
{
    AppTheme::applyApplicationTheme(*qApp, AppTheme::darkThemeName());

    QVERIFY(qApp->styleSheet().contains(QStringLiteral("QMainWindow")));
    QVERIFY(qApp->styleSheet().contains(QStringLiteral("#20262d")));
    QVERIFY(!qApp->styleSheet().contains(QStringLiteral("@surface@")));

    AppTheme::applyApplicationTheme(*qApp, AppTheme::lightThemeName());
}

void SettingsDialogTests::subscriptionPageRoundTripsSelectedRowsAndItems()
{
    Config config;
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QStringLiteral("ua-a")},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("B"), QStringLiteral("https://b.example"), false, QStringLiteral("ua-b")}
    };

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    subTable->selectRow(1);

    const QList<int> rows = dialog.selectedSubRows();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.first(), 1);

    const Config updated = dialog.config();
    QCOMPARE(updated.collection().subscriptions.size(), 2);
    QCOMPARE(updated.collection().subscriptions.at(0).id, QStringLiteral("sub-1"));
    QCOMPARE(updated.collection().subscriptions.at(0).remarks, QStringLiteral("A"));
    QCOMPARE(updated.collection().subscriptions.at(1).id, QStringLiteral("sub-2"));
    QCOMPARE(updated.collection().subscriptions.at(1).url, QStringLiteral("https://b.example"));
    QVERIFY(!updated.collection().subscriptions.at(1).enabled);
}

// Removing a saved subscription from the settings page used to be silent --
// the row vanished and the loss only surfaced on OK -- while deleting the
// same subscription from its tab asks first. The page now asks at the
// click, naming the subscription and how many servers it would orphan
// (they stay, ungrouped; applying the dialog replaces the subscription
// list only). A row added on the page has nothing behind it and still
// removes without asking.
void SettingsDialogTests::subscriptionPageRemoveAsksBeforeRemovingSavedSubscription()
{
    Config config;
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("B"), QStringLiteral("https://b.example"), true, QString()}
    };
    for (int index = 0; index < 3; ++index) {
        VmessItem server;
        server.indexId = QStringLiteral("srv-%1").arg(index);
        server.subId = QStringLiteral("sub-1");
        config.collection().servers.append(server);
    }

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    auto* removeButton = dialog.findChild<QPushButton*>(
        QStringLiteral("settingsSubscriptionRemoveButton"));
    QVERIFY(removeButton != nullptr);
    QCOMPARE(subTable->rowCount(), 2);

    // Answering No keeps the row, and the question names the server count.
    QString questionText;
    QTimer::singleShot(0, [&questionText]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(box != nullptr);
        questionText = box->text();
        // Dismiss before asserting: a failing assertion inside the modal
        // loop would leave it running until the test timeout.
        QAbstractButton* noButton = box->button(QMessageBox::No);
        if (noButton != nullptr) {
            QTest::mouseClick(noButton, Qt::LeftButton);
        } else {
            box->reject();
        }
        QVERIFY(noButton != nullptr);
    });
    subTable->selectRow(0);
    QTest::mouseClick(removeButton, Qt::LeftButton);
    QCOMPARE(subTable->rowCount(), 2);
    QVERIFY2(questionText.contains(QStringLiteral("\"A\"")), qPrintable(questionText));
    QVERIFY2(questionText.contains(QStringLiteral("3 server")), qPrintable(questionText));

    // Answering Yes removes it.
    QTimer::singleShot(0, []() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(box != nullptr);
        QAbstractButton* yesButton = box->button(QMessageBox::Yes);
        if (yesButton != nullptr) {
            QTest::mouseClick(yesButton, Qt::LeftButton);
        } else {
            box->reject();
        }
        QVERIFY(yesButton != nullptr);
    });
    subTable->selectRow(0);
    QTest::mouseClick(removeButton, Qt::LeftButton);
    QCOMPARE(subTable->rowCount(), 1);
    QCOMPARE(dialog.config().collection().subscriptions.size(), 1);
    QCOMPARE(dialog.config().collection().subscriptions.at(0).id, QStringLiteral("sub-2"));

    // A freshly added row (no id, no servers) removes without a question:
    // if one appeared, this click would block in its modal loop.
    auto* addButton = dialog.findChild<QPushButton*>(
        QStringLiteral("settingsSubscriptionAddButton"));
    QVERIFY(addButton != nullptr);
    QTest::mouseClick(addButton, Qt::LeftButton);
    QCOMPARE(subTable->rowCount(), 2);
    subTable->selectRow(1);
    QTest::mouseClick(removeButton, Qt::LeftButton);
    QCOMPARE(subTable->rowCount(), 1);
}

// `etag`, `lastModified` and `failStreak` are server state, not settings: the subscriptions table
// edits five columns and rebuilds a SubItem from them. It used to drop the other three, so opening
// the dialog and pressing OK reset every subscription's HTTP cache validators (forcing a full
// download on the next refresh) and its failure streak, with nothing changed.
void SettingsDialogTests::subscriptionPageKeepsServerStateTheTableNeverShows()
{
    SubItem stored{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QStringLiteral("ua-a")};
    stored.etag = QStringLiteral("\"abc123\"");
    stored.lastModified = QStringLiteral("Wed, 21 Oct 2026 07:28:00 GMT");
    stored.failStreak = 2;
    stored.lastUpdatedAtMs = 1767225600000LL;

    Config config;
    config.collection().subscriptions = {stored};

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    // Nothing edited: the round trip must still come back identical.
    const Config unchanged = dialog.config();
    QCOMPARE(unchanged.collection().subscriptions.size(), 1);
    QCOMPARE(unchanged.collection().subscriptions.at(0).etag, stored.etag);
    QCOMPARE(unchanged.collection().subscriptions.at(0).lastModified, stored.lastModified);
    QCOMPARE(unchanged.collection().subscriptions.at(0).failStreak, 2);
    // The table's fifth column shows this value, so the round trip has to carry it too: dropping
    // it would make the column read "Never updated" the moment the dialog was accepted.
    QCOMPARE(unchanged.collection().subscriptions.at(0).lastUpdatedAtMs, stored.lastUpdatedAtMs);

    // An edited row keeps the server state too; only the columns the table owns change.
    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    auto* remarksItem = subTable->item(0, 2);
    QVERIFY(remarksItem != nullptr);
    remarksItem->setText(QStringLiteral("renamed"));

    const Config edited = dialog.config();
    QCOMPARE(edited.collection().subscriptions.at(0).remarks, QStringLiteral("renamed"));
    QCOMPARE(edited.collection().subscriptions.at(0).etag, stored.etag);
    QCOMPARE(edited.collection().subscriptions.at(0).lastModified, stored.lastModified);
    QCOMPARE(edited.collection().subscriptions.at(0).failStreak, 2);
    QCOMPARE(edited.collection().subscriptions.at(0).lastUpdatedAtMs, stored.lastUpdatedAtMs);
}

// "3 h ago" is true only for the clock that computed it. The settings dialog can stay open across
// a background subscription update, and a value baked in when appendRow() ran reports the dialog's
// own age as the subscription's -- so the cell is recomputed whenever the page is shown again or
// handed new data, instead of being frozen at the moment the dialog was built.
void SettingsDialogTests::subscriptionPageRecalculatesLastUpdatedWhenShownAgain()
{
    const qint64 threeHoursAgo = QDateTime::currentMSecsSinceEpoch() - 3LL * 60LL * 60LL * 1000LL;
    SubItem stored{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QString()};
    stored.lastUpdatedAtMs = threeHoursAgo;

    Config config;
    config.collection().subscriptions = {stored};

    SubscriptionSettingsPageWidget page;
    page.setSubscriptions(config.collection().subscriptions);
    page.show();
    QCoreApplication::processEvents();

    auto* table = page.findChild<QTableWidget*>();
    QVERIFY(table != nullptr);
    QCOMPARE(table->columnCount(), 5);
    QTableWidgetItem* cell = table->item(0, 4);
    QVERIFY(cell != nullptr);
    QCOMPARE(cell->text(), QStringLiteral("3 h ago"));
    QVERIFY(!cell->flags().testFlag(Qt::ItemIsEditable));

    // A background update lands while the dialog is open: the page is handed the new list, and the
    // one number in the table that moves on its own has to move.
    SubItem refreshed = stored;
    refreshed.lastUpdatedAtMs = QDateTime::currentMSecsSinceEpoch();
    page.setSubscriptions({refreshed});
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("Just now"));
    // The tooltip carries the exact moment, which is what a table of relative labels cannot.
    QVERIFY2(!table->item(0, 4)->toolTip().isEmpty(), "A stamped row must name its exact moment.");

    // Hide and show is the other path: nothing is re-sent, so the text has to be re-derived from
    // the stored timestamp rather than left as the value the hidden page was built with. The
    // observable part is that showing again does not lose or re-add the cell, and that a value
    // hand-edited in the meantime is overwritten by the stored one -- which is what proves the
    // recomputation reads the model instead of the table.
    page.hide();
    table->item(0, 4)->setText(QStringLiteral("stale"));
    page.show();
    QCoreApplication::processEvents();
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("Just now"));

    // A subscription that has never been refreshed reads "-", not a date derived from zero.
    SubItem never = stored;
    never.lastUpdatedAtMs = 0;
    page.setSubscriptions({never});
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("-"));
    QVERIFY(table->item(0, 4)->toolTip().isEmpty());
}

// The subscription list order is the tab order in the main window and the order servers are
// listed in, so the table's up/down/top/bottom menu is a config edit, not a view-only sort. It has
// to come out of dialog.config() in the new order for the save step to persist it at all.
void SettingsDialogTests::subscriptionRowMoveActionsReorderRowsAndPersistOrder()
{
    Config config;
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("B"), QStringLiteral("https://b.example"), true, QString()},
        SubItem{QStringLiteral("sub-3"), QStringLiteral("C"), QStringLiteral("https://c.example"), true, QString()}
    };

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    QCOMPARE(subTable->rowCount(), 3);

    auto* moveBottomAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionBottomAction"));
    auto* moveUpAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionUpAction"));
    QVERIFY(moveBottomAction != nullptr);
    QVERIFY(moveUpAction != nullptr);
    // A shortcut reachable from the table but not added to it would never fire.
    QVERIFY(subTable->actions().contains(moveBottomAction));
    QVERIFY(subTable->actions().contains(moveUpAction));

    subTable->selectRow(0);
    QCoreApplication::processEvents();
    moveBottomAction->trigger();
    QCoreApplication::processEvents();

    // Bound to a named Config first: dialog.config() returns by value, and ranging over a member of
    // a temporary leaves the loop walking freed memory.
    const Config afterMoveToBottom = dialog.config();
    QStringList order;
    for (const SubItem& item : afterMoveToBottom.collection().subscriptions) {
        order.append(item.id);
    }
    QCOMPARE(order, (QStringList{QStringLiteral("sub-2"), QStringLiteral("sub-3"), QStringLiteral("sub-1")}));

    // The table and the config must agree, otherwise the next accept writes the old order back.
    QCOMPARE(subTable->item(2, 2)->data(Qt::UserRole).toString(), QStringLiteral("sub-1"));

    subTable->selectRow(2);
    QCoreApplication::processEvents();
    moveUpAction->trigger();
    QCoreApplication::processEvents();

    const Config afterMoveUp = dialog.config();
    order.clear();
    for (const SubItem& item : afterMoveUp.collection().subscriptions) {
        order.append(item.id);
    }
    QCOMPARE(order, (QStringList{QStringLiteral("sub-2"), QStringLiteral("sub-1"), QStringLiteral("sub-3")}));

    // The cell widgets have to survive the row permutation: a lost user agent combo would ship a
    // subscription with no User-Agent, silently changed from what the user typed.
    for (int row = 0; row < subTable->rowCount(); ++row) {
        QVERIFY(qobject_cast<QComboBox*>(subTable->cellWidget(row, 3)) != nullptr);
    }
}

// The order actions are also keyboard shortcuts pressed in sequence, so each one has to leave the
// moved rows selected. Losing the selection sends the second press to row 0, which reads as "the
// first press worked and then it stopped responding".
void SettingsDialogTests::subscriptionRowMoveActionsKeepTheMovedRowsSelected()
{
    Config config;
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("B"), QStringLiteral("https://b.example"), true, QString()},
        SubItem{QStringLiteral("sub-3"), QStringLiteral("C"), QStringLiteral("https://c.example"), true, QString()}
    };

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    auto* moveBottomAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionBottomAction"));
    QVERIFY(moveBottomAction != nullptr);

    subTable->selectRow(0);
    QCoreApplication::processEvents();
    moveBottomAction->trigger();
    QCoreApplication::processEvents();

    // The row still selected is the one that moved, so the second press moves it further.
    QCOMPARE(subTable->selectionModel()->selectedRows().size(), 1);
    QCOMPARE(subTable->selectionModel()->selectedRows().first().row(), 2);
    QCOMPARE(subTable->item(2, 2)->data(Qt::UserRole).toString(), QStringLiteral("sub-1"));

    // Moving down again is the edge: sub-1 is already last, so triggering the action leaves the
    // table alone instead of moving whatever row the selection fell back to.
    moveBottomAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(subTable->item(2, 2)->data(Qt::UserRole).toString(), QStringLiteral("sub-1"));
    QCOMPARE(subTable->selectionModel()->selectedRows().first().row(), 2);
}

// A row added from this page has no subscription id until the dialog is confirmed, so a move that
// used ids as row identity could not move it -- the note in moveSelectedRows() says the opposite.
// The rows are identified by position for that reason; this pins the case that made it necessary.
void SettingsDialogTests::subscriptionRowMoveActionsMoveRowsWithoutIds()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    QPushButton* addButton = nullptr;
    for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
        if (button != nullptr && button->text() == QStringLiteral("Add")) {
            addButton = button;
            break;
        }
    }
    QVERIFY(addButton != nullptr);

    addButton->click();
    addButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(subTable->rowCount(), 2);
    QCOMPARE(subTable->item(0, 2)->data(Qt::UserRole).toString(), QString());

    // The first row is typed in so the two rows can be told apart after the move.
    subTable->item(0, 2)->setText(QStringLiteral("first"));

    auto* moveBottomAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionBottomAction"));
    QVERIFY(moveBottomAction != nullptr);

    subTable->selectRow(0);
    QCoreApplication::processEvents();
    QVERIFY(moveBottomAction->isEnabled());
    moveBottomAction->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(subTable->item(1, 2)->text(), QStringLiteral("first"));
    QCOMPARE(subTable->selectionModel()->selectedRows().size(), 1);
    QCOMPARE(subTable->selectionModel()->selectedRows().first().row(), 1);
}

void SettingsDialogTests::subscriptionRowMoveActionsDisableAtTheEdges()
{
    Config config;
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("B"), QStringLiteral("https://b.example"), true, QString()}
    };

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    auto* moveTopAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionTopAction"));
    auto* moveBottomAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionBottomAction"));
    QVERIFY(moveTopAction != nullptr);
    QVERIFY(moveBottomAction != nullptr);

    // Nothing selected: there is nothing to move.
    subTable->clearSelection();
    QCoreApplication::processEvents();
    QVERIFY(!moveTopAction->isEnabled());

    // One row selected: between the two extremes the operation at the edge is pointless.
    subTable->selectRow(0);
    QCoreApplication::processEvents();
    QVERIFY(moveTopAction->isEnabled());
    QVERIFY(moveBottomAction->isEnabled());

    // With one subscription in the list there is nowhere to move it to.
    Config single;
    single.collection().subscriptions = {config.collection().subscriptions.first()};
    SettingsDialog singleDialog;
    singleDialog.setConfig(single);
    singleDialog.show();
    QCoreApplication::processEvents();
    auto* singleTable = singleDialog.findChild<QTableWidget*>();
    QVERIFY(singleTable != nullptr);
    singleTable->selectRow(0);
    QCoreApplication::processEvents();
    auto* singleMoveUp = singleDialog.findChild<QAction*>(QStringLiteral("moveSubscriptionUpAction"));
    QVERIFY(singleMoveUp != nullptr);
    QVERIFY(!singleMoveUp->isEnabled());
}

void SettingsDialogTests::updateSelectedKeepsTheSubscriptionsThatWereSelectedBeforeAMove()
{
    // "Move a row, then Update Selected" is ordinary: the selection follows the row, so the row
    // number the button saw is not the row number the list has when the dialog closes. The ids
    // captured at the click are what the update runs against -- resolving rows at that later moment
    // is what updated a subscription the user never selected.
    Config config;
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("A"), QStringLiteral("https://a.example"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("B"), QStringLiteral("https://b.example"), true, QString()}
    };

    SettingsDialog dialog;
    dialog.setConfig(config);
    dialog.show();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    auto* moveBottomAction = dialog.findChild<QAction*>(QStringLiteral("moveSubscriptionBottomAction"));
    QVERIFY(moveBottomAction != nullptr);

    QPushButton* updateButton = nullptr;
    for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
        if (button != nullptr && button->text() == QStringLiteral("Update Selected")) {
            updateButton = button;
            break;
        }
    }
    QVERIFY(updateButton != nullptr);

    subTable->selectRow(0);
    QCoreApplication::processEvents();
    updateButton->click();
    QCoreApplication::processEvents();

    // The click is what is remembered, and at that moment row 0 was sub-1.
    QCOMPARE(dialog.selectedSubIds(), QStringList{QStringLiteral("sub-1")});

    moveBottomAction->trigger();
    QCoreApplication::processEvents();

    // The row moved -- and the request did not: it still names the subscription the user selected,
    // not whatever ended up in the row it used to occupy.
    QCOMPARE(subTable->item(1, 2)->text(), QStringLiteral("A"));
    QCOMPARE(dialog.selectedSubIds(), QStringList{QStringLiteral("sub-1")});
}

void SettingsDialogTests::subscriptionPageNewRowDefaultsEmptyUserAgentAndAllowsCustomInput()
{
    SettingsDialog dialog;
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    const auto addButtons = dialog.findChildren<QPushButton*>();
    QPushButton* addButton = nullptr;
    for (QPushButton* button : addButtons) {
        if (button != nullptr && button->text() == QStringLiteral("Add")) {
            addButton = button;
            break;
        }
    }
    QVERIFY(addButton != nullptr);
    addButton->click();
    QCoreApplication::processEvents();

    auto* subTable = dialog.findChild<QTableWidget*>();
    QVERIFY(subTable != nullptr);
    QCOMPARE(subTable->rowCount(), 1);

    auto* userAgentCombo = qobject_cast<QComboBox*>(subTable->cellWidget(0, 3));
    QVERIFY(userAgentCombo != nullptr);
    QCOMPARE(userAgentCombo->currentText(), QString());
    QVERIFY(userAgentCombo->isEditable());
    QCOMPARE(userAgentCombo->findText(QStringLiteral("clash verge rev")), 2);
    QCOMPARE(userAgentCombo->findText(QStringLiteral("loon")), 8);
    QCOMPARE(userAgentCombo->findText(QStringLiteral("mihomo")), 9);
    QCOMPARE(userAgentCombo->findText(QStringLiteral("flclash")), 11);
    QCOMPARE(userAgentCombo->findText(QStringLiteral("nekobox android")), 15);
    QCOMPARE(userAgentCombo->findText(QStringLiteral("hiddifynext")), 16);
    QCOMPARE(userAgentCombo->objectName(), QStringLiteral("uaCombo"));
    QVERIFY(userAgentCombo->styleSheet().isEmpty());
    QVERIFY(userAgentCombo->lineEdit() != nullptr);
    QCOMPARE(userAgentCombo->lineEdit()->objectName(), QStringLiteral("uaComboLineEdit"));
    QVERIFY(userAgentCombo->lineEdit()->styleSheet().isEmpty());

    QCOMPARE(SubscriptionSettingsPageWidget::resolveUserAgent(userAgentCombo->currentText()),
             QStringLiteral("mihomo/1.19.28"));
    QCOMPARE(SubscriptionSettingsPageWidget::resolveUserAgent(QStringLiteral("v2rayn")),
             QStringLiteral("v2rayN/7.10.4"));
    QCOMPARE(SubscriptionSettingsPageWidget::resolveUserAgent(QStringLiteral("mihomo")),
             QStringLiteral("mihomo/1.19.28"));
    QCOMPARE(SubscriptionSettingsPageWidget::resolveUserAgent(QStringLiteral("clash meta")),
             QStringLiteral("ClashMeta"));
    auto* urlItem = subTable->item(0, 1);
    QVERIFY(urlItem != nullptr);
    urlItem->setText(QStringLiteral("https://example.com/sub"));
    userAgentCombo->setEditText(QStringLiteral("CustomUA/9.9"));

    const Config updated = dialog.config();
    QCOMPARE(updated.collection().subscriptions.size(), 1);
    QCOMPARE(updated.collection().subscriptions.at(0).userAgent, QStringLiteral("CustomUA/9.9"));
    QCOMPARE(updated.collection().subscriptions.at(0).url, QStringLiteral("https://example.com/sub"));
}

void SettingsDialogTests::settingsDialogTabBarUsesImageReferenceStyleHooks()
{
    SettingsDialog dialog;
    dialog.resize(880, 540);
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    auto* settingsTabBar = dialog.findChild<QTabBar*>(QStringLiteral("settingsTabBar"));
    auto* settingsTabBarContainer = dialog.findChild<QWidget*>(QStringLiteral("settingsTabBarContainer"));
    auto* settingsActionBar = dialog.findChild<QWidget*>(QStringLiteral("settingsActionBar"));
    auto* settingsStackContainer = dialog.findChild<QWidget*>(QStringLiteral("settingsStackContainer"));
    auto* settingsStackLayout = dialog.findChild<QStackedLayout*>(QStringLiteral("settingsStackLayout"));
    QVERIFY(settingsTabBar != nullptr);
    QVERIFY(settingsTabBarContainer != nullptr);
    QVERIFY(settingsActionBar != nullptr);
    QVERIFY(settingsStackContainer != nullptr);
    QVERIFY(settingsStackLayout != nullptr);
    QCOMPARE(settingsTabBar->objectName(), QStringLiteral("settingsTabBar"));
    QVERIFY(!settingsTabBar->expanding());
    QVERIFY(!settingsTabBar->drawBase());
    QCOMPARE(settingsTabBar->count(), settingsStackLayout->count());

    const QMargins margins = settingsTabBar->contentsMargins();
    QCOMPARE(margins.left(), 0);
    QCOMPARE(margins.top(), 0);
    QCOMPARE(margins.right(), 0);
    QCOMPARE(margins.bottom(), 0);

    auto* containerLayout = settingsTabBarContainer->layout();
    QVERIFY(containerLayout != nullptr);
    const QMargins containerMargins = containerLayout->contentsMargins();
    QCOMPARE(containerMargins.left(), 0);
    QCOMPARE(containerMargins.top(), 0);
    QCOMPARE(containerMargins.right(), 0);
    QCOMPARE(containerMargins.bottom(), 0);
    QVERIFY(settingsTabBar->width() <= settingsTabBarContainer->contentsRect().width());
    QVERIFY(settingsTabBar->tabRect(settingsTabBar->count() - 1).right() < settingsTabBar->width());
    QVERIFY(settingsActionBar->layout() != nullptr);
}

void SettingsDialogTests::settingsDialogSelectedTabReservesBoldTextWidth()
{
    SettingsDialog dialog;
    dialog.resize(880, 540);
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    auto* settingsTabBar = dialog.findChild<QTabBar*>(QStringLiteral("settingsTabBar"));
    QVERIFY(settingsTabBar != nullptr);

    for (int index = 0; index < settingsTabBar->count(); ++index) {
        settingsTabBar->setCurrentIndex(index);
        QCoreApplication::processEvents();

        QFont selectedFont = settingsTabBar->font();
        selectedFont.setWeight(QFont::DemiBold);
        const int selectedTextWidth = QFontMetrics(selectedFont).horizontalAdvance(settingsTabBar->tabText(index));
        const int horizontalPadding = settingsTabBar->tabRect(index).width()
            - QFontMetrics(settingsTabBar->font()).horizontalAdvance(settingsTabBar->tabText(index));

        QVERIFY(settingsTabBar->tabRect(index).width() >= selectedTextWidth);
        QVERIFY(horizontalPadding >= 0);
    }
}

void SettingsDialogTests::settingsDialogWidthRangeIs420To960()
{
    SettingsDialog dialog;
    QCOMPARE(dialog.minimumWidth(), 420);
    QCOMPARE(dialog.maximumWidth(), 960);
}

// The three DNS address fields are not three interchangeable servers, and Bootstrap DNS only
// has a job when one of the two above it is addressed by hostname. The page now says so in the
// placeholder instead of leaving the user to work out why an apparently identical trio exists:
// with IP addresses it reads "not needed", and it asks for a value as soon as a hostname shows
// up. Default Direct DNS is a hostname, so the shipped state legitimately still asks for one.
void SettingsDialogTests::dnsPageBootstrapHintFollowsTheAddressesAboveIt()
{
    SettingsDialog dialog;
    dialog.selectTab(5);
    dialog.setConfig(Config());
    dialog.show();
    QCoreApplication::processEvents();

    auto* remoteDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsRemoteDnsEdit"));
    auto* directDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsDirectDnsEdit"));
    auto* bootstrapDnsEdit = dialog.findChild<QLineEdit*>(QStringLiteral("settingsBootstrapDnsEdit"));
    QVERIFY(remoteDnsEdit != nullptr);
    QVERIFY(directDnsEdit != nullptr);
    QVERIFY(bootstrapDnsEdit != nullptr);

    // Both two servers are addressed by IP, so Bootstrap has nothing to do.
    remoteDnsEdit->setText(QStringLiteral("https://1.1.1.1/dns-query"));
    directDnsEdit->setText(QStringLiteral("https://223.5.5.5/dns-query"));
    QVERIFY(bootstrapDnsEdit->placeholderText().startsWith(QStringLiteral("Not needed")));

    // A hostname in either field brings the need back.
    remoteDnsEdit->setText(QStringLiteral("https://dns.example.com/dns-query"));
    QVERIFY(!bootstrapDnsEdit->placeholderText().startsWith(QStringLiteral("Not needed")));
    remoteDnsEdit->setText(QStringLiteral("https://1.1.1.1/dns-query"));
    QVERIFY(bootstrapDnsEdit->placeholderText().startsWith(QStringLiteral("Not needed")));

    directDnsEdit->setText(QStringLiteral("https://doh.pub/dns-query"));
    QVERIFY(!bootstrapDnsEdit->placeholderText().startsWith(QStringLiteral("Not needed")));
    directDnsEdit->setText(QStringLiteral("223.5.5.5"));
    QVERIFY(bootstrapDnsEdit->placeholderText().startsWith(QStringLiteral("Not needed")));

    // The role of each field has to be discoverable without reading the source.
    QVERIFY(!remoteDnsEdit->toolTip().isEmpty());
    QVERIFY(!directDnsEdit->toolTip().isEmpty());
    QVERIFY(!bootstrapDnsEdit->toolTip().isEmpty());
    QVERIFY(remoteDnsEdit->toolTip() != directDnsEdit->toolTip());
    QVERIFY(remoteDnsEdit->toolTip() != bootstrapDnsEdit->toolTip());
    QVERIFY(directDnsEdit->toolTip() != bootstrapDnsEdit->toolTip());
}

QTEST_MAIN(SettingsDialogTests)

#include "SettingsDialogTests.moc"
