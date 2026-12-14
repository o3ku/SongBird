#pragma once

#include <QHash>
#include <QList>
#include <QString>

class QAction;

class BackgroundTaskActionsController final {
public:
    struct Context {
        QAction* importClipboardAction = nullptr;
        QAction* updateSubscriptionsAction = nullptr;
        QAction* updateCurrentSubscriptionAction = nullptr;
        QList<QAction*> updateCoreActions;
        QAction* updateGeoResourcesAction = nullptr;
        QAction* updateCurrentSubscriptionShortcutAction = nullptr;
    };

    struct State {
        bool canStartTask = false;
        // Why starting is blocked, shown as the tooltip of every disabled action;
        // empty when canStartTask, in which case each action's own default tooltip
        // is restored.
        QString disabledReason;
    };

    explicit BackgroundTaskActionsController(const Context& context);

    void sync(const State& state);

private:
    Context context_;
    QHash<QAction*, QString> defaultToolTips_;
};
