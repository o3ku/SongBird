#include "ui/dialogs/TunSettingsPageWidget.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFont>
#include <QLabel>
#include <QLineEdit>
#include <QPair>
#include <QPalette>
#include <QSizePolicy>
#include <QPlainTextEdit>
#include <QStringList>
#include <QSpinBox>

#include "common/TunRouteExclusion.h"
#include "ui/dialogs/SettingsAdvancedSection.h"
#include "ui/theme/AppTheme.h"

namespace {

// Stored value -> plain-language label. The value is what the core reads;
// the label is what the user has to choose between.
QList<QPair<QString, QString>> tunRoutingPolicyOptions()
{
    return {
        {QStringLiteral("rule"), TunSettingsPageWidget::tr("Follow the routing rules (rule)")},
        {QStringLiteral("direct"), TunSettingsPageWidget::tr("Send directly (direct)")},
        {QStringLiteral("unreachable"), TunSettingsPageWidget::tr("Report unreachable (unreachable)")},
        {QStringLiteral("drop"), TunSettingsPageWidget::tr("Drop silently (drop)")},
        {QStringLiteral("reply"), TunSettingsPageWidget::tr("Reply locally (reply)")}};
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

// Editable combo with labelled known values: a known value reads back from
// its data, anything typed (or saved by another version) reads back verbatim.
QString comboValue(const QComboBox* combo)
{
    if (combo == nullptr) {
        return QString();
    }
    const int index = combo->currentIndex();
    if (index >= 0 && combo->currentText() == combo->itemText(index)) {
        return combo->itemData(index).toString().trimmed();
    }
    return combo->currentText().trimmed();
}

void setComboValue(QComboBox* combo, const QString& value)
{
    const QString trimmed = value.trimmed();
    const int index = combo->findData(trimmed);
    if (index >= 0) {
        combo->setCurrentIndex(index);
    } else {
        combo->setCurrentText(trimmed);
    }
}

} // namespace

QString TunSettingsPageWidget::udpRoutingHintText(const QString& policy)
{
    const QString normalized = policy.trimmed().toLower();
    // One literal per sentence, on one line: the localization guard matches a translated call
    // around a single string, and a sentence split across adjacent literals reads to it as
    // three untranslated fragments. The translator sees the same sentence either way.
    if (normalized == QLatin1String("direct")) {
        return QCoreApplication::translate(
            "TunSettingsPageWidget",
            "UDP bypasses the proxy: WebRTC and QUIC use your real public address, so a site can read your actual location even while TUN is on. Choose \"rule\" unless the node cannot relay UDP.");
    }
    if (normalized == QLatin1String("rule")) {
        return QCoreApplication::translate(
            "TunSettingsPageWidget",
            "UDP follows the routing rules. This is the only policy that keeps your real address private while TUN is enabled.");
    }
    if (normalized == QLatin1String("drop") || normalized == QLatin1String("unreachable")) {
        return QCoreApplication::translate(
            "TunSettingsPageWidget",
            "UDP other than DNS is blocked: voice calls, games and QUIC will fail.");
    }
    return QString();
}

TunSettingsPageWidget::TunSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
    updateFieldState();
}

void TunSettingsPageWidget::setConfig(const Config& config)
{
    loadedTun_ = config.tun().tunModeItem;
    hasLoadedTun_ = true;
    const TunModeItem& tun = config.tun().tunModeItem;
    tunEnableCheck_->setChecked(tun.enableTun);
    tunAutoRouteCheck_->setChecked(tun.autoRoute);
    tunStrictRouteCheck_->setChecked(tun.strictRoute);
    // 0 is Auto and stays 0: the cores substitute their default (9000) for
    // it. Rewriting it to 9000 here would turn "let the core decide" into a
    // pinned value the user never chose.
    tunMtuSpin_->setValue(tun.mtu > 0 ? tun.mtu : 0);
    tunStackCombo_->setCurrentText(tun.stack.isEmpty() ? QStringLiteral("system") : tun.stack);
    tunEnableIPv6AddressCheck_->setChecked(tun.enableIPv6Address);
    setComboValue(tunIcmpRoutingCombo_, tun.icmpRouting);
    setComboValue(tunUdpRoutingCombo_, tun.udpRouting);
    tunRouteExcludeEdit_->setPlainText(tun.routeExcludeAddress.join(QLatin1Char('\n')));
    updateFieldState();
    refreshRouteExcludeWarning();
    updateUdpRoutingHint();
}

