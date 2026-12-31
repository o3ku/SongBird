#include "ui/dialogs/GeneralSettingsPageWidget.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QFont>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>

#include "common/LocalPortOption.h"
#include "ui/theme/AppTheme.h"

namespace {

QStringList defaultFingerprintOptions()
{
    return {
        QStringLiteral("chrome"),
        QStringLiteral("firefox"),
        QStringLiteral("safari"),
        QStringLiteral("ios"),
        QStringLiteral("android"),
        QStringLiteral("edge"),
        QStringLiteral("360"),
        QStringLiteral("qq"),
        QStringLiteral("random"),
        QStringLiteral("randomized")};
}

QLabel* makeSectionTitle(QWidget* parent, const QString& text, const QString& objectName)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(objectName);
    AppTheme::applyCompactFont(label);
    QFont titleFont = label->font();
    titleFont.setBold(true);
    label->setFont(titleFont);
    return label;
}

// Always-visible small print under a risky option. A tooltip alone is not a
// warning: it only appears for a user who already suspects there is one.
QLabel* makeWarningNote(QWidget* parent, const QString& text, const QString& objectName)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    AppTheme::applyCompactFont(label);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, QColor(AppTheme::warningColor()));
    label->setPalette(palette);
    return label;
}

QLabel* makeMutedNote(QWidget* parent, const QString& text, const QString& objectName)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    AppTheme::applyCompactFont(label);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, QColor(AppTheme::mutedTextColor()));
    label->setPalette(palette);
    return label;
}

void markInvalid(QWidget* widget, bool invalid)
{
    if (widget == nullptr) {
        return;
    }
    widget->setStyleSheet(invalid
        ? QStringLiteral("%1 { border: 1px solid %2; border-radius: 4px; }")
              .arg(QString::fromLatin1(widget->metaObject()->className()), AppTheme::errorColor())
        : QString());
}

bool isValidHttpUrl(const QString& text)
{
    if (text.contains(QChar(' '))) {
        return false;
    }
    const QUrl url(text);
    const QString scheme = url.scheme().toLower();
    return url.isValid()
        && (scheme == QStringLiteral("http") || scheme == QStringLiteral("https"))
        && !url.host().trimmed().isEmpty()
        && (url.port() == -1 || (url.port() >= 1 && url.port() <= 65535));
}

} // namespace

GeneralSettingsPageWidget::GeneralSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
    updateFieldState();
}

void GeneralSettingsPageWidget::setConfig(const Config& config)
{
    showMainOnStartupCheck_->setChecked(config.ui().showMainOnStartup);
    autoRunCheck_->setChecked(config.ui().autoRunEnabled);
    allowLanConnectionCheck_->setChecked(config.allowLanConnection);
    sniffingEnabledCheck_->setChecked(config.sniffingEnabled);
    routeOnlyCheck_->setChecked(config.routeOnly);
    localPortSpin_->setValue(effectiveLocalPort(config.localPort));
    defaultAllowInsecureCheck_->setChecked(config.dns().defaultAllowInsecure);
    {
        const QString fingerprint = config.dns().defaultFingerprint.trimmed();
        int fingerprintIndex = defaultFingerprintCombo_->findData(fingerprint);
        if (fingerprintIndex < 0) {
            // A value saved by another version is kept as its own entry instead
            // of being silently replaced by the first item in the list.
            defaultFingerprintCombo_->addItem(fingerprint, fingerprint);
            fingerprintIndex = defaultFingerprintCombo_->count() - 1;
        }
        defaultFingerprintCombo_->setCurrentIndex(fingerprintIndex);
    }
    speedPingTestUrlEdit_->setText(config.defaults().speedPingTestUrl);
    skipOutboundCheck_->setChecked(config.skipOutboundCheck);
    terminalProxyCheck_->setChecked(config.ui().terminalProxyEnabled);
    showRealtimeTrafficCheck_->setChecked(config.ui().showRealtimeTraffic);
    logToFileCheck_->setChecked(config.ui().logToFileEnabled);
    autoBackupCheck_->setChecked(config.ui().autoBackupConfig);
    autoBackupCountSpin_->setValue(clampedAutoBackupCount(config.ui().autoBackupCount));

    const QString normalizedLanguage = config.ui().languageCode.trimmed();
    const int languageIndex = languageCombo_->findData(normalizedLanguage);
    languageCombo_->setCurrentIndex(languageIndex >= 0 ? languageIndex : 0);

    const QString themeName = AppTheme::isSystemThemeName(config.ui().themeName)
        ? AppTheme::systemThemeName()
        : AppTheme::normalizeThemeName(config.ui().themeName);
    const int themeIndex = themeCombo_->findData(themeName);
    themeCombo_->setCurrentIndex(themeIndex >= 0 ? themeIndex : 0);

    updateFieldState();
}

