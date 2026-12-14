#include "ui/mainwindow/BackgroundTaskActionsController.h"

#include <QAction>

BackgroundTaskActionsController::BackgroundTaskActionsController(const Context& context)
    : context_(context)
{
    const QList<QAction*> actions = {
        context_.importClipboardAction,
        context_.updateSubscriptionsAction,
        context_.updateCurrentSubscriptionAction,
        context_.updateGeoResourcesAction,
        context_.updateCurrentSubscriptionShortcutAction,
    };
    for (QAction* action : actions + context_.updateCoreActions) {
        if (action != nullptr) {
            defaultToolTips_.insert(action, action->toolTip());
        }
    }
}

void BackgroundTaskActionsController::sync(const State& state)
{
    const auto apply = [this, &state](QAction* action) {
        if (action == nullptr) {
            return;
        }
        action->setEnabled(state.canStartTask);
        // A greyed-out button that says nothing reads as broken; name the blocker
        // while disabled and give the action its own tooltip back when enabled.
        action->setToolTip(state.canStartTask ? defaultToolTips_.value(action)
                                              : state.disabledReason);
    };

    apply(context_.importClipboardAction);
    apply(context_.updateSubscriptionsAction);
    apply(context_.updateCurrentSubscriptionAction);
    for (QAction* action : context_.updateCoreActions) {
        apply(action);
    }
    apply(context_.updateGeoResourcesAction);
    apply(context_.updateCurrentSubscriptionShortcutAction);
}
