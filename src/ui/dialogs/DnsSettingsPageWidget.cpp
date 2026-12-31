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
#include <QTextEdit>
#include <QUrl>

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
    remoteDnsEdit_->setText(config.dns().remoteDns);
    directDnsEdit_->setText(config.dns().directDns);
    bootstrapDnsEdit_->setText(config.dns().bootstrapDns);
    setComboValue(domainStrategyForFreedomCombo_, config.dns().domainStrategyForFreedom);
    setComboValue(domainStrategyForProxyCombo_, config.dns().domainStrategyForProxy);
    useSystemHostsCheck_->setChecked(config.dns().useSystemHosts);
    addCommonHostsCheck_->setChecked(config.dns().addCommonHosts);
    fakeIpCheck_->setChecked(config.dns().fakeIp);
    dnsHostsEdit_->setPlainText(config.dns().dnsHosts);
}

void DnsSettingsPageWidget::applyToConfig(Config& config) const
{
    config.dns().remoteDns = remoteDnsEdit_->text().trimmed();
    config.dns().directDns = directDnsEdit_->text().trimmed();
    config.dns().bootstrapDns = bootstrapDnsEdit_->text().trimmed();
    config.dns().domainStrategyForFreedom =
        domainStrategyForFreedomCombo_->currentData().toString().trimmed();
    config.dns().domainStrategyForProxy =
        domainStrategyForProxyCombo_->currentData().toString().trimmed();
    config.dns().useSystemHosts = useSystemHostsCheck_->isChecked();
    config.dns().addCommonHosts = addCommonHostsCheck_->isChecked();
    config.dns().fakeIp = fakeIpCheck_->isChecked();
    config.dns().dnsHosts = dnsHostsEdit_->toPlainText().trimmed();
}

