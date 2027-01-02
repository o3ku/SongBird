#include "ui/dialogs/DnsSettingsPageWidget.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFormLayout>
#include <QFont>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QSizePolicy>
#include <QAbstractSocket>
#include <QHostAddress>
#include <QTextEdit>
#include <QUrl>

#include "ui/dialogs/SettingsAdvancedSection.h"
#include "ui/theme/AppTheme.h"

#include "runtime/DnsAddressParser.h"
#include "runtime/DnsHosts.h"

namespace {

// Xray reads these values verbatim, and the sing-box mapping in
// SingBoxDnsConfigSupport::mapDomainStrategy understands the same spellings (the
// legacy Prefer*/Only* names are still accepted for saved configs). Offering
// anything outside this list would silently reach a core unmapped.
//
// The list is the enumeration both cores accept where the value lands: Xray's
// outbound `targetStrategy` / `sockopt.domainStrategy` and sing-box's
// `dns.strategy`. AsIs is the one exception, because it says "let the core
// decide" and so intentionally maps to no sing-box strategy. Xray's routing-only
// IPIfNonMatch / IPOnDemand are deliberately absent: they belong to
// `routing.domainStrategy`, and this value is written verbatim into the outbound
// strategy above, where Xray would reject them.
QStringList domainStrategyOptions()
{
    return {
        QStringLiteral("AsIs"),
        QStringLiteral("UseIPv4"),
        QStringLiteral("UseIPv6"),
        QStringLiteral("UseIPv4v6"),
        QStringLiteral("UseIPv6v4"),
        QStringLiteral("ForceIPv4"),
        QStringLiteral("ForceIPv6"),
        QStringLiteral("ForceIPv4v6"),
        QStringLiteral("ForceIPv6v4")};
}

// Bootstrap DNS is only consulted to name a server that is itself addressed by hostname, so it
// does nothing while both address fields hold IPs -- which is what ships by default. Looking at
// the host part rather than the whole address keeps this correct for the scheme prefixes and
// port suffixes the fields accept, and an empty field is treated as "no opinion" so clearing one
// never hides a bootstrap that the other field still needs.
bool bootstrapPlaceholderNeeded(const QString& remoteDns, const QString& directDns)
{
    const auto isHostnameAddressed = [](const QString& address) {
        const QString trimmed = address.trimmed();
        if (trimmed.isEmpty()) {
            return false;
        }
        const QString host = DnsAddressParser::extractHost(trimmed);
        return !host.isEmpty() && host.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) != 0
               && !DnsHosts::isIpAddress(host);
    };
    return isHostnameAddressed(remoteDns) || isHostnameAddressed(directDns);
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

// One DNS address as the cores accept it: a bare host/IP with an optional
// port, or a scheme URL (https/tls/quic/...). The field may hold several,
// comma- or semicolon-separated, matching DnsAddressParser::splitDnsAddresses.
bool isValidDnsAddress(const QString& text)
{
    const QStringList addresses = DnsAddressParser::splitDnsAddresses(text);
    if (addresses.isEmpty()) {
        return false;
    }
    const QStringList schemes = {
        QStringLiteral("https"), QStringLiteral("http"), QStringLiteral("tls"),
        QStringLiteral("quic"), QStringLiteral("udp"), QStringLiteral("tcp"),
        QStringLiteral("dns"), QStringLiteral("h3")};
    for (const QString& address : addresses) {
        if (address.contains(QChar(' '))) {
            return false;
        }
        if (address.contains(QStringLiteral("://"))) {
            const QUrl url(address);
            if (!url.isValid() || !schemes.contains(url.scheme().toLower())
                || url.host().trimmed().isEmpty()
                || (url.port() != -1 && (url.port() < 1 || url.port() > 65535))) {
                return false;
            }
            continue;
        }
        if (address.contains(QChar('/')) || address.contains(QChar('?'))
            || address.contains(QChar('#')) || address.contains(QChar('@'))) {
            return false;
        }
        const QPair<QString, int> authority = DnsAddressParser::parseAuthority(address);
        if (authority.first.trimmed().isEmpty()
            || (authority.second != 0 && (authority.second < 1 || authority.second > 65535))) {
            return false;
        }
        // A colon that parseAuthority could not read as a port (host:abc)
        // leaves the whole text as the host; reject it unless it is IPv6.
        const QString host = authority.first;
        if (host.contains(QChar(':')) && !host.startsWith(QChar('['))
            && host.count(QChar(':')) < 2) {
            return false;
        }
    }
    return true;
}

bool isValidExpectedIpToken(const QString& token)
{
    const QString trimmed = token.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    if (trimmed.startsWith(QStringLiteral("geoip:"), Qt::CaseInsensitive)) {
        return !trimmed.mid(6).trimmed().isEmpty();
    }
    const int slash = trimmed.indexOf(QChar('/'));
    if (slash >= 0) {
        bool ok = false;
        const int prefix = trimmed.mid(slash + 1).toInt(&ok);
        const QHostAddress address(trimmed.left(slash));
        if (!ok || address.isNull()) {
            return false;
        }
        const int maxPrefix = address.protocol() == QAbstractSocket::IPv6Protocol ? 128 : 32;
        return prefix >= 0 && prefix <= maxPrefix;
    }
    return !QHostAddress(trimmed).isNull();
}

// Untouched fields keep their loaded bytes: trimming is an edit-time
// cleanup, not something opening Settings may do to a stored value.
QString preservedText(const QString& loaded, const QString& edited, bool hasLoaded)
{
    if (hasLoaded && edited.trimmed() == loaded.trimmed()) {
        return loaded;
    }
    return edited.trimmed();
}

void setComboValue(QComboBox* combo, const QString& value)
{
    const QString trimmed = value.trimmed();
    int index = combo->findData(trimmed);
    if (index < 0) {
        // Keep a value saved by another version instead of silently
        // replacing it with the first entry.
        combo->addItem(trimmed, trimmed);
        index = combo->count() - 1;
    }
    combo->setCurrentIndex(index);
}

} // namespace


