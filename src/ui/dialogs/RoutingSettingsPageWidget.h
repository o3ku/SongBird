#pragma once

#include <QList>
#include <QMap>
#include <QWidget>

#include "domain/models/Config.h"
#include "domain/models/RoutingItem.h"
#include "domain/models/RoutingRule.h"
#include "ui/dialogs/RoutingCustomRuleSupport.h"

class QLabel;
class QButtonGroup;
class QHBoxLayout;
class QTabWidget;
class QLineEdit;
class QTextEdit;

class RoutingSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit RoutingSettingsPageWidget(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    QList<RoutingItem> routingItems() const;
    QList<RoutingRule> routingCustomRules() const;
    QString settingsRoutingRuleTabKey() const;
    bool validate(QString* errorMessage);

private:
    struct CustomRuleEditors {
        QTextEdit* protocolEdit = nullptr;
        QLineEdit* portEdit = nullptr;
        QTextEdit* ipEdit = nullptr;
        QTextEdit* domainEdit = nullptr;
        QTextEdit* processEdit = nullptr;
    };

    void setupUi();
    void reloadRoutingPresentation(int selectedRow = 0);
    void updateBaseRouteCardGeometry();
    void loadRoutingCustomRules(const QList<RoutingRule>& rules);
    QList<RoutingItem> collectRoutingItems() const;
    QList<RoutingRule> collectRoutingCustomRules() const;
    void selectRoutingCustomRuleTab(const QString& key);
    QString selectedRoutingCustomRuleTabKey() const;
    void updateRoutingActionState();
    void updateRoutingValueWarnings();
    int findInitialRouteIndex(const QList<RoutingItem>& items, const QString& routingModeId) const;
    int selectedBaseRouteIndex() const;

    QList<RoutingItem> routingItems_;
    QLabel* baseRouteTitleLabel_ = nullptr;
    QLabel* customRulesTitleLabel_ = nullptr;
    QButtonGroup* baseRouteButtonGroup_ = nullptr;
    QHBoxLayout* baseRouteLayout_ = nullptr;
    QTabWidget* customRuleTabs_ = nullptr;
    QLabel* customRuleWarningsLabel_ = nullptr;
    QMap<QString, CustomRuleEditors> customRuleEditors_;
    QList<RoutingCustomRuleSupport::PreservedRule> preservedCustomRules_;
};