void TunSettingsPageWidget::applyToConfig(Config& config) const
{
    TunModeItem& tun = config.tun().tunModeItem;
    tun.enableTun = tunEnableCheck_->isChecked();
    tun.autoRoute = tunAutoRouteCheck_->isChecked();
    tun.strictRoute = tunStrictRouteCheck_->isChecked();
    tun.mtu = tunMtuSpin_->value();
    const QString stack = tunStackCombo_->currentText().trimmed();
    // An empty stored stack displays as "system"; writing that back would
    // pin a value the user never chose.
    tun.stack = hasLoadedTun_ && loadedTun_.stack.trimmed().isEmpty()
            && stack == QStringLiteral("system")
        ? loadedTun_.stack
        : stack;
    tun.enableIPv6Address = tunEnableIPv6AddressCheck_->isChecked();
    tun.icmpRouting = comboValue(tunIcmpRoutingCombo_);
    tun.udpRouting = comboValue(tunUdpRoutingCombo_);
    // Invalid entries are reported inline while editing and dropped here, so a
    // typo can never reach the core and make it refuse the whole config.
    const QStringList normalizedExclude = TunRouteExclusion::normalizedCidrList(
        TunRouteExclusion::splitEntries(tunRouteExcludeEdit_->toPlainText()));
    tun.routeExcludeAddress = hasLoadedTun_
            && normalizedExclude
                == TunRouteExclusion::normalizedCidrList(loadedTun_.routeExcludeAddress)
        ? loadedTun_.routeExcludeAddress
        : normalizedExclude;
}

bool TunSettingsPageWidget::validate(QString* errorMessage)
{
    const int mtu = tunMtuSpin_->value();
    const bool mtuValid = mtu == 0 || (mtu >= 576 && mtu <= 9000);
    markInvalid(tunMtuSpin_, !mtuValid);
    if (!mtuValid) {
        if (errorMessage != nullptr) {
            *errorMessage = tr(
                "MTU must be Auto (0) or between 576 and 9000. Values below 576 cannot "
                "carry ordinary packets, and values above 9000 exceed what TUN adapters "
                "accept.");
        }
        if (advancedSection_ != nullptr) {
            advancedSection_->setExpanded(true);
        }
        tunMtuSpin_->setFocus();
        tunMtuSpin_->selectAll();
        return false;
    }
    // Route-exclude typos do not block saving: they are flagged inline and
    // dropped in applyToConfig(), per the upstream design.
    return true;
}

bool TunSettingsPageWidget::tunEnabled() const
{
    return tunEnableCheck_ != nullptr && tunEnableCheck_->isChecked();
}