DnsSettingsPageWidget::DnsSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void DnsSettingsPageWidget::setConfig(const Config& config)
{
    loadedDns_ = config.dns();
    hasLoadedDns_ = true;
    remoteDnsEdit_->setText(config.dns().remoteDns);
    directDnsEdit_->setText(config.dns().directDns);
    fakeIpCheck_->setChecked(config.dns().fakeIp);
    bootstrapDnsEdit_->setText(config.dns().bootstrapDns);
    proxyServerDnsEdit_->setText(config.dns().proxyServerDns);
    setComboValue(domainStrategyForFreedomCombo_, config.dns().domainStrategyForFreedom);
    setComboValue(domainStrategyForProxyCombo_, config.dns().domainStrategyForProxy);
    useSystemHostsCheck_->setChecked(config.dns().useSystemHosts);
    addCommonHostsCheck_->setChecked(config.dns().addCommonHosts);
    globalFakeIpCheck_->setChecked(config.dns().globalFakeIp);
    blockBindingQueryCheck_->setChecked(config.dns().blockBindingQuery);
    serveStaleCheck_->setChecked(config.dns().serveStale);
    parallelQueryCheck_->setChecked(config.dns().parallelQuery);
    directExpectedIpsEdit_->setText(config.dns().directExpectedIps);
    dnsHostsEdit_->setPlainText(config.dns().dnsHosts);
    updateFieldState();
}

void DnsSettingsPageWidget::applyToConfig(Config& config) const
{
    config.dns().remoteDns = preservedText(loadedDns_.remoteDns, remoteDnsEdit_->text(), hasLoadedDns_);
    config.dns().directDns = preservedText(loadedDns_.directDns, directDnsEdit_->text(), hasLoadedDns_);
    config.dns().fakeIp = fakeIpCheck_->isChecked();
    config.dns().bootstrapDns = preservedText(loadedDns_.bootstrapDns, bootstrapDnsEdit_->text(), hasLoadedDns_);
    config.dns().proxyServerDns = preservedText(loadedDns_.proxyServerDns, proxyServerDnsEdit_->text(), hasLoadedDns_);
    config.dns().domainStrategyForFreedom = preservedText(
        loadedDns_.domainStrategyForFreedom,
        domainStrategyForFreedomCombo_->currentData().toString(), hasLoadedDns_);
    config.dns().domainStrategyForProxy = preservedText(
        loadedDns_.domainStrategyForProxy,
        domainStrategyForProxyCombo_->currentData().toString(), hasLoadedDns_);
    config.dns().useSystemHosts = useSystemHostsCheck_->isChecked();
    config.dns().addCommonHosts = addCommonHostsCheck_->isChecked();
    config.dns().globalFakeIp = globalFakeIpCheck_->isChecked();
    config.dns().blockBindingQuery = blockBindingQueryCheck_->isChecked();
    config.dns().serveStale = serveStaleCheck_->isChecked();
    config.dns().parallelQuery = parallelQueryCheck_->isChecked();
    config.dns().directExpectedIps = preservedText(
        loadedDns_.directExpectedIps, directExpectedIpsEdit_->text(), hasLoadedDns_);
    config.dns().dnsHosts = preservedText(loadedDns_.dnsHosts, dnsHostsEdit_->toPlainText(), hasLoadedDns_);
}