bool DnsSettingsPageWidget::validate(QString* errorMessage)
{
    struct Field {
        QLineEdit* edit;
        QString label;
    };
    const QList<Field> fields = {
        {remoteDnsEdit_, tr("Remote DNS")},
        {directDnsEdit_, tr("Direct DNS")},
        {bootstrapDnsEdit_, tr("Bootstrap DNS")}};
    QWidget* firstInvalid = nullptr;
    QString firstError;
    for (const Field& field : fields) {
        const QString text = field.edit->text().trimmed();
        const bool valid = text.isEmpty() || isValidDnsAddress(text);
        markInvalid(field.edit, !valid);
        if (!valid && firstInvalid == nullptr) {
            firstInvalid = field.edit;
            firstError = tr(
                "%1 is not a valid DNS address. Use an IP/hostname, optionally with a "
                "port, or a URL such as https://1.1.1.1/dns-query or tls://1.1.1.1. "
                "Several addresses may be separated by commas.")
                             .arg(field.label);
        }
    }
    if (firstInvalid != nullptr) {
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

void DnsSettingsPageWidget::setupUi()
{
    auto* dnsLayout = new QFormLayout(this);
    dnsLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);

    remoteDnsEdit_ = new QLineEdit(this);
    remoteDnsEdit_->setObjectName(QStringLiteral("settingsRemoteDnsEdit"));
    remoteDnsEdit_->setPlaceholderText(QStringLiteral("https://1.1.1.1/dns-query"));
    // The three addresses are not three interchangeable servers: Remote is queried through the
    // proxy, Direct outside it, and Bootstrap exists only to name the two above when their
    // address is a hostname. The tooltips carry that so the page does not have to.
    remoteDnsEdit_->setToolTip(tr("Queried through the proxy. Used for domains that must not be resolved directly."));
    directDnsEdit_ = new QLineEdit(this);
    directDnsEdit_->setObjectName(QStringLiteral("settingsDirectDnsEdit"));
    directDnsEdit_->setPlaceholderText(QStringLiteral("https://223.5.5.5/dns-query"));
    directDnsEdit_->setToolTip(tr("Queried directly, without the proxy. Used for domains that resolve best locally."));

    bootstrapDnsEdit_ = new QLineEdit(this);
    bootstrapDnsEdit_->setObjectName(QStringLiteral("settingsBootstrapDnsEdit"));
    bootstrapDnsEdit_->setPlaceholderText(QStringLiteral("https://223.5.5.5/dns-query"));
    bootstrapDnsEdit_->setToolTip(tr("Resolves the hostnames of the two servers above. Only needed when Remote DNS or Direct DNS is a hostname rather than an IP; leave empty when they are IP addresses."));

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
    fakeIpCheck_ = new QCheckBox(tr("Enable FakeIP"), this);
    fakeIpCheck_->setObjectName(QStringLiteral("dnsFakeIpCheck"));

    dnsHostsEdit_ = new QTextEdit(this);
    dnsHostsEdit_->setObjectName(QStringLiteral("settingsDnsHostsEdit"));
    dnsHostsEdit_->setTabChangesFocus(true);
    dnsHostsEdit_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    dnsHostsEdit_->setPlaceholderText(QStringLiteral("domain ip\nexample.com 1.2.3.4"));
    AppTheme::applyCompactFont({
        remoteDnsEdit_,
        directDnsEdit_,
        bootstrapDnsEdit_,
        domainStrategyForFreedomCombo_,
        domainStrategyForProxyCombo_,
        useSystemHostsCheck_,
        addCommonHostsCheck_,
        fakeIpCheck_,
        dnsHostsEdit_});
    AppTheme::capComboBoxWidth(domainStrategyForFreedomCombo_);
    AppTheme::capComboBoxWidth(domainStrategyForProxyCombo_);

    const auto addSpanning = [dnsLayout](QWidget* widget) {
        dnsLayout->setWidget(dnsLayout->rowCount(), QFormLayout::SpanningRole, widget);
    };
    addSpanning(makeSectionTitle(this, tr("DNS Servers"), QStringLiteral("settingsDnsServersTitle")));
    dnsLayout->addRow(tr("Remote DNS"), remoteDnsEdit_);
    dnsLayout->addRow(tr("Direct DNS"), directDnsEdit_);
    dnsLayout->addRow(tr("Bootstrap DNS"), bootstrapDnsEdit_);
    addSpanning(makeMutedNote(
        this,
        tr("Leave a field empty to use the built-in default for that role."),
        QStringLiteral("settingsDnsEmptyNote")));
    addSpanning(makeSectionTitle(
        this, tr("Address Family"), QStringLiteral("settingsDnsStrategyTitle")));
    dnsLayout->addRow(tr("Domain strategy for direct connections"), domainStrategyForFreedomCombo_);
    dnsLayout->addRow(tr("Domain strategy for proxied connections"), domainStrategyForProxyCombo_);
    addSpanning(makeSectionTitle(
        this, tr("Hosts and FakeIP"), QStringLiteral("settingsDnsHostsTitle")));
    addSpanning(useSystemHostsCheck_);
    addSpanning(addCommonHostsCheck_);
    addSpanning(fakeIpCheck_);
    addSpanning(makeMutedNote(
        this,
        tr("FakeIP answers with placeholder addresses and resolves the real address at the "
           "proxy, so routing can still see the domain name."),
        QStringLiteral("settingsDnsFakeIpNote")));
    dnsLayout->addRow(tr("DNS Hosts"), dnsHostsEdit_);
    // The hosts box used to be capped at 120px, and QFormLayout spends a row's surplus height on
    // its resizable rows, so the leftover went into the gaps between rows instead of anywhere
    // useful: this page read 35-37px between rows while General and TUN read 24-26px, and the
    // extra space vanished. Letting the box expand vertically takes that slack itself, which
    // restores the 24-26px rhythm and gives the hosts text somewhere to go at the same time.
    // QFormLayout has no addStretch, so the row after it is a zero-height spacer that keeps the
    // dialog's height from growing further once the box has absorbed the slack.
    formFiller_ = new QWidget(this);
    formFiller_->setObjectName(QStringLiteral("settingsBottomFiller"));
    formFiller_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    formFiller_->setFixedHeight(0);
    dnsLayout->setWidget(dnsLayout->rowCount(), QFormLayout::SpanningRole, formFiller_);

    // The sing-box-only "Global FakeIP" moved to the Core page with the rest of the
    // sing-box settings, so that page needs to follow this checkbox.
    connect(fakeIpCheck_, &QCheckBox::toggled, this, &DnsSettingsPageWidget::fakeIpEnabledChanged);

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
    for (QLineEdit* edit : {remoteDnsEdit_, directDnsEdit_, bootstrapDnsEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [edit]() {
            markInvalid(edit, false);
        });
    }
    refreshBootstrapHint();
}
