#include "ui/dialogs/RoutingSettingsPageWidget.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QColor>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QTabWidget>
#include <QTextEdit>

#include "common/RoutingValuePattern.h"
#include "ui/theme/AppTheme.h"
#include "ui/dialogs/RoutingBaseRouteCard.h"
#include "ui/dialogs/RoutingCustomRuleSupport.h"
#include "domain/models/RoutingProfiles.h"

namespace {

void clearLayout(QLayout* layout)
{
    if (layout == nullptr) {
        return;
    }

    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            // hide() first: the widget stays alive until DeferredDelete runs,
            // and without hiding it would still paint at its old geometry
            // while the replacement cards are already visible.
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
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

// Protocol names either core can match on. tcp/udp are the network names the
// placeholder has always suggested; the rest are the sniffed protocols
// sing-box and Xray accept in a routing rule.
bool isKnownProtocol(const QString& value)
{
    static const QStringList known = {
        QStringLiteral("tcp"), QStringLiteral("udp"), QStringLiteral("http"),
        QStringLiteral("tls"), QStringLiteral("quic"), QStringLiteral("dns"),
        QStringLiteral("stun"), QStringLiteral("dtls"), QStringLiteral("ssh"),
        QStringLiteral("rdp"), QStringLiteral("ntp"), QStringLiteral("bittorrent")};
    return known.contains(value.trimmed().toLower());
}

// "443", "53, 443" or "8000-9000"; every number a real port, ranges ascending.
bool isValidPortList(const QString& text)
{
    const QStringList tokens = text.split(QChar(','), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) {
        return false;
    }
    for (const QString& token : tokens) {
        const QString trimmed = token.trimmed();
        const QStringList bounds = trimmed.split(QChar('-'));
        if (bounds.size() > 2) {
            return false;
        }
        int previous = 0;
        for (const QString& bound : bounds) {
            bool ok = false;
            const int port = bound.trimmed().toInt(&ok);
            if (!ok || port < 1 || port > 65535 || port < previous) {
                return false;
            }
            previous = port;
        }
    }
    return true;
}

} // namespace

RoutingSettingsPageWidget::RoutingSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void RoutingSettingsPageWidget::setConfig(const Config& config)
{
    routingItems_ = RoutingProfiles::routingItems(config.collection());
    reloadRoutingPresentation(findInitialRouteIndex(routingItems_, config.collection().routingModeId));
    loadRoutingCustomRules(config.collection().routingCustomRules);
    selectRoutingCustomRuleTab(config.ui().settingsRoutingRuleTabKey);
    updateRoutingActionState();
    updateRoutingValueWarnings();
}

QList<RoutingItem> RoutingSettingsPageWidget::routingItems() const
{
    return collectRoutingItems();
}

QList<RoutingRule> RoutingSettingsPageWidget::routingCustomRules() const
{
    return collectRoutingCustomRules();
}

QString RoutingSettingsPageWidget::settingsRoutingRuleTabKey() const
{
    return selectedRoutingCustomRuleTabKey();
}

bool RoutingSettingsPageWidget::validate(QString* errorMessage)
{
    QWidget* firstInvalid = nullptr;
    QString firstTabKey;
    QString firstError;
    for (const QString& action : RoutingCustomRuleSupport::actionOrder()) {
        const CustomRuleEditors editors = customRuleEditors_.value(action);
        const QString tabName = action.toUpper();
        if (editors.protocolEdit != nullptr) {
            QString badProtocol;
            for (const QString& protocol :
                 RoutingCustomRuleSupport::splitValues(editors.protocolEdit->toPlainText())) {
                if (!isKnownProtocol(protocol)) {
                    badProtocol = protocol;
                    break;
                }
            }
            markInvalid(editors.protocolEdit, !badProtocol.isEmpty());
            if (!badProtocol.isEmpty() && firstInvalid == nullptr) {
                firstInvalid = editors.protocolEdit;
                firstTabKey = action;
                firstError = tr(
                    "%1 protocol \"%2\" is not one a core can match. Use one per line "
                    "from: tcp, udp, http, tls, quic, dns, stun, dtls, ssh, rdp, ntp, "
                    "bittorrent - or leave it empty to match any protocol.")
                                 .arg(tabName, badProtocol);
            }
        }
        if (editors.portEdit != nullptr) {
            const QString portText = editors.portEdit->text().trimmed();
            const bool portValid = portText.isEmpty() || isValidPortList(portText);
            markInvalid(editors.portEdit, !portValid);
            if (!portValid && firstInvalid == nullptr) {
                firstInvalid = editors.portEdit;
                firstTabKey = action;
                firstError = tr(
                    "%1 port \"%2\" is not valid. Use ports from 1 to 65535, separated "
                    "by commas, with ranges like 8000-9000 - or leave it empty to match "
                    "any port.")
                                 .arg(tabName, portText);
            }
        }
    }
    if (firstInvalid != nullptr) {
        selectRoutingCustomRuleTab(firstTabKey);
        if (errorMessage != nullptr) {
            *errorMessage = firstError;
        }
        firstInvalid->setFocus();
        return false;
    }
    return true;
}

void RoutingSettingsPageWidget::reloadRoutingPresentation(int selectedRow)
{
    if (baseRouteLayout_ == nullptr || baseRouteButtonGroup_ == nullptr) {
        return;
    }

    const QList<QAbstractButton*> oldButtons = baseRouteButtonGroup_->buttons();
    for (QAbstractButton* button : oldButtons) {
        baseRouteButtonGroup_->removeButton(button);
    }
    clearLayout(baseRouteLayout_);

    int rowToSelect = selectedRow;
    if (rowToSelect < 0 || rowToSelect >= routingItems_.size()) {
        rowToSelect = routingItems_.isEmpty() ? -1 : 0;
    }

    for (int index = 0; index < routingItems_.size(); ++index) {
        auto* card = new RoutingBaseRouteCardButton(this);
        const QString collapsedText =
            RoutingBaseRouteCard::collapsedText(routingItems_.at(index), index, card->fontMetrics());
        const QString fullText = RoutingBaseRouteCard::fullText(routingItems_.at(index), index);
        card->setObjectName(QStringLiteral("routingBaseRouteCard_%1").arg(index));
        card->setCheckable(true);
        card->setProperty("collapsedText", collapsedText);
        card->setProperty("fullText", fullText);
        card->setProperty("baseRouteCard", true);
        card->setText(index == rowToSelect ? fullText : collapsedText);
        card->setToolTip(fullText);
        card->setChecked(index == rowToSelect);
        baseRouteButtonGroup_->addButton(card, index);
        baseRouteLayout_->addWidget(card, 0);
    }
    updateBaseRouteCardGeometry();
    updateRoutingActionState();
}

void RoutingSettingsPageWidget::updateBaseRouteCardGeometry()
{
    RoutingBaseRouteCard::applyGeometry(baseRouteButtonGroup_, baseRouteLayout_);
}

void RoutingSettingsPageWidget::loadRoutingCustomRules(const QList<RoutingRule>& rules)
{
    preservedCustomRules_.clear();

    for (auto it = customRuleEditors_.begin(); it != customRuleEditors_.end(); ++it) {
        if (it.value().protocolEdit != nullptr) {
            it.value().protocolEdit->clear();
        }
        if (it.value().portEdit != nullptr) {
            it.value().portEdit->clear();
        }
        if (it.value().ipEdit != nullptr) {
            it.value().ipEdit->clear();
        }
        if (it.value().domainEdit != nullptr) {
            it.value().domainEdit->clear();
        }
        if (it.value().processEdit != nullptr) {
            it.value().processEdit->clear();
        }
    }

    const RoutingCustomRuleSupport::PartitionedRules partitioned =
        RoutingCustomRuleSupport::partitionEditableRules(rules, customRuleEditors_.keys());
    preservedCustomRules_ = partitioned.preservedRules;

    for (auto it = partitioned.valuesByAction.cbegin(); it != partitioned.valuesByAction.cend(); ++it) {
        auto editorIt = customRuleEditors_.find(it.key());
        if (editorIt == customRuleEditors_.end()) {
            continue;
        }

        const RoutingCustomRuleSupport::RuleValues& values = it.value();
        CustomRuleEditors& editors = editorIt.value();
        if (editors.protocolEdit != nullptr) {
            editors.protocolEdit->setPlainText(values.protocols.join(QChar('\n')));
        }
        if (editors.portEdit != nullptr) {
            editors.portEdit->setText(RoutingCustomRuleSupport::joinValues(values.ports));
        }
        if (editors.ipEdit != nullptr) {
            editors.ipEdit->setPlainText(values.ips.join(QChar('\n')));
        }
        if (editors.domainEdit != nullptr) {
            editors.domainEdit->setPlainText(values.domains.join(QChar('\n')));
        }
        if (editors.processEdit != nullptr) {
            editors.processEdit->setPlainText(values.processes.join(QChar('\n')));
        }
    }
}

QList<RoutingItem> RoutingSettingsPageWidget::collectRoutingItems() const
{
    QList<RoutingItem> items = routingItems_;
    const int selectedIndex = selectedBaseRouteIndex();
    for (int index = 0; index < items.size(); ++index) {
        items[index].enabled = true;
        items[index].locked = index == selectedIndex;
    }
    return items;
}

QList<RoutingRule> RoutingSettingsPageWidget::collectRoutingCustomRules() const
{
    QMap<QString, RoutingCustomRuleSupport::RuleValues> valuesByAction;
    for (const QString& action : RoutingCustomRuleSupport::actionOrder()) {
        const CustomRuleEditors editors = customRuleEditors_.value(action);
        RoutingCustomRuleSupport::RuleValues& values = valuesByAction[action];

        const QString protocolText = editors.protocolEdit == nullptr ? QString() : editors.protocolEdit->toPlainText();
        const QString portText = editors.portEdit == nullptr ? QString() : editors.portEdit->text().trimmed();
        values.protocols = RoutingCustomRuleSupport::splitValues(protocolText);
        if (!portText.isEmpty()) {
            values.ports = QStringList{portText};
        }

        values.ips = editors.ipEdit == nullptr
            ? QStringList()
            : RoutingCustomRuleSupport::splitValues(editors.ipEdit->toPlainText());

        values.domains = editors.domainEdit == nullptr
            ? QStringList()
            : RoutingCustomRuleSupport::splitValues(editors.domainEdit->toPlainText());

        values.processes = editors.processEdit == nullptr
            ? QStringList()
            : RoutingCustomRuleSupport::splitValues(editors.processEdit->toPlainText());
    }

    return RoutingCustomRuleSupport::collectRules(preservedCustomRules_, valuesByAction);
}

void RoutingSettingsPageWidget::selectRoutingCustomRuleTab(const QString& key)
{
    if (customRuleTabs_ == nullptr) {
        return;
    }

    const QString normalizedKey = RoutingCustomRuleSupport::normalizedTabKey(key);
    for (int index = 0; index < customRuleTabs_->count(); ++index) {
        QWidget* tab = customRuleTabs_->widget(index);
        if (tab != nullptr && tab->property("routingCustomRuleTabKey").toString() == normalizedKey) {
            customRuleTabs_->setCurrentIndex(index);
            return;
        }
    }
}

QString RoutingSettingsPageWidget::selectedRoutingCustomRuleTabKey() const
{
    if (customRuleTabs_ == nullptr || customRuleTabs_->currentIndex() < 0) {
        return QStringLiteral("direct");
    }

    const QWidget* tab = customRuleTabs_->widget(customRuleTabs_->currentIndex());
    return RoutingCustomRuleSupport::normalizedTabKey(
        tab == nullptr ? QString() : tab->property("routingCustomRuleTabKey").toString());
}

void RoutingSettingsPageWidget::updateRoutingActionState()
{
    const bool hasBaseRoutes = !routingItems_.isEmpty();

    if (baseRouteTitleLabel_ != nullptr) {
        baseRouteTitleLabel_->setText(hasBaseRoutes
            ? tr("Base Route")
            : tr("Base Route (No Presets Configured)"));
        baseRouteTitleLabel_->setToolTip(hasBaseRoutes
            ? QString()
            : tr("No base routing preset is configured. Custom rules below are still applied."));
    }
    if (customRulesTitleLabel_ != nullptr) {
        customRulesTitleLabel_->setText(hasBaseRoutes
            ? tr("Custom Rules")
            : tr("Custom Rules (Still Applied)"));
        customRulesTitleLabel_->setToolTip(hasBaseRoutes
            ? tr("Custom rules are evaluated before the selected base route.")
            : tr("Custom rules are applied even when no base routing preset is configured."));
    }
    if (customRuleTabs_ != nullptr) {
        customRuleTabs_->setToolTip(customRulesTitleLabel_ == nullptr
            ? QString()
            : customRulesTitleLabel_->toolTip());
    }
}

void RoutingSettingsPageWidget::updateRoutingValueWarnings()
{
    if (customRuleWarningsLabel_ == nullptr) {
        return;
    }

    QStringList domains;
    QStringList ips;
    for (auto it = customRuleEditors_.cbegin(); it != customRuleEditors_.cend(); ++it) {
        if (it.value().domainEdit != nullptr) {
            domains += RoutingCustomRuleSupport::splitValues(it.value().domainEdit->toPlainText());
        }
        if (it.value().ipEdit != nullptr) {
            ips += RoutingCustomRuleSupport::splitValues(it.value().ipEdit->toPlainText());
        }
    }

    // The match vocabulary is shared with the backends, so a value none of them can honour is
    // detectable here. Without this the value would reach the generated config and turn into a
    // rule that silently never matches.
    QStringList lines;
    for (const QString& action : RoutingCustomRuleSupport::actionOrder()) {
        const CustomRuleEditors editors = customRuleEditors_.value(action);
        if (editors.protocolEdit != nullptr) {
            for (const QString& protocol :
                 RoutingCustomRuleSupport::splitValues(editors.protocolEdit->toPlainText())) {
                if (!isKnownProtocol(protocol)) {
                    lines.append(tr("%1 protocol \"%2\" is not one a core can match.")
                                     .arg(action.toUpper(), protocol));
                }
            }
        }
        if (editors.portEdit != nullptr) {
            const QString portText = editors.portEdit->text().trimmed();
            if (!portText.isEmpty() && !isValidPortList(portText)) {
                lines.append(tr("%1 port \"%2\" is not a valid port or range (1-65535).")
                                 .arg(action.toUpper(), portText));
            }
        }
    }
    const QList<RoutingValuePattern::Issue> issues = RoutingValuePattern::issuesForValues(domains, ips);
    for (const RoutingValuePattern::Issue& issue : issues) {
        const QString field = issue.field == QLatin1String("ip") ? tr("IP") : tr("Domain");
        switch (issue.kind) {
        case RoutingValuePattern::IssueKind::UnknownPrefix:
            lines.append(tr("%1 \"%2\": \"%3\" is not a prefix any core understands.")
                             .arg(field, issue.value, issue.detail));
            break;
        case RoutingValuePattern::IssueKind::EmptyValue:
            lines.append(tr("%1 \"%2\": no value after \"%3\".").arg(field, issue.value, issue.detail));
            break;
        case RoutingValuePattern::IssueKind::Approximated:
            lines.append(tr("%1 \"%2\": \"%3\" is approximated with a keyword match.")
                             .arg(field, issue.value, issue.detail));
            break;
        case RoutingValuePattern::IssueKind::Unsupported:
            lines.append(tr("%1 \"%2\": \"%3\" rule sets are not applied by mihomo or sing-box.")
                             .arg(field, issue.value, issue.detail));
            break;
        }
    }

    customRuleWarningsLabel_->setText(lines.join(QChar('\n')));
    customRuleWarningsLabel_->setVisible(!lines.isEmpty());
}

int RoutingSettingsPageWidget::findInitialRouteIndex(const QList<RoutingItem>& items, const QString& selectedRoutingModeId) const
{
    if (items.isEmpty()) {
        return -1;
    }

    const QString routingModeId = selectedRoutingModeId.trimmed();
    if (!routingModeId.isEmpty()) {
        for (int index = 0; index < items.size(); ++index) {
            if (items.at(index).id == routingModeId) {
                return index;
            }
        }
    }

    for (int index = 0; index < items.size(); ++index) {
        if (items.at(index).locked) {
            return index;
        }
    }

    for (int index = 0; index < items.size(); ++index) {
        if (items.at(index).enabled) {
            return index;
        }
    }

    return 0;
}

int RoutingSettingsPageWidget::selectedBaseRouteIndex() const
{
    if (baseRouteButtonGroup_ == nullptr) {
        return routingItems_.isEmpty() ? -1 : 0;
    }

    const int selectedId = baseRouteButtonGroup_->checkedId();
    if (selectedId >= 0) {
        return selectedId;
    }

    return routingItems_.isEmpty() ? -1 : 0;
}