void TunSettingsPageWidget::setupUi()
{
    auto* tunLayout = new QFormLayout(this);
    tunLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);

    tunEnableCheck_ = new QCheckBox(tr("Enable TUN mode (requires admin privileges)"), this);
    tunEnableCheck_->setObjectName(QStringLiteral("settingsTunEnableCheck"));
    tunAutoRouteCheck_ = new QCheckBox(tr("Send all traffic through the TUN adapter (auto route)"), this);
    tunAutoRouteCheck_->setObjectName(QStringLiteral("settingsTunAutoRouteCheck"));
    tunStrictRouteCheck_ = new QCheckBox(tr("Block traffic that would bypass TUN (strict route)"), this);
    tunStrictRouteCheck_->setObjectName(QStringLiteral("settingsTunStrictRouteCheck"));

    tunMtuSpin_ = new QSpinBox(this);
    tunMtuSpin_->setObjectName(QStringLiteral("settingsTunMtuSpin"));
    tunMtuSpin_->setRange(0, 9000);
    tunMtuSpin_->setSpecialValueText(tr("Auto (core default)"));
    tunMtuSpin_->setToolTip(tr(
        "Largest packet size on the TUN adapter. Auto lets the core choose (currently "
        "9000). Most networks work best at 1280-1500; change this only if you know the "
        "path MTU."));
    connect(tunMtuSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this]() {
        markInvalid(tunMtuSpin_, false);
    });

    tunStackCombo_ = new QComboBox(this);
    tunStackCombo_->setObjectName(QStringLiteral("settingsTunStackCombo"));
    tunStackCombo_->addItems({
        QStringLiteral("system"),
        QStringLiteral("gvisor"),
        QStringLiteral("mixed")
    });

    tunEnableIPv6AddressCheck_ = new QCheckBox(tr("Enable IPv6 address"), this);
    tunEnableIPv6AddressCheck_->setObjectName(QStringLiteral("settingsTunEnableIPv6AddressCheck"));
    const auto fillRoutingCombo = [this](QComboBox* combo) {
        combo->setEditable(true);
        combo->addItem(tr("(empty - core default)"), QString());
        for (const auto& option : tunRoutingPolicyOptions()) {
            combo->addItem(option.second, option.first);
        }
    };
    tunIcmpRoutingCombo_ = new QComboBox(this);
    tunIcmpRoutingCombo_->setObjectName(QStringLiteral("settingsTunIcmpRoutingCombo"));
    fillRoutingCombo(tunIcmpRoutingCombo_);
    tunIcmpRoutingCombo_->setToolTip(tr(
        "How ping (ICMP) traffic arriving on the TUN adapter is handled."));
    tunUdpRoutingCombo_ = new QComboBox(this);
    tunUdpRoutingCombo_->setObjectName(QStringLiteral("settingsTunUdpRoutingCombo"));
    fillRoutingCombo(tunUdpRoutingCombo_);
    tunUdpRoutingCombo_->setToolTip(tr(
        "How UDP traffic arriving on the TUN adapter is handled."));

    tunRouteExcludeLabel_ = new QLabel(tr("Exclude subnets from TUN (one CIDR per line):"), this);
    tunRouteExcludeLabel_->setObjectName(QStringLiteral("settingsTunRouteExcludeLabel"));
    tunRouteExcludeEdit_ = new QPlainTextEdit(this);
    tunRouteExcludeEdit_->setObjectName(QStringLiteral("settingsTunRouteExcludeEdit"));
    tunRouteExcludeEdit_->setTabChangesFocus(true);
    tunRouteExcludeEdit_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Placeholder only: nothing is excluded until the user types it, because an
    // excluded subnet also escapes DNS hijacking and strict_route.
    tunRouteExcludeEdit_->setPlaceholderText(
        QStringLiteral("192.168.0.0/16\n172.16.0.0/12\n10.0.0.0/8"));
    {
        const QFontMetrics metrics(tunRouteExcludeEdit_->font());
        tunRouteExcludeEdit_->setFixedHeight(metrics.lineSpacing() * 4 + 12);
    }
    tunRouteExcludeHintLabel_ = new QLabel(
        tr("IPv4/IPv6 CIDR only, e.g. 192.168.0.0/16 or fd00::/8. Applies only with auto route. "
           "DNS queries to excluded subnets are no longer hijacked; if you use a VPN (10.x / 100.64.x), "
           "narrow the subnets as needed."),
        this);
    tunRouteExcludeHintLabel_->setObjectName(QStringLiteral("settingsTunRouteExcludeHintLabel"));
    tunRouteExcludeHintLabel_->setWordWrap(true);
    tunRouteExcludeWarningLabel_ = new QLabel(this);
    tunRouteExcludeWarningLabel_->setObjectName(QStringLiteral("settingsTunRouteExcludeWarningLabel"));
    tunRouteExcludeWarningLabel_->setWordWrap(true);
    tunRouteExcludeWarningLabel_->setVisible(false);

    AppTheme::applyCompactFont({
        tunEnableCheck_,
        tunAutoRouteCheck_,
        tunStrictRouteCheck_,
        tunMtuSpin_,
        tunStackCombo_,
        tunEnableIPv6AddressCheck_,
        tunIcmpRoutingCombo_,
        tunUdpRoutingCombo_,
        tunRouteExcludeLabel_,
        tunRouteExcludeEdit_,
        tunRouteExcludeHintLabel_,
        tunRouteExcludeWarningLabel_});
    AppTheme::capSpinBoxWidth(tunMtuSpin_);
    AppTheme::capComboBoxWidth(tunStackCombo_);
    AppTheme::capComboBoxWidth(tunIcmpRoutingCombo_);
    AppTheme::capComboBoxWidth(tunUdpRoutingCombo_);

    const auto addSpanning = [tunLayout](QWidget* widget) {
        tunLayout->setWidget(tunLayout->rowCount(), QFormLayout::SpanningRole, widget);
    };
    addSpanning(tunEnableCheck_);
    tunDisabledReason_ = makeMutedNote(
        this,
        tr("Turn on TUN mode above to change the options below."),
        QStringLiteral("settingsTunDisabledReason"));
    addSpanning(tunDisabledReason_);
    // Right under the enable checkbox: the exclusion list is the one TUN
    // option a first-time user may actually need (LAN / VPN subnets).
    addSpanning(tunRouteExcludeLabel_);
    addSpanning(tunRouteExcludeEdit_);
    addSpanning(tunRouteExcludeHintLabel_);
    addSpanning(tunRouteExcludeWarningLabel_);

    advancedSection_ = new SettingsAdvancedSection(
        QStringLiteral("settingsTunAdvancedSection"), this);
    QFormLayout* advancedForm = advancedSection_->formLayout();
    const auto addAdvancedSpanning = [advancedForm](QWidget* widget) {
        advancedForm->setWidget(advancedForm->rowCount(), QFormLayout::SpanningRole, widget);
    };
    addAdvancedSpanning(tunAutoRouteCheck_);
    addAdvancedSpanning(tunStrictRouteCheck_);
    addAdvancedSpanning(tunEnableIPv6AddressCheck_);
    advancedForm->addRow(tr("MTU"), tunMtuSpin_);
    addAdvancedSpanning(makeMutedNote(
        this,
        tr("Auto lets the core choose (currently 9000). Leave it on Auto unless you know "
           "the path MTU."),
        QStringLiteral("settingsTunMtuNote")));
    advancedForm->addRow(tr("Network stack"), tunStackCombo_);
    addAdvancedSpanning(makeMutedNote(
        this,
        tr("System uses the operating system's network stack; gVisor is a user-space "
           "stack that can help when the system stack misbehaves; mixed combines both. "
           "Leave it on system unless you have a reason to change it."),
        QStringLiteral("settingsTunStackNote")));
    advancedForm->addRow(tr("Ping (ICMP) handling"), tunIcmpRoutingCombo_);
    advancedForm->addRow(tr("UDP handling"), tunUdpRoutingCombo_);
    tunUdpRoutingHint_ = new QLabel(this);
    tunUdpRoutingHint_->setObjectName(QStringLiteral("settingsTunUdpRoutingHint"));
    tunUdpRoutingHint_->setWordWrap(true);
    AppTheme::applyCompactFont(tunUdpRoutingHint_);
    addAdvancedSpanning(tunUdpRoutingHint_);
    addSpanning(advancedSection_);

    // Absorbs the form's leftover height (the dialog is as tall as its
    // tallest page) so the rows keep their natural pitch instead of
    // stretching to fill the page.
    auto* formFiller = new QWidget(this);
    formFiller->setObjectName(QStringLiteral("settingsTunBottomFiller"));
    formFiller->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    formFiller->setMinimumHeight(0);
    tunLayout->setWidget(tunLayout->rowCount(), QFormLayout::SpanningRole, formFiller);

    connect(tunEnableCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
        updateFieldState();
        emit tunEnabledChanged(enabled);
    });
    connect(tunAutoRouteCheck_, &QCheckBox::toggled, this, [this]() {
        updateFieldState();
    });
    connect(tunRouteExcludeEdit_, &QPlainTextEdit::textChanged, this, [this]() {
        refreshRouteExcludeWarning();
    });
    connect(tunUdpRoutingCombo_, &QComboBox::currentTextChanged, this, [this](const QString&) {
        updateUdpRoutingHint();
    });
    updateUdpRoutingHint();
}

