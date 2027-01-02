#pragma once

#include <QHash>
#include <QList>
#include <QWidget>

#include "common/SubscriptionOrder.h"
#include "domain/models/SubItem.h"

class QAction;
class QCheckBox;
class QPoint;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QTableWidget;

class SubscriptionSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit SubscriptionSettingsPageWidget(QWidget* parent = nullptr);

    void setSubscriptions(const QList<SubItem>& items);
    // How many servers belong to each subscription id, for the removal
    // confirmation: the page edits subscriptions only, so the dialog (which
    // holds the whole config) supplies the counts. A row added on this page
    // has no id and no servers, and removes without asking.
    void setServerCounts(const QHash<QString, int>& countsBySubscriptionId);
    QList<SubItem> subscriptions() const;
    QList<int> selectedRows() const;
    // What "Update Selected" means, captured when the button is pressed. A row number is not an
    // identity: the table is reorderable, so by the time the dialog is accepted the same number can
    // address a different subscription. Ids survive the move, and a row added here has none yet --
    // which is the correct answer, since it has nothing to update.
    QStringList selectedSubscriptionIds() const;

    // The scheduled-refresh row above the table. The dialog reads these on accept (the page is
    // an edit buffer like every other field here) and the values reach the plan through
    // SettingsDialogApplyPlan's general-field comparison.
    void setAutoUpdate(bool enabled, int intervalHours);
    bool autoUpdateEnabled() const;
    bool validate(QString* errorMessage);
    int autoUpdateIntervalHours() const;

    static QString resolveUserAgent(const QString& storedValue);

signals:
    void updateRequested();

protected:
    // The "Last Updated" cells are relative ("3 h ago"), so they are recomputed whenever the page
    // is shown. A settings dialog can be left open across a background update, and a value baked
    // in at build time reports the dialog's own age as the subscription's.
    void showEvent(QShowEvent* event) override;

private:
    void reloadTable();
    void appendRow(const SubItem& item);
    // Rewrites every row's "Last Updated" text against the current clock.
    void refreshLastUpdatedColumn();
    // Copies the fields the table does not show (HTTP cache validators, the failure streak and the
    // last refresh time) from the subscription this row was loaded from.
    void carryServerState(const QString& id, SubItem& item) const;
    QString userAgentAtRow(int row) const;
    QString subscriptionIdAtRow(int row) const;
    // Rearranges the row widgets in place: `newOrder` lists the current rows in the order they
    // should end up in.
    void moveRowsToOrder(const QList<int>& newOrder);
    void updateActionState();
    // Reorders the rows the table owns. The table is the live edit buffer for the dialog, so
    // moving a row here rearranges the persisted order only when the dialog is accepted; a cancel
    // leaves the saved list untouched. Hidden rows are ordinary rows here -- this page is the only
    // place a subscription without a tab can be placed, so nothing about the move is conditional on
    // the Enabled checkbox.
    void moveSelectedRows(SubscriptionOrder::MoveOperation operation);
    void showTableContextMenu(const QPoint& position);
    // Removes the selected rows, asking first when any of them is a saved
    // subscription (the tab context menu's delete asks; this page used to
    // remove silently and the loss only surfaced on OK).
    void removeSelectedRows();
    bool confirmRemoveSavedSubscriptions(const QList<int>& rows);

    QList<SubItem> items_;
    QHash<QString, int> serverCountBySubscriptionId_;
    QTableWidget* table_ = nullptr;
    QCheckBox* autoUpdateCheck_ = nullptr;
    QSpinBox* autoUpdateIntervalSpin_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* removeButton_ = nullptr;
    QPushButton* updateButton_ = nullptr;
    QAction* moveTopAction_ = nullptr;
    QAction* moveUpAction_ = nullptr;
    QAction* moveDownAction_ = nullptr;
    QAction* moveBottomAction_ = nullptr;
};
