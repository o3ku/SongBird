#pragma once

#include <QList>
#include <QMap>
#include <QWidget>

#include "domain/models/Config.h"
#include "domain/models/RoutingRule.h"
#include "ui/dialogs/RoutingCustomRuleSupport.h"

class QPlainTextEdit;

// The routing page is only the custom rules: the mode itself is picked on
// the toolbar capsule. Three plain-text lists -- Always Proxy, Always
// Direct, Always Block -- one entry per line.
class RoutingSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit RoutingSettingsPageWidget(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    QList<RoutingRule> routingCustomRules() const;
    bool validate(QString* errorMessage);

private:
    void setupUi();

    QMap<QString, QPlainTextEdit*> editorsByAction_;
    QList<RoutingCustomRuleSupport::PreservedRule> preservedCustomRules_;
};