void TunSettingsPageWidget::refreshRouteExcludeWarning()
{
    if (tunRouteExcludeEdit_ == nullptr || tunRouteExcludeWarningLabel_ == nullptr) {
        return;
    }
    const QStringList invalid = TunRouteExclusion::invalidEntries(tunRouteExcludeEdit_->toPlainText());
    if (invalid.isEmpty()) {
        tunRouteExcludeWarningLabel_->clear();
        tunRouteExcludeWarningLabel_->setVisible(false);
        return;
    }
    tunRouteExcludeWarningLabel_->setStyleSheet(
        QStringLiteral("color: %1;").arg(AppTheme::warningColor()));
    tunRouteExcludeWarningLabel_->setText(
        tr("These entries are not valid CIDRs and will be ignored:")
        + QLatin1Char(' ') + invalid.join(QStringLiteral(", ")));
    tunRouteExcludeWarningLabel_->setVisible(true);
}

void TunSettingsPageWidget::updateFieldState()
{
    const bool tunEnabled = tunEnableCheck_ != nullptr && tunEnableCheck_->isChecked();
    if (tunAutoRouteCheck_ != nullptr) {
        tunAutoRouteCheck_->setEnabled(tunEnabled);
    }
    if (tunStrictRouteCheck_ != nullptr) {
        tunStrictRouteCheck_->setEnabled(tunEnabled);
    }
    if (tunMtuSpin_ != nullptr) {
        tunMtuSpin_->setEnabled(tunEnabled);
    }
    if (tunStackCombo_ != nullptr) {
        tunStackCombo_->setEnabled(tunEnabled);
    }
    if (tunEnableIPv6AddressCheck_ != nullptr) {
        tunEnableIPv6AddressCheck_->setEnabled(tunEnabled);
    }
    if (tunIcmpRoutingCombo_ != nullptr) {
        tunIcmpRoutingCombo_->setEnabled(tunEnabled);
    }
    if (tunUdpRoutingCombo_ != nullptr) {
        tunUdpRoutingCombo_->setEnabled(tunEnabled);
    }
    if (tunDisabledReason_ != nullptr) {
        tunDisabledReason_->setVisible(!tunEnabled);
    }
    if (tunUdpRoutingHint_ != nullptr) {
        tunUdpRoutingHint_->setVisible(tunEnabled && !tunUdpRoutingHint_->text().isEmpty());
    }
    const bool routeExcludeEnabled =
        tunEnabled && tunAutoRouteCheck_ != nullptr && tunAutoRouteCheck_->isChecked();
    for (QWidget* widget : {static_cast<QWidget*>(tunRouteExcludeLabel_),
                            static_cast<QWidget*>(tunRouteExcludeEdit_),
                            static_cast<QWidget*>(tunRouteExcludeHintLabel_)}) {
        if (widget != nullptr) {
            widget->setEnabled(routeExcludeEnabled);
        }
    }
}