bool DnsSettingsPageWidget::validate(QString* errorMessage)
{
    struct Field {
        QLineEdit* edit;
        QString label;
        bool advanced;
    };
    const QList<Field> fields = {
        {remoteDnsEdit_, tr("Remote DNS"), false},
        {directDnsEdit_, tr("Direct DNS"), false},
        {bootstrapDnsEdit_, tr("Bootstrap DNS"), true},
        {proxyServerDnsEdit_, tr("Proxy Server DNS"), true}};
    QWidget* firstInvalid = nullptr;
    QString firstError;
    bool firstAdvanced = false;
    for (const Field& field : fields) {
        const QString text = field.edit->text().trimmed();
        const bool valid = text.isEmpty() || isValidDnsAddress(text);
        markInvalid(field.edit, !valid);
        if (!valid && firstInvalid == nullptr) {
            firstInvalid = field.edit;
            firstAdvanced = field.advanced;
            firstError = tr(
                "%1 is not a valid DNS address. Use an IP/hostname, optionally with a "
                "port, or a URL such as https://1.1.1.1/dns-query or tls://1.1.1.1. "
                "Several addresses may be separated by commas.")
                             .arg(field.label);
        }
    }
    const QString expectedIps = directExpectedIpsEdit_->text().trimmed();
    QString badToken;
    if (!expectedIps.isEmpty()) {
        for (const QString& token : expectedIps.split(QChar(','))) {
            if (!isValidExpectedIpToken(token)) {
                badToken = token.trimmed();
                break;
            }
        }
    }
    markInvalid(directExpectedIpsEdit_, !badToken.isEmpty());
    if (!badToken.isEmpty() && firstInvalid == nullptr) {
        firstInvalid = directExpectedIpsEdit_;
        firstAdvanced = true;
        firstError = tr(
            "Direct Expected IPs entry \"%1\" is not valid. Use comma-separated IP "
            "addresses, CIDR ranges such as 1.2.3.0/24, or geoip: entries such as "
            "geoip:private - or leave it empty.")
                         .arg(badToken);
    }
    if (firstInvalid != nullptr) {
        // The field may sit in the collapsed section; open it so focus and
        // the invalid marking are actually visible.
        if (firstAdvanced && advancedSection_ != nullptr) {
            advancedSection_->setExpanded(true);
        }
        if (errorMessage != nullptr) {
            *errorMessage = firstError;
        }
        firstInvalid->setFocus();
        if (auto* edit = qobject_cast<QLineEdit*>(firstInvalid)) {
            edit->selectAll();
        }
        return false;
    }
    return true;
}

void DnsSettingsPageWidget::updateFieldState()
{
    const bool fakeIpEnabled = fakeIpCheck_ != nullptr && fakeIpCheck_->isChecked();
    if (globalFakeIpCheck_ != nullptr) {
        globalFakeIpCheck_->setEnabled(fakeIpEnabled);
    }
    if (globalFakeIpDisabledReason_ != nullptr) {
        globalFakeIpDisabledReason_->setVisible(!fakeIpEnabled);
    }
}

