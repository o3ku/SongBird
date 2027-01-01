#include "ui/mainwindow/ServerActionsController.h"

#include <QAction>
#include <QCoreApplication>
#include <QApplication>
#include <QClipboard>
#include <QKeySequence>
#include <QMenu>
#include <QMessageBox>
#include <QTableView>

#include "common/DialogUtils.h"
#include "services/ServerListOperations.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/models/ServerTableModel.h"

#include <algorithm>

#include "appcore/LocationCatalog.h"

namespace {

void addViewShortcutAction(QTableView* view, QAction* action, const QKeySequence& shortcut)
{
    if (view == nullptr || action == nullptr) {
        return;
    }

    action->setShortcut(shortcut);
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    view->addAction(action);
}

void addViewShortcutAction(QTableView* view, QAction* action, const QList<QKeySequence>& shortcuts)
{
    if (view == nullptr || action == nullptr) {
        return;
    }

    action->setShortcuts(shortcuts);
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    view->addAction(action);
}

void showPopupMenu(QMenu* menu, const QPoint& globalPosition)
{
    if (menu == nullptr) {
        return;
    }

    // QMenu hides action tooltips by default, and the disabled-reason tooltips set in
    // applyEnabledState() are the only way a greyed-out entry here can say why. The menu is
    // built per right-click, so the switch has to be flipped per menu.
    menu->setToolTipsVisible(true);
    QObject::connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    menu->popup(globalPosition);
}

// The location submenu shared by the single- and multi-select menus. Built here rather than as a
// persistent QAction in Context: it lists the location catalog, which is data the controller
// would otherwise hold a copy of, and every entry is a straight window signal.
void addLocationMenu(QMenu* menu, MainWindow* window, const QStringList& selectedIds)
{
    if (menu == nullptr || window == nullptr || selectedIds.isEmpty()) {
        return;
    }

    QMenu* locationMenu = menu->addMenu(QObject::tr("Move to group"));
    locationMenu->setObjectName(QStringLiteral("moveServerLocationMenu"));
    for (const LocationCatalog::Item& item : LocationCatalog::items()) {
        // Favorite is listed as an entry rather than excluded: putting a node in Favorite is the
        // same kind of hand-made assignment, and one menu is easier to find than two.
        const QString label = item.id == QStringLiteral("FAVORITE")
            ? QObject::tr("Favorite")
            : LocationCatalog::displayName(item.id).isEmpty()
                ? QObject::tr("Other")
                : LocationCatalog::displayName(item.id);
        QAction* action = locationMenu->addAction(
            QIcon(QStringLiteral(":/flags/%1.svg").arg(item.id.toLower())), label);
        const QString locationId = item.id;
        QObject::connect(action, &QAction::triggered, locationMenu, [window, locationId, selectedIds]() {
            emit window->setServersLocationRequested(selectedIds, locationId);
        });
    }

    QAction* resetAction = locationMenu->addAction(QObject::tr("Automatic (from name)"));
    QObject::connect(resetAction, &QAction::triggered, locationMenu, [window, selectedIds]() {
        emit window->setServersLocationRequested(selectedIds, QString());
    });
}

} // namespace

