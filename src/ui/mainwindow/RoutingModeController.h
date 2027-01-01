#pragma once

#include <functional>

#include <QList>
#include <QObject>
#include <QWidget>

#include "domain/models/RoutingItem.h"

class QButtonGroup;
class QToolButton;

// Rule / Global / Direct as one segmented capsule, the shape every other
// client uses: one click, current mode always visible. Exactly one
// segment is lit at all times; an unknown id displays as Rule, matching
// the normalization that rewrites it on load.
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
    QString selectedModeId_;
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