void DnsSettingsPageWidget::setupUi()
{
    auto* dnsLayout = new QFormLayout(this);
    dnsLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);

    remoteDnsEdit_ = new QLineEdit(this);
    remoteDnsEdit_->setObjectName(QStringLiteral("settingsRemoteDnsEdit"));
    remoteDnsEdit_->setPlaceholderText(QStringLiteral("https://1.1.1.1/dns-query"));
    remoteDnsEdit_->setToolTip(tr("Queried through the proxy. Used for domains that must not be resolved directly."));
    directDnsEdit_ = new QLineEdit(this);
    directDnsEdit_->setObjectName(QStringLiteral("settingsDirectDnsEdit"));
    directDnsEdit_->setPlaceholderText(QStringLiteral("https://223.5.5.5/dns-query"));
    directDnsEdit_->setToolTip(tr("Queried directly, without the proxy. Used for domains that resolve best locally."));
    fakeIpCheck_ = new QCheckBox(tr("Enable FakeIP"), this);
    fakeIpCheck_->setObjectName(QStringLiteral("dnsFakeIpCheck"));
    fakeIpCheck_->setToolTip(tr(
        "FakeIP answers with placeholder addresses and resolves the real address at the "
        "proxy, so routing can still see the domain name."));

    bootstrapDnsEdit_ = new QLineEdit(this);
    bootstrapDnsEdit_->setObjectName(QStringLiteral("settingsBootstrapDnsEdit"));
    bootstrapDnsEdit_->setPlaceholderText(QStringLiteral("https://223.5.5.5/dns-query"));
    bootstrapDnsEdit_->setToolTip(tr("Resolves the hostnames of the two servers above. Only needed when Remote DNS or Direct DNS is a hostname rather than an IP; leave empty when they are IP addresses."));

    proxyServerDnsEdit_ = new QLineEdit(this);
    proxyServerDnsEdit_->setObjectName(QStringLiteral("settingsProxyServerDnsEdit"));
    proxyServerDnsEdit_->setPlaceholderText(tr("Leave empty to use the direct DNS"));
    proxyServerDnsEdit_->setToolTip(tr("Resolves the proxy server's own hostname. Empty uses the direct DNS."));

    // Not editable: a typed value outside this list reaches a core verbatim
    // and is rejected or silently unmapped there (see domainStrategyOptions).
    const auto fillDomainStrategyCombo = [this](QComboBox* combo) {
        combo->setEditable(false);
        combo->addItem(tr("(empty - let the core decide)"), QString());
        for (const QString& option : domainStrategyOptions()) {
            combo->addItem(option, option);
        }
    };
    domainStrategyForFreedomCombo_ = new QComboBox(this);
    domainStrategyForFreedomCombo_->setObjectName(QStringLiteral("settingsDomainStrategyForFreedomCombo"));
    fillDomainStrategyCombo(domainStrategyForFreedomCombo_);
    domainStrategyForProxyCombo_ = new QComboBox(this);
    domainStrategyForProxyCombo_->setObjectName(QStringLiteral("settingsDomainStrategyForProxyCombo"));
    fillDomainStrategyCombo(domainStrategyForProxyCombo_);

    useSystemHostsCheck_ = new QCheckBox(tr("Use system hosts file"), this);
    useSystemHostsCheck_->setObjectName(QStringLiteral("settingsUseSystemHostsCheck"));
    addCommonHostsCheck_ = new QCheckBox(tr("Add common hosts (google, github, etc.)"), this);
    addCommonHostsCheck_->setObjectName(QStringLiteral("settingsAddCommonHostsCheck"));
    globalFakeIpCheck_ = new QCheckBox(tr("Global FakeIP"), this);
    globalFakeIpCheck_->setObjectName(QStringLiteral("dnsGlobalFakeIpCheck"));
    globalFakeIpCheck_->setToolTip(tr("Resolve every domain through FakeIP, not only proxied ones. Requires FakeIP above."));
    globalFakeIpDisabledReason_ = makeMutedNote(
        this,
        tr("Requires FakeIP above."),
        QStringLiteral("settingsGlobalFakeIpDisabledReason"));
    blockBindingQueryCheck_ = new QCheckBox(tr("Block binding query"), this);
    blockBindingQueryCheck_->setObjectName(QStringLiteral("settingsBlockBindingQueryCheck"));
    serveStaleCheck_ = new QCheckBox(tr("Serve stale DNS cache"), this);
    serveStaleCheck_->setObjectName(QStringLiteral("settingsServeStaleCheck"));
    parallelQueryCheck_ = new QCheckBox(tr("Parallel DNS query"), this);
    parallelQueryCheck_->setObjectName(QStringLiteral("settingsParallelQueryCheck"));
    directExpectedIpsEdit_ = new QLineEdit(this);
    directExpectedIpsEdit_->setObjectName(QStringLiteral("settingsDirectExpectedIpsEdit"));
    directExpectedIpsEdit_->setPlaceholderText(
        tr("Comma-separated IPs, CIDR or geoip: entries; empty = no expectation"));

    dnsHostsEdit_ = new QTextEdit(this);
    dnsHostsEdit_->setObjectName(QStringLiteral("settingsDnsHostsEdit"));
    dnsHostsEdit_->setTabChangesFocus(true);
    dnsHostsEdit_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    dnsHostsEdit_->setPlaceholderText(QStringLiteral("domain ip\nexample.com 1.2.3.4"));

    AppTheme::applyCompactFont({
        remoteDnsEdit_,
        directDnsEdit_,
        fakeIpCheck_,
        bootstrapDnsEdit_,
        proxyServerDnsEdit_,
        domainStrategyForFreedomCombo_,
        domainStrategyForProxyCombo_,
        useSystemHostsCheck_,
        addCommonHostsCheck_,
        globalFakeIpCheck_,
        blockBindingQueryCheck_,
        serveStaleCheck_,
        parallelQueryCheck_,
        directExpectedIpsEdit_,
        dnsHostsEdit_});
    AppTheme::capComboBoxWidth(domainStrategyForFreedomCombo_);
    AppTheme::capComboBoxWidth(domainStrategyForProxyCombo_);

    const auto addSpanning = [dnsLayout](QWidget* widget) {
        dnsLayout->setWidget(dnsLayout->rowCount(), QFormLayout::SpanningRole, widget);
    };
    dnsLayout->addRow(tr("Direct DNS"), directDnsEdit_);
    dnsLayout->addRow(tr("Remote DNS"), remoteDnsEdit_);
    addSpanning(fakeIpCheck_);
    addSpanning(makeMutedNote(
        this,
        tr("Leave a field empty to use the built-in default for that role."),
        QStringLiteral("settingsDnsEmptyNote")));

    advancedSection_ = new SettingsAdvancedSection(
        QStringLiteral("settingsDnsAdvancedSection"), this);
    QFormLayout* advancedForm = advancedSection_->formLayout();
    const auto addAdvancedSpanning = [advancedForm](QWidget* widget) {
        advancedForm->setWidget(advancedForm->rowCount(), QFormLayout::SpanningRole, widget);
    };
    advancedForm->addRow(tr("Bootstrap DNS"), bootstrapDnsEdit_);
    advancedForm->addRow(tr("Proxy Server DNS"), proxyServerDnsEdit_);
    advancedForm->addRow(tr("Domain strategy for direct connections"), domainStrategyForFreedomCombo_);
    advancedForm->addRow(tr("Domain strategy for proxied connections"), domainStrategyForProxyCombo_);
    addAdvancedSpanning(useSystemHostsCheck_);
    addAdvancedSpanning(addCommonHostsCheck_);
    addAdvancedSpanning(globalFakeIpCheck_);
    addAdvancedSpanning(globalFakeIpDisabledReason_);
    addAdvancedSpanning(blockBindingQueryCheck_);
    addAdvancedSpanning(serveStaleCheck_);
    addAdvancedSpanning(parallelQueryCheck_);
    advancedForm->addRow(tr("Direct Expected IPs"), directExpectedIpsEdit_);
    advancedForm->addRow(tr("DNS Hosts"), dnsHostsEdit_);
    addSpanning(advancedSection_);

    // Absorbs the form's leftover height so the rows keep their natural
    // pitch instead of the dialog's extra height spreading over the gaps.
    // It must be free to grow: pinning it to zero height left the form
    // layout nothing expanding to give the surplus to, and every row
    // stretched. When Advanced is open the hosts editor shares the
    // surplus with it.
    formFiller_ = new QWidget(this);
    formFiller_->setObjectName(QStringLiteral("settingsBottomFiller"));
    formFiller_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    formFiller_->setMinimumHeight(0);
    dnsLayout->setWidget(dnsLayout->rowCount(), QFormLayout::SpanningRole, formFiller_);

    connect(fakeIpCheck_, &QCheckBox::toggled, this, [this](bool) {
        updateFieldState();
    });

    // Bootstrap DNS is only reached when the two servers above are addressed by hostname, so
    // its hint says so rather than asking the user to guess: with the default IP addresses it
    // reports "not needed", and it asks for a value only once a hostname actually appears.
    const auto refreshBootstrapHint = [this]() {
        if (bootstrapDnsEdit_ == nullptr) {
            return;
        }
        bootstrapDnsEdit_->setPlaceholderText(
            bootstrapPlaceholderNeeded(remoteDnsEdit_->text(), directDnsEdit_->text())
                ? QStringLiteral("https://223.5.5.5/dns-query")
                : tr("Not needed - the servers above use IP addresses"));
    };
    connect(remoteDnsEdit_, &QLineEdit::textChanged, this, refreshBootstrapHint);
    connect(directDnsEdit_, &QLineEdit::textChanged, this, refreshBootstrapHint);
    for (QLineEdit* edit : {remoteDnsEdit_, directDnsEdit_, bootstrapDnsEdit_, proxyServerDnsEdit_, directExpectedIpsEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [edit]() {
            markInvalid(edit, false);
        });
    }
    refreshBootstrapHint();
    updateFieldState();
}