ServerActionsController::ServerActionsController(
    const Context& context,
    std::function<QString()> selectedServerId,
    std::function<QStringList()> selectedServerIds,
    std::function<bool()> anySelectedServerUnfavorited,
    std::function<bool()> isUngroupedSubscriptionTabSelected,
    std::function<bool()> locationGroupSessionActive,
    std::function<bool()> canStartBackgroundTask,
    std::function<void()> updateActionState,
    std::function<void(const QString&)> appendLog,
    std::function<QStringList()> selectedShareLinks)
    : context_(context)
    , selectedServerId_(std::move(selectedServerId))
    , selectedServerIds_(std::move(selectedServerIds))
    , anySelectedServerUnfavorited_(std::move(anySelectedServerUnfavorited))
    , isUngroupedSubscriptionTabSelected_(std::move(isUngroupedSubscriptionTabSelected))
    , locationGroupSessionActive_(std::move(locationGroupSessionActive))
    , canStartBackgroundTask_(std::move(canStartBackgroundTask))
    , updateActionState_(std::move(updateActionState))
    , appendLog_(std::move(appendLog))
    , selectedShareLinks_(std::move(selectedShareLinks))
{
    const QList<QAction*> actions = {
        context_.editServerAction,
        context_.copyUrlAction,
        context_.copyShareLinkAction,
        context_.exportShareLinksAction,
        context_.exportClashYamlAction,
        context_.removeServerAction,
        context_.moveServerTopAction,
        context_.moveServerUpAction,
        context_.moveServerDownAction,
        context_.moveServerBottomAction,
        context_.testAction,
        context_.setDefaultServerAction,
        context_.setDefaultServerWithTunAction,
        context_.connectSoloServerAction,
    };
    for (QAction* action : actions) {
        if (action != nullptr) {
            defaultToolTips_.insert(action, action->toolTip());
        }
    }
}

