#pragma once

#include <functional>

#include <QHash>
#include <QString>

#include <QList>
#include <QPoint>
#include <QStringList>

class QAction;
class MainWindow;
class QObject;
class QTableView;
struct ServerTableRow;

class ServerActionsController final {
public:
    struct Context {
        MainWindow* window = nullptr;
        QTableView* serverView = nullptr;
        QAction* addServerAction = nullptr;
        QAction* editServerAction = nullptr;
        QAction* copyUrlAction = nullptr;
        QAction* copyShareLinkAction = nullptr;
        QAction* exportShareLinksAction = nullptr;
        QAction* exportClashYamlAction = nullptr;
        QAction* importClipboardAction = nullptr;
        QAction* removeServerAction = nullptr;
        QAction* moveServerTopAction = nullptr;
        QAction* moveServerUpAction = nullptr;
        QAction* moveServerDownAction = nullptr;
        QAction* moveServerBottomAction = nullptr;
        QAction* testAction = nullptr;
        QAction* setDefaultServerAction = nullptr;
        QAction* setDefaultServerWithTunAction = nullptr;
        QAction* connectSoloServerAction = nullptr;
        QAction* toggleQrPanelAction = nullptr;
    };

    struct ActionState {
        bool hasSelection = false;
        bool hasSingleSelection = false;
        bool hasShareExports = false;
        bool canReorder = false;
        bool canSpeedTest = false;
        // Why the speed test is blocked by the background-task gate, when it is;
        // shown as the test action's tooltip while disabled for that reason.
        QString speedTestBlockReason;
    };

    struct SelectionSnapshot {
        QList<const ServerTableRow*> selectedItems;
        // More than one row in the table: reordering a single server is
        // meaningless, so the move actions key off this, not off non-empty.
        bool hasMultipleServers = false;
        bool canStartTask = false;
        QStringList selectedShareLinks;
        QString backgroundTaskBlockReason;
    };

    ServerActionsController(
        const Context& context,
        std::function<QString()> selectedServerId,
        std::function<QStringList()> selectedServerIds,
        std::function<bool()> anySelectedServerUnfavorited,
        std::function<bool()> isUngroupedSubscriptionTabSelected,
        std::function<bool()> locationGroupSessionActive,
        std::function<bool()> canStartBackgroundTask,
        std::function<void()> updateActionState,
        std::function<void(const QString&)> appendLog,
        std::function<QStringList()> selectedShareLinks);

    void setup();
    ActionState buildActionState(const SelectionSnapshot& snapshot) const;
    void syncActionState(const ActionState& state);
    void showContextMenu(const QPoint& position);
    void copySelectedServerUrlsToClipboard(QObject* senderObject);

private:
    Context context_;
    QHash<QAction*, QString> defaultToolTips_;
    std::function<QString()> selectedServerId_;
    std::function<QStringList()> selectedServerIds_;
    // Reads the favorite flag off the current selection's rows: the toggle's label depends on it
    // ("Add to Favorite" vs "Remove from Favorite"), and the rows live in the model the window
    // owns, so the flag is injected rather than re-derived here.
    std::function<bool()> anySelectedServerUnfavorited_;
    std::function<bool()> isUngroupedSubscriptionTabSelected_;
    // True while a location-group session runs, i.e. while ordinary clicks are gesture-routed
    // (same group no-op / other group switch). Only then does the context menu offer the
    // "Connect as Single Server" escape hatch.
    std::function<bool()> locationGroupSessionActive_;
    std::function<bool()> canStartBackgroundTask_;
    std::function<void()> updateActionState_;
    std::function<void(const QString&)> appendLog_;
    std::function<QStringList()> selectedShareLinks_;
};