void GeneralSettingsPageWidget::applyToConfig(Config& config) const
{
    config.ui().showMainOnStartup = showMainOnStartupCheck_->isChecked();
    config.ui().autoRunEnabled = autoRunCheck_->isChecked();
    config.allowLanConnection = allowLanConnectionCheck_->isChecked();
    config.sniffingEnabled = sniffingEnabledCheck_->isChecked();
    config.routeOnly = routeOnlyCheck_->isChecked();
    config.localPort = localPortSpin_->value();
    config.dns().defaultAllowInsecure = defaultAllowInsecureCheck_->isChecked();
    config.dns().defaultFingerprint = defaultFingerprintCombo_->currentData().toString().trimmed();
    config.defaults().speedPingTestUrl = speedPingTestUrlEdit_->text().trimmed();
    config.skipOutboundCheck = skipOutboundCheck_->isChecked();
    config.ui().terminalProxyEnabled = terminalProxyCheck_->isChecked();
    config.ui().showRealtimeTraffic = showRealtimeTrafficCheck_->isChecked();
    config.ui().logToFileEnabled = logToFileCheck_->isChecked();
    config.ui().autoBackupConfig = autoBackupCheck_->isChecked();
    config.ui().autoBackupCount = autoBackupCountSpin_->value();
    config.ui().languageCode = languageCombo_->currentData().toString().trimmed();
    const QString selectedTheme = themeCombo_->currentData().toString();
    config.ui().themeName = AppTheme::isSystemThemeName(selectedTheme)
        ? AppTheme::systemThemeName()
        : AppTheme::normalizeThemeName(selectedTheme);
}