void ServerActionsController::setup()
{
    QObject::connect(context_.editServerAction, &QAction::triggered, context_.window, [this]() {
        const QString indexId = selectedServerId_();
        if (!indexId.isEmpty()) {
            emit context_.window->editServerRequested(indexId);
        }
    });
    QObject::connect(context_.copyUrlAction, &QAction::triggered, context_.window, [this]() {
        copySelectedServerUrlsToClipboard(context_.copyUrlAction);
    });
    QObject::connect(context_.copyShareLinkAction, &QAction::triggered, context_.window, [this]() {
        copySelectedServerUrlsToClipboard(context_.copyShareLinkAction);
    });
    // Both export actions go through the window, which owns the file dialog; the formatter lives in
    // the composition root. Guarding on an empty selection here rather than in the window keeps the
    // two actions identical to copyShareLinkAction, which also checks before doing anything.
    QObject::connect(context_.exportShareLinksAction, &QAction::triggered, context_.window, [this]() {
        const QStringList indexIds = selectedServerIds_();
        if (!indexIds.isEmpty()) {
            emit context_.window->exportServersAsShareLinksRequested(indexIds);
        }
    });
    QObject::connect(context_.exportClashYamlAction, &QAction::triggered, context_.window, [this]() {
        const QStringList indexIds = selectedServerIds_();
        if (!indexIds.isEmpty()) {
            emit context_.window->exportServersAsClashYamlRequested(indexIds);
        }
    });
    QObject::connect(context_.removeServerAction, &QAction::triggered, context_.window, [this]() {
        const QStringList indexIds = selectedServerIds_();
        if (indexIds.isEmpty()) {
            return;
        }

        const QString message = indexIds.size() == 1
            ? QObject::tr("Remove the selected server?")
            : QObject::tr("Remove the selected %1 servers?").arg(indexIds.size());
        if (DialogUtils::askYesNoQuestion(
                context_.window,
                QObject::tr("Remove Servers"),
                message,
                QMessageBox::No)
            != QMessageBox::Yes) {
            return;
        }

        emit context_.window->removeServersRequested(indexIds);
    });
    QObject::connect(context_.moveServerTopAction, &QAction::triggered, context_.window, [this]() {
        emit context_.window->moveServersRequested(
            selectedServerIds_(),
            static_cast<int>(ServerMoveOperation::Top));
    });
    QObject::connect(context_.moveServerUpAction, &QAction::triggered, context_.window, [this]() {
        emit context_.window->moveServersRequested(
            selectedServerIds_(),
            static_cast<int>(ServerMoveOperation::Up));
    });
    QObject::connect(context_.moveServerDownAction, &QAction::triggered, context_.window, [this]() {
        emit context_.window->moveServersRequested(
            selectedServerIds_(),
            static_cast<int>(ServerMoveOperation::Down));
    });
    QObject::connect(context_.moveServerBottomAction, &QAction::triggered, context_.window, [this]() {
        emit context_.window->moveServersRequested(
            selectedServerIds_(),
            static_cast<int>(ServerMoveOperation::Bottom));
    });
    QObject::connect(context_.testAction, &QAction::triggered, context_.window, [this]() {
        if (canStartBackgroundTask_ && !canStartBackgroundTask_()) {
            return;
        }
        emit context_.window->testServersRequested(selectedServerIds_());
    });
    QObject::connect(context_.setDefaultServerAction, &QAction::triggered, context_.window, [this]() {
        const QString indexId = selectedServerId_();
        if (!indexId.isEmpty()) {
            emit context_.window->setDefaultServerRequested(indexId);
        }
    });
    QObject::connect(context_.setDefaultServerWithTunAction, &QAction::triggered, context_.window, [this]() {
        const QString indexId = selectedServerId_();
        if (!indexId.isEmpty()) {
            emit context_.window->setDefaultServerWithTunRequested(indexId);
        }
    });
    // Deliberately NOT routed through ServerActivationGestureLogic: the gesture's whole job is
    // to keep a running group session group-shaped (same group no-op, other group switch), so
    // the one action that must break out of it goes straight to the single-node path -- the same
    // bypass the auto-switch failure fallback and "Set Current with TUN On" already use.
    QObject::connect(context_.connectSoloServerAction, &QAction::triggered, context_.window, [this]() {
        const QString indexId = selectedServerId_();
        if (!indexId.isEmpty()) {
            emit context_.window->connectSoloServerRequested(indexId);
        }
    });

    if (context_.serverView != nullptr) {
        context_.serverView->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(context_.serverView, &QWidget::customContextMenuRequested, context_.window, [this](const QPoint& position) {
            showContextMenu(position);
        });
        QObject::connect(context_.serverView, &QTableView::doubleClicked, context_.window, [this](const QModelIndex&) {
            const QString indexId = selectedServerId_();
            if (!indexId.isEmpty()) {
                emit context_.window->setDefaultServerRequested(indexId);
            }
        });

        addViewShortcutAction(context_.serverView, context_.copyShareLinkAction, QKeySequence::Copy);
        addViewShortcutAction(context_.serverView, context_.importClipboardAction, QKeySequence::Paste);
        addViewShortcutAction(context_.serverView, context_.setDefaultServerAction, {
            QKeySequence(Qt::Key_Return),
            QKeySequence(Qt::Key_Enter)});
        addViewShortcutAction(context_.serverView, context_.setDefaultServerWithTunAction, {
            QKeySequence(Qt::CTRL | Qt::Key_Return),
            QKeySequence(Qt::CTRL | Qt::Key_Enter)});
        addViewShortcutAction(context_.serverView, context_.removeServerAction, QKeySequence::Delete);
        addViewShortcutAction(context_.serverView, context_.moveServerTopAction, QKeySequence(Qt::Key_T));
        addViewShortcutAction(context_.serverView, context_.moveServerBottomAction, QKeySequence(Qt::Key_B));
        addViewShortcutAction(context_.serverView, context_.moveServerUpAction, QKeySequence(Qt::Key_U));
        addViewShortcutAction(context_.serverView, context_.moveServerDownAction, QKeySequence(Qt::Key_D));

        auto* selectAllServersShortcutAction = new QAction(context_.window);
        selectAllServersShortcutAction->setObjectName(QStringLiteral("selectAllServersShortcutAction"));
        selectAllServersShortcutAction->setShortcut(QKeySequence::SelectAll);
        selectAllServersShortcutAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        QObject::connect(selectAllServersShortcutAction, &QAction::triggered, context_.window, [this]() {
            if (context_.serverView != nullptr
                && context_.serverView->model() != nullptr
                && context_.serverView->model()->rowCount() > 0) {
                context_.serverView->selectAll();
            }
        });
        context_.serverView->addAction(selectAllServersShortcutAction);
    }
}

