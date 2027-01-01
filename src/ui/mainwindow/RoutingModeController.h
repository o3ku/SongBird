#pragma once

#include <functional>

#include <QList>
#include <QObject>
#include <QWidget>

#include "domain/models/RoutingItem.h"

class QButtonGroup;
class QLabel;
class QToolButton;

// Rule / Global / Direct as one segmented capsule, the shape every other
// client uses: one click, current mode always visible. A custom routing
// item (only reachable through an imported config; there is no creation
// UI) lights no segment and shows its name in a label beside the capsule
// instead, so the active mode is never a guess.
class RoutingModeCapsule final : public QWidget {
    Q_OBJECT

public:
    explicit RoutingModeCapsule(QWidget* parent = nullptr);

    void setRoutingOptions(const QList<RoutingItem>& routingItems, const QString& routingModeId);

signals:
    void routingModeSelected(const QString& routingModeId);

private:
    QButtonGroup* group_ = nullptr;
    QToolButton* ruleButton_ = nullptr;
    QToolButton* globalButton_ = nullptr;
    QToolButton* directButton_ = nullptr;
    QLabel* customLabel_ = nullptr;
};

class RoutingModeController final : public QObject {
public:
    explicit RoutingModeController(
        RoutingModeCapsule* capsule,
        std::function<void(const QString&)> routingModeSelected,
        QObject* parent = nullptr);

    void setup();
    void setRoutingOptions(const QList<RoutingItem>& routingItems, const QString& routingModeId);

private:
    RoutingModeCapsule* capsule_ = nullptr;
    std::function<void(const QString&)> routingModeSelected_;
};