void TunSettingsPageWidget::updateUdpRoutingHint()
{
    if (tunUdpRoutingHint_ == nullptr || tunUdpRoutingCombo_ == nullptr) {
        return;
    }

    // The combo shows a plain-language label; the hint keys off the stored
    // value behind it (comboValue), not the label text.
    const QString policy = comboValue(tunUdpRoutingCombo_);
    tunUdpRoutingHint_->setText(udpRoutingHintText(policy));

    // The leaking policy is the one that must not read as an ordinary footnote. Colours come
    // from AppTheme (the palette owns every literal) and are re-applied on each change, so a
    // theme switch that rebuilds the dialog lands on the right one.
    const bool leaks = policy.compare(QLatin1String("direct"), Qt::CaseInsensitive) == 0;
    QPalette hintPalette = tunUdpRoutingHint_->palette();
    hintPalette.setColor(
        QPalette::WindowText,
        QColor(leaks ? AppTheme::warningColor() : AppTheme::mutedTextColor()));
    tunUdpRoutingHint_->setPalette(hintPalette);

    const bool tunEnabled = tunEnableCheck_ != nullptr && tunEnableCheck_->isChecked();
    tunUdpRoutingHint_->setVisible(tunEnabled && !tunUdpRoutingHint_->text().isEmpty());
}