ServerActionsController::ActionState ServerActionsController::buildActionState(const SelectionSnapshot& snapshot) const
{
    const bool hasSelection = !snapshot.selectedItems.isEmpty();
    const bool hasSingleSelection = snapshot.selectedItems.size() == 1;
    const bool hasShareExports = !snapshot.selectedShareLinks.isEmpty();
    const bool canReorder = hasSelection && snapshot.hasMultipleServers;
    const bool canSpeedTest = hasSelection && snapshot.canStartTask;

    ActionState state;
    state.hasSelection = hasSelection;
    state.hasSingleSelection = hasSingleSelection;
    state.hasShareExports = hasShareExports;
    state.canReorder = canReorder;
    state.canSpeedTest = canSpeedTest;
    state.speedTestBlockReason = snapshot.backgroundTaskBlockReason;
    return state;
}

void ServerActionsController::syncActionState(const ActionState& state)
{
    // Every disabled action names its blocker as its tooltip; enabling restores the
    // action's own default tooltip. A greyed-out entry that says nothing reads as
    // broken, and the selection-dependent ones are exactly where a new user looks.
    const auto apply = [this](QAction* action, bool enabled, const QString& disabledReason) {
        if (action == nullptr) {
            return;
        }
        action->setEnabled(enabled);
        action->setToolTip(enabled ? defaultToolTips_.value(action) : disabledReason);
    };
    const QString selectServer = QCoreApplication::translate(
        "ServerActionsController", "Select a server first.");
    const QString selectOneServer = QCoreApplication::translate(
        "ServerActionsController", "Select exactly one server.");
    const QString noShareableSelection = state.hasSelection
        ? QCoreApplication::translate(
              "ServerActionsController", "The selected servers have no shareable form.")
        : selectServer;
    const QString reorderReason = state.hasSelection
        ? QCoreApplication::translate(
              "ServerActionsController", "Add another server to reorder.")
        : selectServer;
    const QString speedTestReason = !state.hasSelection
        ? selectServer
        : state.speedTestBlockReason;

    apply(context_.editServerAction, state.hasSelection, selectServer);
    apply(context_.copyUrlAction, state.hasShareExports, noShareableSelection);
    apply(context_.copyShareLinkAction, state.hasShareExports, noShareableSelection);
    // The two export actions share copyShareLinkAction's condition: a node that cannot produce a
    // share link cannot be exported as one, and the YAML writer skips exactly the same node types
    // (Custom, Unknown), so one flag covers both.
    apply(context_.exportShareLinksAction, state.hasShareExports, noShareableSelection);
    apply(context_.exportClashYamlAction, state.hasShareExports, noShareableSelection);
    apply(context_.removeServerAction, state.hasSelection, selectServer);
    apply(context_.moveServerTopAction, state.canReorder, reorderReason);
    apply(context_.moveServerUpAction, state.canReorder, reorderReason);
    apply(context_.moveServerDownAction, state.canReorder, reorderReason);
    apply(context_.moveServerBottomAction, state.canReorder, reorderReason);
    apply(context_.setDefaultServerAction, state.hasSelection, selectServer);
    apply(context_.setDefaultServerWithTunAction, state.hasSingleSelection, selectOneServer);
    apply(context_.connectSoloServerAction, state.hasSingleSelection, selectOneServer);
    apply(context_.testAction, state.canSpeedTest, speedTestReason);
}