void GeneralSettingsPageWidget::setBackupInfo(
    const QString& directoryPath, const QDateTime& latestBackup)
{
    backupDirectoryPath_ = directoryPath;
    latestBackup_ = latestBackup;
    if (backupInfoLabel_ == nullptr) {
        return;
    }
    if (backupDirectoryPath_.trimmed().isEmpty()) {
        backupInfoLabel_->setText(tr("Backup directory is unavailable."));
    } else if (latestBackup_.isValid()) {
        backupInfoLabel_->setText(tr("Backups are kept in %1. Latest backup: %2.")
            .arg(backupDirectoryPath_,
                 latestBackup_.toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
    } else {
        backupInfoLabel_->setText(tr("Backups are kept in %1. No backup yet.")
            .arg(backupDirectoryPath_));
    }
}

void GeneralSettingsPageWidget::showBackupResult(const QString& message)
{
    if (backupResultLabel_ != nullptr) {
        backupResultLabel_->setText(message);
        backupResultLabel_->setVisible(!message.trimmed().isEmpty());
    }
}

bool GeneralSettingsPageWidget::validate(QString* errorMessage)
{
    const QString speedUrl = speedPingTestUrlEdit_->text().trimmed();
    const bool speedUrlValid = speedUrl.isEmpty() || isValidHttpUrl(speedUrl);
    markInvalid(speedPingTestUrlEdit_, !speedUrlValid);
    if (!speedUrlValid) {
        if (errorMessage != nullptr) {
            *errorMessage = tr(
                "Speed test URL must be an http:// or https:// address with a host, "
                "or empty to use the built-in default.");
        }
        speedPingTestUrlEdit_->setFocus();
        speedPingTestUrlEdit_->selectAll();
        return false;
    }
    return true;
}

void GeneralSettingsPageWidget::setupUi()
{
    auto* generalLayout = new QFormLayout(this);
    // At the dialog's narrow minimum a long label moves above its field
    // instead of squeezing the field or forcing horizontal scrolling.
    generalLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);

    showMainOnStartupCheck_ = new QCheckBox(tr("Show the main window after startup"), this);
    autoRunCheck_ = new QCheckBox(tr("Start SongBird automatically when I sign in"), this);
    allowLanConnectionCheck_ = new QCheckBox(tr("Allow LAN connections"), this);
    sniffingEnabledCheck_ = new QCheckBox(tr("Enable traffic sniffing"), this);
    sniffingEnabledCheck_->setObjectName(QStringLiteral("settingsSniffingEnabledCheck"));
    routeOnlyCheck_ = new QCheckBox(tr("Use the sniffed domain only to choose the route"), this);
    routeOnlyCheck_->setObjectName(QStringLiteral("settingsRouteOnlyCheck"));

    terminalProxyCheck_ = new QCheckBox(
        tr("Set terminal proxy environment variables while proxying"), this);
    terminalProxyCheck_->setObjectName(QStringLiteral("settingsTerminalProxyCheck"));
    terminalProxyCheck_->setToolTip(tr(
        "Writes HTTP_PROXY, HTTPS_PROXY and ALL_PROXY so curl, git and similar tools use the proxy. "
        "Only terminals opened afterwards see the change; your previous values are restored on exit."));

    showRealtimeTrafficCheck_ = new QCheckBox(
        tr("Show realtime traffic in the status bar"), this);
    showRealtimeTrafficCheck_->setObjectName(QStringLiteral("settingsShowRealtimeTrafficCheck"));
    showRealtimeTrafficCheck_->setToolTip(tr(
        "Reads live up/down rates and the connection count from the core's local control API. "
        "That API is only enabled in the generated core config while this is on, on a loopback "
        "port with a random secret. Xray has no equivalent API, so nothing is shown for it."));

    logToFileCheck_ = new QCheckBox(
        tr("Save logs to a file on disk"), this);
    logToFileCheck_->setObjectName(QStringLiteral("settingsLogToFileCheck"));
    logToFileCheck_->setToolTip(tr(
        "Appends the log panel's lines to a rotating file (7 files, 4 MB each) so a failure "
        "can still be reported after SongBird exits. Turn it off to keep logs in the panel "
        "only; nothing is then retained on disk."));

    autoBackupCheck_ = new QCheckBox(
        tr("Back up the configuration automatically at startup"), this);
    autoBackupCheck_->setObjectName(QStringLiteral("settingsAutoBackupCheck"));
    autoBackupCheck_->setToolTip(tr(
        "Keeps rotating copies of the configuration in the backups folder next to it, "
        "so a bad edit or a failed update can be rolled back with Restore Backup. "
        "Turning it off only skips the startup backup; Back Up Now and the backup "
        "taken before a restore still run."));

    autoBackupCountSpin_ = new QSpinBox(this);
    autoBackupCountSpin_->setObjectName(QStringLiteral("settingsAutoBackupCountSpin"));
    autoBackupCountSpin_->setRange(kMinAutoBackupCount, kMaxAutoBackupCount);
    autoBackupCountSpin_->setValue(kDefaultAutoBackupCount);
    autoBackupCountSpin_->setToolTip(tr(
        "How many rotating backups are kept. Older backups beyond this count "
        "are removed on the next backup."));

    backupNowButton_ = new QPushButton(tr("Back Up Now"), this);
    backupNowButton_->setObjectName(QStringLiteral("settingsBackupNowButton"));
    backupNowButton_->setToolTip(tr(
        "Backs up the last saved configuration. Unsaved edits in this dialog are "
        "not included; press OK first if they should be part of the backup."));
    connect(backupNowButton_, &QPushButton::clicked, this, [this]() {
        emit backupNowRequested();
    });

    restoreBackupButton_ = new QPushButton(tr("Restore Backup"), this);
    restoreBackupButton_->setObjectName(QStringLiteral("settingsBackupRestoreButton"));
    restoreBackupButton_->setToolTip(tr(
        "Closes Settings and restores a backup. Unsaved edits here are discarded; "
        "you will be asked first if there are any."));
    connect(restoreBackupButton_, &QPushButton::clicked, this, [this]() {
        emit restoreBackupRequested();
    });

    backupInfoLabel_ = makeMutedNote(
        this, QString(), QStringLiteral("settingsBackupInfoLabel"));
    backupResultLabel_ = makeMutedNote(
        this, QString(), QStringLiteral("settingsBackupResultLabel"));
    backupResultLabel_->setVisible(false);

    skipOutboundCheck_ = new QCheckBox(tr("Skip the outbound check on startup"), this);
    skipOutboundCheck_->setObjectName(QStringLiteral("settingsSkipOutboundCheck"));

    localPortSpin_ = new QSpinBox(this);
    localPortSpin_->setObjectName(QStringLiteral("settingsLocalPortSpin"));
    localPortSpin_->setRange(1, 65535);

    defaultAllowInsecureCheck_ = new QCheckBox(tr("Allow insecure TLS by default"), this);
    defaultAllowInsecureCheck_->setObjectName(QStringLiteral("settingsDefaultAllowInsecureCheck"));
    defaultAllowInsecureCheck_->setToolTip(tr(
        "Used only when the node does not specify certificate verification. Newer Xray versions may require a trusted certificate or SHA-256 pin."));

    defaultFingerprintCombo_ = new QComboBox(this);
    defaultFingerprintCombo_->setObjectName(QStringLiteral("settingsDefaultFingerprintCombo"));
    // Not editable: a typed value outside this list reaches the core verbatim
    // and is rejected there, long after this dialog has closed.
    defaultFingerprintCombo_->setEditable(false);
    defaultFingerprintCombo_->addItem(
        tr("(empty - use each node's own fingerprint)"), QString());
    for (const QString& option : defaultFingerprintOptions()) {
        defaultFingerprintCombo_->addItem(option, option);
    }
    defaultFingerprintCombo_->setToolTip(tr(
        "Browser TLS fingerprint presented by default when a node does not specify one."));

    speedPingTestUrlEdit_ = new QLineEdit(this);
    speedPingTestUrlEdit_->setObjectName(QStringLiteral("settingsSpeedPingTestUrlEdit"));
    speedPingTestUrlEdit_->setPlaceholderText(
        tr("Leave empty to use the built-in default"));
    connect(speedPingTestUrlEdit_, &QLineEdit::textChanged, this, [this]() {
        markInvalid(speedPingTestUrlEdit_, false);
    });

    languageCombo_ = new QComboBox(this);
    languageCombo_->setObjectName(QStringLiteral("settingsLanguageCombo"));
    languageCombo_->addItem(tr("System Default"), QString());
    languageCombo_->addItem(tr("English"), QStringLiteral("en"));
    languageCombo_->addItem(tr("Chinese (Simplified)"), QStringLiteral("zh_CN"));

    themeCombo_ = new QComboBox(this);
    themeCombo_->setObjectName(QStringLiteral("settingsThemeCombo"));
    themeCombo_->addItem(tr("Follow system"), AppTheme::systemThemeName());
    themeCombo_->addItem(tr("Light"), AppTheme::lightThemeName());
    themeCombo_->addItem(tr("Dark"), AppTheme::darkThemeName());

    AppTheme::applyCompactFont({
        showMainOnStartupCheck_,
        autoRunCheck_,
        allowLanConnectionCheck_,
        sniffingEnabledCheck_,
        routeOnlyCheck_,
        skipOutboundCheck_,
        terminalProxyCheck_,
        showRealtimeTrafficCheck_,
        logToFileCheck_,
        autoBackupCheck_,
        autoBackupCountSpin_,
        backupNowButton_,
        restoreBackupButton_,
        localPortSpin_,
        defaultAllowInsecureCheck_,
        defaultFingerprintCombo_,
        speedPingTestUrlEdit_,
        languageCombo_,
        themeCombo_});
    AppTheme::capSpinBoxWidth(autoBackupCountSpin_);
    AppTheme::capSpinBoxWidth(localPortSpin_);
    AppTheme::capComboBoxWidth(languageCombo_);
    AppTheme::capComboBoxWidth(themeCombo_);

    const auto addSpanning = [generalLayout](QWidget* widget) {
        generalLayout->setWidget(generalLayout->rowCount(), QFormLayout::SpanningRole, widget);
    };
    addSpanning(makeSectionTitle(this, tr("Basic"), QStringLiteral("settingsGeneralBasicTitle")));
    generalLayout->addRow(tr("Local Port"), localPortSpin_);
    generalLayout->addRow(tr("Language"), languageCombo_);
    generalLayout->addRow(tr("Theme"), themeCombo_);
    addSpanning(makeSectionTitle(this, tr("Startup"), QStringLiteral("settingsGeneralStartupTitle")));
    addSpanning(showMainOnStartupCheck_);
    addSpanning(autoRunCheck_);
    addSpanning(makeSectionTitle(
        this, tr("Traffic and Security"), QStringLiteral("settingsGeneralSecurityTitle")));
    addSpanning(allowLanConnectionCheck_);
    addSpanning(makeWarningNote(
        this,
        tr("Other devices on your local network can then use this proxy. Only enable it on "
           "networks you trust: anyone who can reach the local port can send traffic through "
           "your node."),
        QStringLiteral("settingsAllowLanWarning")));
    addSpanning(sniffingEnabledCheck_);
    addSpanning(routeOnlyCheck_);
    routeOnlyDisabledReason_ = makeMutedNote(
        this,
        tr("Requires traffic sniffing above."),
        QStringLiteral("settingsRouteOnlyDisabledReason"));
    addSpanning(routeOnlyDisabledReason_);
    addSpanning(defaultAllowInsecureCheck_);
    addSpanning(makeWarningNote(
        this,
        tr("Skips certificate verification for nodes that do not specify it. A network "
           "attacker could then impersonate the server (man-in-the-middle) and read or "
           "alter the traffic."),
        QStringLiteral("settingsAllowInsecureWarning")));
    addSpanning(makeSectionTitle(this, tr("Advanced"), QStringLiteral("settingsGeneralAdvancedTitle")));
    addSpanning(skipOutboundCheck_);
    addSpanning(terminalProxyCheck_);
    addSpanning(makeWarningNote(
        this,
        tr("New terminals, and programs they start, will route through the proxy while it "
           "is running. Terminals that are already open are unaffected, and your previous "
           "values are restored when the proxy stops."),
        QStringLiteral("settingsTerminalProxyWarning")));
    addSpanning(showRealtimeTrafficCheck_);
    addSpanning(logToFileCheck_);
    generalLayout->addRow(tr("Default Fingerprint"), defaultFingerprintCombo_);
    generalLayout->addRow(tr("Speed test URL"), speedPingTestUrlEdit_);
    addSpanning(makeSectionTitle(
        this, tr("Configuration Backup"), QStringLiteral("settingsGeneralBackupTitle")));
    addSpanning(autoBackupCheck_);
    generalLayout->addRow(tr("Backups to keep"), autoBackupCountSpin_);
    addSpanning(backupInfoLabel_);
    auto* backupButtons = new QWidget(this);
    auto* backupButtonsLayout = new QHBoxLayout(backupButtons);
    backupButtonsLayout->setContentsMargins(0, 0, 0, 0);
    backupButtonsLayout->addWidget(backupNowButton_);
    backupButtonsLayout->addWidget(restoreBackupButton_);
    backupButtonsLayout->addStretch();
    addSpanning(backupButtons);
    addSpanning(backupResultLabel_);

    connect(sniffingEnabledCheck_, &QCheckBox::toggled, this, [this](bool) {
        updateFieldState();
    });
    connect(autoBackupCheck_, &QCheckBox::toggled, this, [this](bool) {
        updateFieldState();
    });
}

void GeneralSettingsPageWidget::updateFieldState()
{
    const bool sniffingEnabled = sniffingEnabledCheck_ != nullptr && sniffingEnabledCheck_->isChecked();
    if (routeOnlyCheck_ != nullptr) {
        routeOnlyCheck_->setEnabled(sniffingEnabled);
    }
    if (routeOnlyDisabledReason_ != nullptr) {
        routeOnlyDisabledReason_->setVisible(!sniffingEnabled);
    }
    // The keep-count only means something while startup backup is on.
    if (autoBackupCountSpin_ != nullptr) {
        autoBackupCountSpin_->setEnabled(
            autoBackupCheck_ != nullptr && autoBackupCheck_->isChecked());
    }
}
