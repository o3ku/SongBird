#include "ui/dialogs/TunSettingsPageWidget.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFormLayout>
#include <QFont>
#include <QPair>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QStringList>
#include <QSpinBox>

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

TunSettingsPageWidget::TunSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
    updateFieldState();
}

void TunSettingsPageWidget::setConfig(const Config& config)
{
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
    updateFieldState();
}

void TunSettingsPageWidget::applyToConfig(Config& config) const
{
    TunModeItem& tun = config.tun().tunModeItem;
    tun.enableTun = tunEnableCheck_->isChecked();
    tun.autoRoute = tunAutoRouteCheck_->isChecked();
    tun.strictRoute = tunStrictRouteCheck_->isChecked();
    tun.mtu = tunMtuSpin_->value();
    tun.stack = tunStackCombo_->currentText().trimmed();
    tun.enableIPv6Address = tunEnableIPv6AddressCheck_->isChecked();
    tun.icmpRouting = comboValue(tunIcmpRoutingCombo_);
    tun.udpRouting = comboValue(tunUdpRoutingCombo_);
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
        tunMtuSpin_->setFocus();
        tunMtuSpin_->selectAll();
        return false;
    }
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

    AppTheme::applyCompactFont({
        tunEnableCheck_,
        tunAutoRouteCheck_,
        tunStrictRouteCheck_,
        tunMtuSpin_,
        tunStackCombo_,
        tunEnableIPv6AddressCheck_,
        tunIcmpRoutingCombo_,
        tunUdpRoutingCombo_});

    const auto addSpanning = [tunLayout](QWidget* widget) {
        tunLayout->setWidget(tunLayout->rowCount(), QFormLayout::SpanningRole, widget);
    };
    addSpanning(makeSectionTitle(this, tr("TUN Mode"), QStringLiteral("settingsTunModeTitle")));
    addSpanning(tunEnableCheck_);
    tunDisabledReason_ = makeMutedNote(
        this,
        tr("Turn on TUN mode above to change the options below."),
        QStringLiteral("settingsTunDisabledReason"));
    addSpanning(tunDisabledReason_);
    addSpanning(tunAutoRouteCheck_);
    addSpanning(tunStrictRouteCheck_);
    addSpanning(tunEnableIPv6AddressCheck_);
    addSpanning(makeSectionTitle(this, tr("Advanced"), QStringLiteral("settingsTunAdvancedTitle")));
    tunLayout->addRow(tr("MTU"), tunMtuSpin_);
    addSpanning(makeMutedNote(
        this,
        tr("Auto lets the core choose (currently 9000). Leave it on Auto unless you know "
           "the path MTU."),
        QStringLiteral("settingsTunMtuNote")));
    tunLayout->addRow(tr("Network stack"), tunStackCombo_);
    addSpanning(makeMutedNote(
        this,
        tr("System uses the operating system's network stack; gVisor is a user-space "
           "stack that can help when the system stack misbehaves; mixed combines both. "
           "Leave it on system unless you have a reason to change it."),
        QStringLiteral("settingsTunStackNote")));
    tunLayout->addRow(tr("Ping (ICMP) handling"), tunIcmpRoutingCombo_);
    tunLayout->addRow(tr("UDP handling"), tunUdpRoutingCombo_);

    connect(tunEnableCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
        updateFieldState();
        emit tunEnabledChanged(enabled);
    });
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
}