void ServerActionsController::showContextMenu(const QPoint& position)
{
    if (context_.serverView == nullptr || context_.serverView->selectionModel() == nullptr) {
        return;
    }

    const bool ungroupedTabSelected = isUngroupedSubscriptionTabSelected_();
    const QModelIndex clickedIndex = context_.serverView->indexAt(position);
    if (!clickedIndex.isValid()) {
        // A location tab is a grouping view, not the ungrouped scratch pad; adding a server from
        // an empty location panel would hand it a subId the tab cannot answer for, so the add
        // entry stays exclusive to the ungrouped tab as before.
        if (!ungroupedTabSelected || context_.addServerAction == nullptr) {
            return;
        }

        auto* menu = new QMenu(context_.serverView);
        menu->addAction(context_.addServerAction);
        showPopupMenu(menu, context_.serverView->viewport()->mapToGlobal(position));
        return;
    }

    if (!context_.serverView->selectionModel()->isRowSelected(clickedIndex.row(), QModelIndex())) {
        context_.serverView->clearSelection();
        context_.serverView->setCurrentIndex(clickedIndex);
        context_.serverView->selectRow(clickedIndex.row());
    }

    updateActionState_();
    const QStringList selectedIds = selectedServerIds_();
    if (selectedIds.isEmpty()) {
        return;
    }

    // Favorite state drives the toggle's label: any selected row not yet favorited reads "add",
    // otherwise "remove". The flag comes from the window because the rows live in its model.
    const bool anyUnfavorited = anySelectedServerUnfavorited_ ? anySelectedServerUnfavorited_() : true;
    const bool singleSelection = selectedIds.size() == 1;
    auto* menu = new QMenu(context_.serverView);
    // Parented to the menu, not the view: the menu deletes itself when it hides, and an action
    // owned by the view (with its captured id list) would outlive it on every right-click.
    auto* favoriteToggleAction = new QAction(
        anyUnfavorited ? QObject::tr("Add to Favorite") : QObject::tr("Remove from Favorite"),
        menu);
    favoriteToggleAction->setObjectName(QStringLiteral("toggleServerFavoriteAction"));
    QObject::connect(favoriteToggleAction, &QAction::triggered, context_.window, [this, selectedIds, anyUnfavorited]() {
        emit context_.window->toggleServerFavoriteRequested(selectedIds, anyUnfavorited);
    });
    menu->addAction(favoriteToggleAction);
    addLocationMenu(menu, context_.window, selectedIds);

    if (singleSelection) {
        menu->addAction(context_.setDefaultServerAction);
        menu->addAction(context_.setDefaultServerWithTunAction);
        // The group-session escape hatch is only offered while it means something: outside a
        // group session every click already is a single-node activation.
        if (context_.connectSoloServerAction != nullptr
            && locationGroupSessionActive_ && locationGroupSessionActive_()) {
            menu->addAction(context_.connectSoloServerAction);
        }
        menu->addAction(context_.copyUrlAction);
        if (context_.toggleQrPanelAction != nullptr) {
            menu->addAction(context_.toggleQrPanelAction);
        }
        menu->addAction(context_.exportShareLinksAction);
        menu->addAction(context_.exportClashYamlAction);

        if (ungroupedTabSelected) {
            menu->addAction(context_.editServerAction);
            menu->addAction(context_.removeServerAction);
            menu->addSeparator();
            menu->addAction(context_.testAction);
            menu->addSeparator();
            menu->addAction(context_.addServerAction);
        } else {
            menu->addSeparator();
            menu->addAction(context_.testAction);
        }
    } else {
        menu->addAction(context_.copyUrlAction);
        if (context_.toggleQrPanelAction != nullptr) {
            menu->addAction(context_.toggleQrPanelAction);
        }
        // Batch export is most useful with several rows selected, so it belongs in the multi-select
        // menu as well as the single-select one.
        menu->addAction(context_.exportShareLinksAction);
        menu->addAction(context_.exportClashYamlAction);
        menu->addAction(context_.testAction);
        if (ungroupedTabSelected) {
            menu->addSeparator();
            menu->addAction(context_.removeServerAction);
        }
    }

    showPopupMenu(menu, context_.serverView->viewport()->mapToGlobal(position));
}

void ServerActionsController::copySelectedServerUrlsToClipboard(QObject* senderObject)
{
    const QStringList shareLinks = selectedShareLinks_();
    const bool copyShareLinkRequested = senderObject == context_.copyShareLinkAction;
    if (shareLinks.isEmpty()) {
        return;
    }

    if (QApplication::clipboard() != nullptr) {
        QApplication::clipboard()->setText(shareLinks.join(QChar('\n')));
    }

    const QString message = copyShareLinkRequested
        ? QObject::tr("Copied %1 share link(s) to the clipboard.").arg(shareLinks.size())
        : QObject::tr("Copied %1 URL(s) to the clipboard.").arg(shareLinks.size());
    appendLog_(message);
}
