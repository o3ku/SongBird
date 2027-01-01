#include "ui/mainwindow/MainWindowShortcutController.h"

#include <utility>

#include <QAction>
#include <QKeySequence>
#include <QLineEdit>
#include <QTabBar>
#include <QWidget>

MainWindowShortcutController::MainWindowShortcutController(
    const Context& context,
    Callbacks callbacks,
    QObject* parent)
    : QObject(parent)
    , context_(context)
    , callbacks_(std::move(callbacks))
{
}

void MainWindowShortcutController::setup()
{
    setupFilterShortcut();
    setupUpdateShortcuts();
    setupExitShortcut();
    setupSubscriptionTabShortcuts();
    setupProxyShortcuts();
    setupShortcutsCheatSheetShortcut();
    setupProxyToggleShortcuts();
    setupSettingsShortcut();
}

void MainWindowShortcutController::setupFilterShortcut()
{
    if (context_.owner == nullptr || context_.serverFilterEdit == nullptr) {
        return;
    }

    auto* focusServerFilterShortcutAction = new QAction(this);
    focusServerFilterShortcutAction->setObjectName(QStringLiteral("focusServerFilterShortcutAction"));
    focusServerFilterShortcutAction->setShortcut(QKeySequence::Find);
    focusServerFilterShortcutAction->setShortcutContext(Qt::WindowShortcut);
    connect(focusServerFilterShortcutAction, &QAction::triggered, this, [this]() {
        if (context_.serverFilterEdit != nullptr) {
            context_.serverFilterEdit->setFocus();
            context_.serverFilterEdit->selectAll();
        }
    });
    context_.owner->addAction(focusServerFilterShortcutAction);
}

void MainWindowShortcutController::setupUpdateShortcuts()
{
    if (context_.owner == nullptr) {
        return;
    }

    if (context_.testAction != nullptr) {
        context_.testAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_T));
        context_.testAction->setShortcutContext(Qt::WindowShortcut);
        context_.owner->addAction(context_.testAction);
    }

    if (context_.updateSubscriptionsAction != nullptr) {
        context_.updateSubscriptionsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
        context_.updateSubscriptionsAction->setShortcutContext(Qt::WindowShortcut);
        context_.owner->addAction(context_.updateSubscriptionsAction);
    }

    if (context_.updateCurrentSubscriptionAction != nullptr) {
        context_.updateCurrentSubscriptionAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
        context_.updateCurrentSubscriptionAction->setShortcutContext(Qt::WindowShortcut);
        connect(context_.updateCurrentSubscriptionAction, &QAction::triggered, this, [this]() {
            if (callbacks_.triggerCurrentSubscriptionUpdate) {
                callbacks_.triggerCurrentSubscriptionUpdate();
            }
        });
        context_.owner->addAction(context_.updateCurrentSubscriptionAction);
    }
}

void MainWindowShortcutController::setupProxyToggleShortcuts()
{
    if (context_.owner == nullptr) {
        return;
    }

    // The checkable toolbar actions themselves carry the chords, so a shortcut
    // press is indistinguishable from a toolbar click -- checked state, enablement
    // and the toggle decision all come from the same path.
    if (context_.proxyToggleAction != nullptr) {
        context_.proxyToggleAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_P));
        context_.proxyToggleAction->setShortcutContext(Qt::WindowShortcut);
        context_.owner->addAction(context_.proxyToggleAction);
    }

    if (context_.tunToggleAction != nullptr) {
        context_.tunToggleAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
        context_.tunToggleAction->setShortcutContext(Qt::WindowShortcut);
        context_.owner->addAction(context_.tunToggleAction);
    }
}

void MainWindowShortcutController::setupExitShortcut()
{
    if (context_.owner == nullptr) {
        return;
    }

    auto* exitShortcutAction = new QAction(this);
    exitShortcutAction->setObjectName(QStringLiteral("exitShortcutAction"));
    exitShortcutAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_X));
    exitShortcutAction->setShortcutContext(Qt::WindowShortcut);
    connect(exitShortcutAction, &QAction::triggered, this, [this]() {
        if (callbacks_.requestExit) {
            callbacks_.requestExit();
        }
    });
    context_.owner->addAction(exitShortcutAction);
}

void MainWindowShortcutController::setupSubscriptionTabShortcuts()
{
    if (context_.owner == nullptr || context_.subscriptionTabBar == nullptr) {
        return;
    }

    for (int index = 0; index < 9; ++index) {
        auto* switchTabShortcutAction = new QAction(this);
        switchTabShortcutAction->setObjectName(QStringLiteral("subscriptionTabShortcutAction%1").arg(index + 1));
        switchTabShortcutAction->setShortcut(QKeySequence(Qt::ALT | (Qt::Key_1 + index)));
        switchTabShortcutAction->setShortcutContext(Qt::WindowShortcut);
        connect(switchTabShortcutAction, &QAction::triggered, this, [this, index]() {
            if (context_.subscriptionTabBar != nullptr && index < context_.subscriptionTabBar->count()) {
                context_.subscriptionTabBar->setCurrentIndex(index);
            }
        });
        context_.owner->addAction(switchTabShortcutAction);
    }
}

void MainWindowShortcutController::setupShortcutsCheatSheetShortcut()
{
    if (context_.owner == nullptr || context_.shortcutsAction == nullptr) {
        return;
    }

    // The action already carries Key_Question from MainWindowToolbarActions; it is added here
    // rather than there so it lands on the same window scope as the other shortcuts.
    context_.shortcutsAction->setShortcutContext(Qt::WindowShortcut);
    context_.owner->addAction(context_.shortcutsAction);
}

void MainWindowShortcutController::setupProxyShortcuts()
{
    if (context_.owner == nullptr) {
        return;
    }

    // Alt+S mirrors the START/STOP/RETRY button (including its abnormal
    // retry routing, which lives in the window's toggle handler), Alt+A
    // flips the resident auto-switch toggle. Both are window scope so they
    // work wherever focus sits, filter edit included.
    auto* toggleProxyShortcutAction = new QAction(this);
    toggleProxyShortcutAction->setObjectName(QStringLiteral("toggleProxyShortcutAction"));
    toggleProxyShortcutAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_S));
    toggleProxyShortcutAction->setShortcutContext(Qt::WindowShortcut);
    connect(toggleProxyShortcutAction, &QAction::triggered, this, [this]() {
        if (callbacks_.toggleProxy) {
            callbacks_.toggleProxy();
        }
    });
    context_.owner->addAction(toggleProxyShortcutAction);

    auto* toggleAutoSwitchShortcutAction = new QAction(this);
    toggleAutoSwitchShortcutAction->setObjectName(QStringLiteral("toggleAutoSwitchShortcutAction"));
    toggleAutoSwitchShortcutAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_A));
    toggleAutoSwitchShortcutAction->setShortcutContext(Qt::WindowShortcut);
    connect(toggleAutoSwitchShortcutAction, &QAction::triggered, this, [this]() {
        if (callbacks_.toggleAutoSwitch) {
            callbacks_.toggleAutoSwitch();
        }
    });
    context_.owner->addAction(toggleAutoSwitchShortcutAction);
}

void MainWindowShortcutController::setupSettingsShortcut()
{
    if (context_.owner == nullptr || context_.settingsAction == nullptr) {
        return;
    }

    // Ctrl+, is the conventional settings chord; it rides on the settings
    // action itself so the menu shows it and enablement matches.
    context_.settingsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    context_.settingsAction->setShortcutContext(Qt::WindowShortcut);
    context_.owner->addAction(context_.settingsAction);
}
