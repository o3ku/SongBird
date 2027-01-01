#pragma once

#include <QWidget>

#include "domain/models/Config.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class SettingsAdvancedSection;
class QTextEdit;
class QWidget;

// DNS page, simplified for first-time users: Direct DNS, Remote DNS and
// FakeIP up front; everything else (including the single-core options that
// used to sit on the Core page) in a collapsed Advanced section. All
// fields keep round-tripping stored values verbatim.
class DnsSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit DnsSettingsPageWidget(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    void applyToConfig(Config& config) const;
    bool validate(QString* errorMessage);

private:
    void setupUi();
    void updateFieldState();

    QLineEdit* remoteDnsEdit_ = nullptr;
    QLineEdit* directDnsEdit_ = nullptr;
    QCheckBox* fakeIpCheck_ = nullptr;
    SettingsAdvancedSection* advancedSection_ = nullptr;
    QLineEdit* bootstrapDnsEdit_ = nullptr;
    QLineEdit* proxyServerDnsEdit_ = nullptr;
    QComboBox* domainStrategyForFreedomCombo_ = nullptr;
    QComboBox* domainStrategyForProxyCombo_ = nullptr;
    QCheckBox* useSystemHostsCheck_ = nullptr;
    QCheckBox* addCommonHostsCheck_ = nullptr;
    QCheckBox* globalFakeIpCheck_ = nullptr;
    QLabel* globalFakeIpDisabledReason_ = nullptr;
    QCheckBox* blockBindingQueryCheck_ = nullptr;
    QCheckBox* serveStaleCheck_ = nullptr;
    QCheckBox* parallelQueryCheck_ = nullptr;
    QLineEdit* directExpectedIpsEdit_ = nullptr;
    QTextEdit* dnsHostsEdit_ = nullptr;
    // Values as loaded, so an untouched field writes back byte-for-byte
    // (trimming only happens once the user actually edits the field).
    DnsConfigState loadedDns_;
    bool hasLoadedDns_ = false;
    // Trailing zero-height row that absorbs the form's leftover height, so the pages matches
    // the other tabs instead of spreading that height over the row gaps.
    QWidget* formFiller_ = nullptr;
};
