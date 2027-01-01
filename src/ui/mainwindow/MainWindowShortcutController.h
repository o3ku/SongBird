#pragma once

#include <functional>

#include <QObject>

class QAction;
class QLineEdit;
class QTabBar;
class QWidget;

class MainWindowShortcutController final : public QObject {
public:
    struct Context {
        QWidget* owner = nullptr;
        QLineEdit* serverFilterEdit = nullptr;
        QTabBar* subscriptionTabBar = nullptr;
        QAction* testAction = nullptr;
        QAction* updateSubscriptionsAction = nullptr;
        QAction* updateCurrentSubscriptionAction = nullptr;
        QAction* shortcutsAction = nullptr;
        QAction* proxyToggleAction = nullptr;
        QAction* tunToggleAction = nullptr;
        QAction* settingsAction = nullptr;
    };

    struct Callbacks {
        std::function<void()> triggerCurrentSubscriptionUpdate;
        std::function<void()> requestExit;
        std::function<void()> toggleProxy;
        std::function<void()> toggleAutoSwitch;
    };

    MainWindowShortcutController(const Context& context, Callbacks callbacks, QObject* parent = nullptr);

    void setup();

private:
    void setupFilterShortcut();
    void setupUpdateShortcuts();
    void setupExitShortcut();
    void setupSubscriptionTabShortcuts();
    void setupShortcutsCheatSheetShortcut();
    void setupProxyShortcuts();
    void setupProxyToggleShortcuts();
    void setupSettingsShortcut();

    Context context_;
    Callbacks callbacks_;
};
