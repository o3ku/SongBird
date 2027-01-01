#pragma once

#include <QDateTime>
#include <QString>
#include <QWidget>

#include "domain/models/Config.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class SettingsAdvancedSection;
class QSpinBox;

class GeneralSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit GeneralSettingsPageWidget(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    void applyToConfig(Config& config) const;
    // Backup directory and newest backup time for the info line; an invalid
    // time means no backup exists yet.
    void setBackupInfo(const QString& directoryPath, const QDateTime& latestBackup);
public:
    // Marks every invalid field and focuses the first one. False blocks OK.
    bool validate(QString* errorMessage);

private:
    void setupUi();
    void updateFieldState();

    QCheckBox* showMainOnStartupCheck_ = nullptr;
    QCheckBox* autoRunCheck_ = nullptr;
    QCheckBox* allowLanConnectionCheck_ = nullptr;
    QCheckBox* sniffingEnabledCheck_ = nullptr;
    QCheckBox* routeOnlyCheck_ = nullptr;
    QSpinBox* localPortSpin_ = nullptr;
    QCheckBox* defaultAllowInsecureCheck_ = nullptr;
    QComboBox* defaultFingerprintCombo_ = nullptr;
    QComboBox* languageCombo_ = nullptr;
    QComboBox* themeCombo_ = nullptr;
    // The endpoint the availability checks probe. Empty keeps the built-in default, so the field is
    // for a user who needs to point the check at an endpoint their own network does not block.
    QLineEdit* speedPingTestUrlEdit_ = nullptr;
    // The advanced escape hatch past the startup outbound gate. See RootConfigState.
    QCheckBox* skipOutboundCheck_ = nullptr;
    QCheckBox* terminalProxyCheck_ = nullptr;
    // Live traffic readout from the core's local control API; see
    // UiConfigState::showRealtimeTraffic.
    QCheckBox* showRealtimeTrafficCheck_ = nullptr;
    // On-disk log opt-out; see UiConfigState::logToFileEnabled.
    QCheckBox* logToFileCheck_ = nullptr;
    // Startup config backup opt-out; see UiConfigState::autoBackupConfig.
    QCheckBox* autoBackupCheck_ = nullptr;
    QSpinBox* autoBackupCountSpin_ = nullptr;
    QLabel* backupInfoLabel_ = nullptr;
    QString backupDirectoryPath_;
    QDateTime latestBackup_;
    QLabel* routeOnlyDisabledReason_ = nullptr;
    SettingsAdvancedSection* advancedSection_ = nullptr;
    // Loaded sentinel values: an untouched field writes back what was
    // stored (port 0 = default, empty language = system, clamped backup
    // count) instead of the normalised value the widget displays.
    int loadedLocalPort_ = 0;
    int loadedAutoBackupCount_ = 0;
    QString loadedLanguageCode_;
    QString loadedThemeName_;
    QString loadedSpeedPingTestUrl_;
    bool hasLoadedConfig_ = false;
};
