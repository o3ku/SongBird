#pragma once

#include <QString>
#include <QWidget>

#include "domain/models/Config.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class SettingsAdvancedSection;
class QSpinBox;

class TunSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit TunSettingsPageWidget(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    void applyToConfig(Config& config) const;
    bool tunEnabled() const;
    bool validate(QString* errorMessage);

    // What the UDP Routing row tells the user about the policy it is showing. Public and
    // static so the wording is asserted directly instead of through a rendered dialog:
    // "direct" is the one value that silently hands the real public address to WebRTC and
    // QUIC, so it is the one value that must always explain itself.
    static QString udpRoutingHintText(const QString& policy);

signals:
    void tunEnabledChanged(bool enabled);

private:
    void setupUi();
    void updateFieldState();
    void refreshRouteExcludeWarning();
    void updateUdpRoutingHint();

    QCheckBox* tunEnableCheck_ = nullptr;
    QCheckBox* tunAutoRouteCheck_ = nullptr;
    QCheckBox* tunStrictRouteCheck_ = nullptr;
    QSpinBox* tunMtuSpin_ = nullptr;
    QComboBox* tunStackCombo_ = nullptr;
    QCheckBox* tunEnableIPv6AddressCheck_ = nullptr;
    QComboBox* tunIcmpRoutingCombo_ = nullptr;
    QComboBox* tunUdpRoutingCombo_ = nullptr;
    QLabel* tunDisabledReason_ = nullptr;
    QLabel* tunUdpRoutingHint_ = nullptr;
    QLabel* tunRouteExcludeLabel_ = nullptr;
    QPlainTextEdit* tunRouteExcludeEdit_ = nullptr;
    QLabel* tunRouteExcludeHintLabel_ = nullptr;
    QLabel* tunRouteExcludeWarningLabel_ = nullptr;
    SettingsAdvancedSection* advancedSection_ = nullptr;
    // Loaded values, so untouched fields write back byte-for-byte (an empty
    // stack stays empty instead of becoming the displayed "system", and the
    // exclusion list keeps its stored order/spelling).
    TunModeItem loadedTun_;
    bool hasLoadedTun_ = false;
};
