#include "ui/dialogs/SubscriptionSettingsPageWidget.h"

#include "common/SubscriptionAutoUpdateInterval.h"

#include <algorithm>

#include <QAction>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QHash>
#include <QFont>
#include <QLabel>
#include <QPalette>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSpinBox>
#include <QComboBox>
#include <QDateTime>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStringList>
#include <QKeySequence>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include "common/DialogUtils.h"
#include "common/UserAgent.h"
#include "services/SubscriptionUpdateTime.h"
#include "ui/theme/AppTheme.h"

namespace {

constexpr int kEnabledColumn = 0;
constexpr int kUrlColumn = 1;
constexpr int kRemarksColumn = 2;
constexpr int kUserAgentColumn = 3;
constexpr int kUpdatedColumn = 4;
const QString kLegacyUaNekobox = QStringLiteral("Nekobox");
const QString kLegacyUaClashVerge = QStringLiteral("ClashVerge");

int tableRowHeight(const QWidget* widget)
{
    return widget == nullptr ? 0 : widget->fontMetrics().height() + 8;
}

void enableCustomUserAgentInput(QComboBox* combo, const QString& text = QString())
{
    if (combo == nullptr) {
        return;
    }

    auto* lineEdit = new QLineEdit(combo);
    lineEdit->setObjectName(QStringLiteral("uaComboLineEdit"));
    lineEdit->setText(text);
    lineEdit->setFrame(false);
    combo->setLineEdit(lineEdit);
}

QComboBox* createUserAgentCombo(QWidget* parent, const QString& storedValue)
{
    auto* combo = new QComboBox(parent);
    combo->setObjectName(QStringLiteral("uaCombo"));
    combo->setFrame(false);
    combo->addItem(QString());
    for (const QString& label : subscriptionUserAgentPresetLabels()) {
        combo->addItem(label);
    }

    const QString trimmed = storedValue.trimmed();
    if (trimmed.isEmpty()) {
        combo->setCurrentIndex(0);
        enableCustomUserAgentInput(combo);
    } else if (trimmed == kLegacyUaNekobox) {
        combo->setCurrentIndex(combo->findText(QStringLiteral("nekobox")));
    } else if (trimmed == kLegacyUaClashVerge) {
        combo->setCurrentIndex(combo->findText(QStringLiteral("clash verge rev")));
    } else if (combo->findText(trimmed) >= 0) {
        combo->setCurrentIndex(combo->findText(trimmed));
    } else {
        combo->setCurrentIndex(0);
        enableCustomUserAgentInput(combo, trimmed);
    }

    QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), combo, [combo](int index) {
        if (index == 0) {
            enableCustomUserAgentInput(combo);
        } else {
            combo->setEditable(false);
        }
    });

    return combo;
}

bool isValidSubscriptionUrl(const QString& value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QChar(' '))) {
        return false;
    }
    const QUrl url(trimmed);
    const QString scheme = url.scheme().toLower();
    return url.isValid()
        && (scheme == QStringLiteral("http") || scheme == QStringLiteral("https"))
        && !url.host().trimmed().isEmpty()
        && (url.port() == -1 || (url.port() >= 1 && url.port() <= 65535));
}

QString subscriptionDomainFromUrl(const QString& value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    QUrl url(trimmed);
    if (url.host().trimmed().isEmpty() && !trimmed.contains(QStringLiteral("://"))) {
        url = QUrl(QStringLiteral("https://") + trimmed);
    }

    return url.host().trimmed();
}

} // namespace

SubscriptionSettingsPageWidget::SubscriptionSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);

    auto* subscriptionsTitle = new QLabel(tr("Subscriptions"), this);
    subscriptionsTitle->setObjectName(QStringLiteral("settingsSubscriptionsTitle"));
    AppTheme::applyCompactFont(subscriptionsTitle);
    {
        QFont titleFont = subscriptionsTitle->font();
        titleFont.setBold(true);
        subscriptionsTitle->setFont(titleFont);
    }
    layout->addWidget(subscriptionsTitle);

    auto* subscriptionsNote = new QLabel(
        tr("Edits on this page are saved when you click OK. \"Update Selected\" also "
           "runs only after OK, using the saved list. Leave User Agent blank for the "
           "default, or type a custom value in a blank cell."),
        this);
    subscriptionsNote->setObjectName(QStringLiteral("settingsSubscriptionsNote"));
    subscriptionsNote->setWordWrap(true);
    AppTheme::applyCompactFont(subscriptionsNote);
    {
        QPalette notePalette = subscriptionsNote->palette();
        notePalette.setColor(QPalette::WindowText, QColor(AppTheme::mutedTextColor()));
        subscriptionsNote->setPalette(notePalette);
    }
    layout->addWidget(subscriptionsNote);

    table_ = new QTableWidget(this);
    table_->setColumnCount(5);
    table_->setHorizontalHeaderLabels({
        tr("Enabled"),
        QStringLiteral("URL"),
        tr("Remarks"),
        tr("User Agent"),
        tr("Last Updated")
    });
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->verticalHeader()->setVisible(false);
    AppTheme::applyCompactFont(table_);
    AppTheme::applyCompactFont(table_->horizontalHeader());
    const int rowHeight = tableRowHeight(table_);
    table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setDefaultSectionSize(rowHeight);
    table_->verticalHeader()->setMinimumSectionSize(rowHeight);
    table_->horizontalHeader()->setSectionResizeMode(kEnabledColumn, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(kUrlColumn, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(kRemarksColumn, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(kUserAgentColumn, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(kUpdatedColumn, QHeaderView::ResizeToContents);
    const int headerHeight = table_->horizontalHeader()->fontMetrics().height() + 8;
    table_->horizontalHeader()->setDefaultSectionSize(headerHeight);
    table_->horizontalHeader()->setMinimumSectionSize(headerHeight);
    AppTheme::applyServerTableStyle(table_);

    // The scheduled-refresh row. Two fields, no more: the refresh itself is the manual update
    // path on a timer, so there is nothing else to configure -- which is also why this stays a
    // row on the table page rather than growing the table itself (a checkbox and an interval
    // are facts about the whole list, not about any one subscription).
    autoUpdateCheck_ = new QCheckBox(tr("Auto-update subscriptions every"), this);
    autoUpdateIntervalSpin_ = new QSpinBox(this);
    autoUpdateIntervalSpin_->setRange(
        SubscriptionAutoUpdateInterval::kMinimumHours, SubscriptionAutoUpdateInterval::kMaximumHours);
    autoUpdateIntervalSpin_->setSuffix(tr(" h"));
    AppTheme::capSpinBoxWidth(autoUpdateIntervalSpin_);
    autoUpdateCheck_->setToolTip(tr(
        "While enabled, subscriptions older than this interval are refreshed through the same "
        "background path as a manual update (conditional requests, serial batches)."));
    const auto syncAutoUpdateRow = [this]() {
        autoUpdateIntervalSpin_->setEnabled(autoUpdateCheck_->isChecked());
        autoUpdateIntervalSpin_->setToolTip(autoUpdateCheck_->isChecked()
            ? QString()
            : tr("Turn on auto-update first."));
    };
    connect(autoUpdateCheck_, &QCheckBox::toggled, this, syncAutoUpdateRow);
    syncAutoUpdateRow();

    auto* autoUpdateLayout = new QHBoxLayout();
    autoUpdateLayout->addWidget(autoUpdateCheck_);
    autoUpdateLayout->addWidget(autoUpdateIntervalSpin_);
    autoUpdateLayout->addStretch(1);
    layout->addLayout(autoUpdateLayout);

    addButton_ = new QPushButton(tr("Add"), this);
    addButton_->setObjectName(QStringLiteral("settingsSubscriptionAddButton"));
    removeButton_ = new QPushButton(tr("Remove"), this);
    removeButton_->setObjectName(QStringLiteral("settingsSubscriptionRemoveButton"));
    updateButton_ = new QPushButton(tr("Update Selected"), this);
    updateButton_->setObjectName(QStringLiteral("settingsSubscriptionUpdateButton"));
    updateButton_->setToolTip(tr(
        "Marks the selected subscriptions to refresh after you click OK. "
        "Nothing is downloaded while this dialog is open."));
    AppTheme::applyCompactFont({addButton_, removeButton_, updateButton_});

    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->addWidget(addButton_);
    buttonLayout->addWidget(removeButton_);
    buttonLayout->addWidget(updateButton_);
    buttonLayout->addStretch(1);

    layout->addLayout(buttonLayout);
    layout->addWidget(table_);

    // Add is a row, not a subscription: the dialog is an edit buffer and nothing in it reaches the
    // config file until it is accepted. Saving here instead would (a) leave an orphaned
    // subscription behind when the user cancels, (b) persist a URL that is still the placeholder
    // `https://` every row starts as, and (c) break the "apply on OK" rule the rest of the page --
    // and evaluateSettingsDialogApplyPlan() -- is built on. The empty id a new row carries is
    // handled where it shows up: moveSelectedRows() identifies rows by position, so a row with no
    // id yet still moves.
    connect(addButton_, &QPushButton::clicked, this, [this]() {
        appendRow(SubItem{
            QString(),
            QString(),
            QStringLiteral("https://"),
            true,
            QString()});
        updateActionState();
    });
    connect(removeButton_, &QPushButton::clicked, this, [this]() {
        removeSelectedRows();
    });
    connect(updateButton_, &QPushButton::clicked, this, &SubscriptionSettingsPageWidget::updateRequested);
    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        updateActionState();
    });
    connect(table_, &QTableWidget::itemChanged, this, [](QTableWidgetItem* item) {
        if (item != nullptr && item->column() == kUrlColumn) {
            item->setForeground(QBrush());
            item->setToolTip(QString());
        }
    });

    // Order actions are shared by the right-click menu and, through their shortcuts, the table
    // itself: the server table binds T/B/U/D for the same four moves, and a subscription row is
    // still a row in a list.
    const auto createMoveAction = [this](
                                      const QString& text,
                                      const QString& objectName,
                                      SubscriptionOrder::MoveOperation operation,
                                      const QList<QKeySequence>& shortcuts) {
        auto* action = new QAction(text, this);
        action->setObjectName(objectName);
        action->setShortcuts(shortcuts);
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        connect(action, &QAction::triggered, this, [this, operation]() {
            moveSelectedRows(operation);
        });
        table_->addAction(action);
        return action;
    };
    moveTopAction_ = createMoveAction(
        tr("Move To Top"), QStringLiteral("moveSubscriptionTopAction"),
        SubscriptionOrder::MoveOperation::Top, {QKeySequence(Qt::Key_T)});
    moveUpAction_ = createMoveAction(
        tr("Move Up"), QStringLiteral("moveSubscriptionUpAction"),
        SubscriptionOrder::MoveOperation::Up, {QKeySequence(Qt::Key_U)});
    moveDownAction_ = createMoveAction(
        tr("Move Down"), QStringLiteral("moveSubscriptionDownAction"),
        SubscriptionOrder::MoveOperation::Down, {QKeySequence(Qt::Key_D)});
    moveBottomAction_ = createMoveAction(
        tr("Move To Bottom"), QStringLiteral("moveSubscriptionBottomAction"),
        SubscriptionOrder::MoveOperation::Bottom, {QKeySequence(Qt::Key_B)});

    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table_, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) {
        showTableContextMenu(position);
    });
}

QString SubscriptionSettingsPageWidget::resolveUserAgent(const QString& storedValue)
{
    return resolveSubscriptionUserAgent(storedValue);
}

void SubscriptionSettingsPageWidget::setSubscriptions(const QList<SubItem>& items)
{
    items_ = items;
    reloadTable();
    refreshLastUpdatedColumn();
}

void SubscriptionSettingsPageWidget::setServerCounts(
    const QHash<QString, int>& countsBySubscriptionId)
{
    serverCountBySubscriptionId_ = countsBySubscriptionId;
}

void SubscriptionSettingsPageWidget::removeSelectedRows()
{
    QList<int> rows = selectedRows();
    if (rows.isEmpty()) {
        return;
    }
    if (!confirmRemoveSavedSubscriptions(rows)) {
        return;
    }
    std::sort(rows.begin(), rows.end(), [](int lhs, int rhs) {
        return lhs > rhs;
    });
    for (const int row : rows) {
        table_->removeRow(row);
    }
    updateActionState();
}

bool SubscriptionSettingsPageWidget::confirmRemoveSavedSubscriptions(
    const QList<int>& rows)
{
    // Only a saved subscription (one with an id) is a loss worth asking
    // about: a row added on this page has nothing behind it yet, and the
    // whole page is still an edit buffer the dialog's Cancel discards.
    // The question is asked here, at the click, rather than in validate():
    // validate() runs for every page on OK and again for the failing page,
    // so a confirmation inside it would ask twice and turn "No" into a
    // validation error. This matches the tab context menu, which asks
    // before deleting.
    QStringList savedNames;
    int affectedServers = 0;
    for (const int row : rows) {
        const QString id = subscriptionIdAtRow(row);
        if (id.isEmpty()) {
            continue;
        }
        QString name;
        if (QTableWidgetItem* remarksItem = table_->item(row, kRemarksColumn)) {
            name = remarksItem->text().trimmed();
        }
        savedNames.append(name.isEmpty() ? id : name);
        affectedServers += serverCountBySubscriptionId_.value(id, 0);
    }
    if (savedNames.isEmpty()) {
        return true;
    }

    // The servers are not deleted with the subscription on this path --
    // applying the dialog replaces the subscription list only, and the
    // servers stay, ungrouped -- so the sentence says exactly that, with
    // the count the user is about to orphan.
    const QString text = savedNames.size() == 1
        ? tr("Remove subscription \"%1\"? %2 server(s) belong to it. "
             "The servers stay, but they lose their subscription grouping "
             "when you click OK.")
              .arg(savedNames.constFirst())
              .arg(affectedServers)
        : tr("Remove %1 subscriptions? %2 server(s) belong to them. "
             "The servers stay, but they lose their subscription grouping "
             "when you click OK.")
              .arg(savedNames.size())
              .arg(affectedServers);
    return DialogUtils::askYesNoQuestion(
               this, tr("Remove Subscription"), text, QMessageBox::No)
        == QMessageBox::Yes;
}

QList<SubItem> SubscriptionSettingsPageWidget::subscriptions() const
{
    QList<SubItem> items;
    const int rowCount = table_ == nullptr ? 0 : table_->rowCount();
    for (int row = 0; row < rowCount; ++row) {
        auto* enabledItem = table_->item(row, kEnabledColumn);
        auto* urlItem = table_->item(row, kUrlColumn);
        auto* remarksItem = table_->item(row, kRemarksColumn);

        SubItem item;
        if (remarksItem != nullptr) {
            item.id = remarksItem->data(Qt::UserRole).toString();
            item.remarks = remarksItem->text().trimmed();
        }
        item.enabled = enabledItem == nullptr || enabledItem->checkState() == Qt::Checked;
        item.url = urlItem == nullptr ? QString() : urlItem->text().trimmed();
        const QString subscriptionDomain = subscriptionDomainFromUrl(item.url);
        if (subscriptionDomain.isEmpty()) {
            continue;
        }
        if (item.remarks.isEmpty()) {
            item.remarks = subscriptionDomain;
        }
        item.userAgent = userAgentAtRow(row);
        // This table edits five columns; the rest of a SubItem is server state the page never
        // showed. Rebuilding the struct from the table alone reset `etag`/`lastModified` (forcing a
        // full download on the next refresh) and `failStreak` (losing the back-off) every time the
        // dialog was opened and confirmed, even with nothing changed.
        carryServerState(item.id, item);

        items.append(item);
    }

    return items;
}

bool SubscriptionSettingsPageWidget::validate(QString* errorMessage)
{
    // An invalid URL used to be dropped silently by subscriptions(), so a
    // typo deleted the subscription on OK. Block instead, and point at the
    // row: the user can fix it or remove the row deliberately.
    int firstInvalidRow = -1;
    const int rowCount = table_ == nullptr ? 0 : table_->rowCount();
    // Marking a cell emits itemChanged, which would clear the mark again and
    // count as a user edit for dirty tracking.
    const QSignalBlocker blocker(table_);
    for (int row = 0; row < rowCount; ++row) {
        QTableWidgetItem* urlItem = table_->item(row, kUrlColumn);
        if (urlItem == nullptr) {
            continue;
        }
        const bool valid = isValidSubscriptionUrl(urlItem->text());
        urlItem->setForeground(valid ? QBrush() : QBrush(QColor(AppTheme::errorColor())));
        urlItem->setToolTip(valid
            ? QString()
            : tr("Enter a full http:// or https:// subscription URL, or remove this row."));
        if (!valid && firstInvalidRow < 0) {
            firstInvalidRow = row;
        }
    }
    if (firstInvalidRow >= 0) {
        if (errorMessage != nullptr) {
            *errorMessage = tr(
                "Subscription row %1 does not have a valid URL. Enter a full http:// or "
                "https:// address, or remove the row. It will not be saved as it is.")
                                .arg(firstInvalidRow + 1);
        }
        table_->setCurrentCell(firstInvalidRow, kUrlColumn);
        table_->scrollToItem(table_->item(firstInvalidRow, kUrlColumn));
        table_->setFocus();
        return false;
    }
    return true;
}

QList<int> SubscriptionSettingsPageWidget::selectedRows() const
{
    QList<int> rows;
    if (table_ == nullptr || table_->selectionModel() == nullptr) {
        return rows;
    }

    const QModelIndexList indexes = table_->selectionModel()->selectedRows();
    for (const QModelIndex& index : indexes) {
        rows.append(index.row());
    }

    std::sort(rows.begin(), rows.end());
    return rows;
}

void SubscriptionSettingsPageWidget::setAutoUpdate(bool enabled, int intervalHours)
{
    if (autoUpdateCheck_ != nullptr) {
        autoUpdateCheck_->setChecked(enabled);
    }
    if (autoUpdateIntervalSpin_ != nullptr) {
        autoUpdateIntervalSpin_->setValue(SubscriptionAutoUpdateInterval::normalizedHours(intervalHours));
    }
}

bool SubscriptionSettingsPageWidget::autoUpdateEnabled() const
{
    return autoUpdateCheck_ != nullptr && autoUpdateCheck_->isChecked();
}

int SubscriptionSettingsPageWidget::autoUpdateIntervalHours() const
{
    return SubscriptionAutoUpdateInterval::normalizedHours(
        autoUpdateIntervalSpin_ == nullptr ? 0 : autoUpdateIntervalSpin_->value());
}

void SubscriptionSettingsPageWidget::reloadTable()
{
    const QSignalBlocker blocker(table_);
    table_->setRowCount(0);

    for (const SubItem& item : items_) {
        appendRow(item);
    }

    updateActionState();
}

void SubscriptionSettingsPageWidget::appendRow(const SubItem& item)
{
    const int row = table_->rowCount();
    table_->insertRow(row);

    auto* enabledItem = new QTableWidgetItem();
    enabledItem->setFlags(enabledItem->flags() | Qt::ItemIsUserCheckable);
    enabledItem->setCheckState(item.enabled ? Qt::Checked : Qt::Unchecked);

    auto* remarksItem = new QTableWidgetItem(item.remarks);
    remarksItem->setData(Qt::UserRole, item.id);

    auto* urlItem = new QTableWidgetItem(item.url);
    auto* userAgentItem = new QTableWidgetItem();
    // Read-only on purpose: this is a fact about the last refresh, not a field to be typed. The
    // relative wording ("3 h ago") is what the user is asking for; the exact moment lives in the
    // tooltip, which is where an absolute time belongs in a table that is scanned, not read.
    auto* updatedItem = new QTableWidgetItem(
        SubscriptionUpdateTime::cellText(item.lastUpdatedAtMs, QDateTime::currentMSecsSinceEpoch()));
    updatedItem->setFlags(updatedItem->flags() & ~Qt::ItemIsEditable);
    if (item.lastUpdatedAtMs > 0) {
        updatedItem->setToolTip(SubscriptionUpdateTime::absoluteLabel(item.lastUpdatedAtMs));
    }

    table_->setItem(row, kEnabledColumn, enabledItem);
    table_->setItem(row, kUrlColumn, urlItem);
    table_->setItem(row, kRemarksColumn, remarksItem);
    table_->setItem(row, kUserAgentColumn, userAgentItem);
    table_->setItem(row, kUpdatedColumn, updatedItem);
    table_->setCellWidget(row, kUserAgentColumn, createUserAgentCombo(table_, item.userAgent));
}

void SubscriptionSettingsPageWidget::carryServerState(const QString& id, SubItem& item) const
{
    const QString normalizedId = id.trimmed();
    if (normalizedId.isEmpty()) {
        return;
    }

    const auto stored = std::find_if(
        items_.cbegin(),
        items_.cend(),
        [&normalizedId](const SubItem& candidate) {
            return candidate.id.trimmed() == normalizedId;
        });
    if (stored == items_.cend()) {
        return;
    }

    item.etag = stored->etag;
    item.lastModified = stored->lastModified;
    item.failStreak = stored->failStreak;
    item.lastUpdatedAtMs = stored->lastUpdatedAtMs;
}

void SubscriptionSettingsPageWidget::refreshLastUpdatedColumn()
{
    if (table_ == nullptr) {
        return;
    }

    // Re-derived from the clock on every show rather than cached with the row. A settings dialog
    // can sit open across a background update, and a cell computed once in appendRow() then
    // reports the moment the dialog was built as if it were the moment of the refresh -- the one
    // number in the table that goes stale on its own.
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const int rowCount = table_->rowCount();
    // Rewriting the relative-time cells is not a user edit.
    const QSignalBlocker blocker(table_);
    for (int row = 0; row < rowCount; ++row) {
        QString id;
        if (QTableWidgetItem* remarksItem = table_->item(row, kRemarksColumn)) {
            id = remarksItem->data(Qt::UserRole).toString().trimmed();
        }

        qint64 updatedAtMs = 0;
        for (const SubItem& item : items_) {
            if (item.id.trimmed() == id) {
                updatedAtMs = item.lastUpdatedAtMs;
                break;
            }
        }

        QTableWidgetItem* updatedItem = table_->item(row, kUpdatedColumn);
        if (updatedItem == nullptr) {
            // A row added through the Add button has no SubItem behind it yet, so the cell did not
            // exist; it reads "-" (never updated) like any other new subscription.
            updatedItem = new QTableWidgetItem();
            updatedItem->setFlags(updatedItem->flags() & ~Qt::ItemIsEditable);
            table_->setItem(row, kUpdatedColumn, updatedItem);
        }
        updatedItem->setText(SubscriptionUpdateTime::cellText(updatedAtMs, nowMs));
        updatedItem->setToolTip(updatedAtMs > 0 ? SubscriptionUpdateTime::absoluteLabel(updatedAtMs) : QString());
    }
}

void SubscriptionSettingsPageWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshLastUpdatedColumn();
}

QString SubscriptionSettingsPageWidget::userAgentAtRow(int row) const
{
    if (table_ == nullptr || row < 0 || row >= table_->rowCount()) {
        return {};
    }

    if (auto* combo = qobject_cast<QComboBox*>(table_->cellWidget(row, kUserAgentColumn))) {
        return combo->currentText().trimmed();
    }
    if (auto* wrapper = table_->cellWidget(row, kUserAgentColumn)) {
        if (auto* combo = wrapper->findChild<QComboBox*>(QStringLiteral("uaCombo"))) {
            return combo->currentText().trimmed();
        }
    }

    auto* userAgentItem = table_->item(row, kUserAgentColumn);
    return userAgentItem == nullptr ? QString() : userAgentItem->text().trimmed();
}

void SubscriptionSettingsPageWidget::moveSelectedRows(SubscriptionOrder::MoveOperation operation)
{
    if (table_ == nullptr) {
        return;
    }

    // The persisted order lives in the table, and a move is a reordering of its rows -- including
    // rows the user added a moment ago and whose URL is still being typed. Rebuilding the
    // SubItems first would drop those, so the move is expressed as a row permutation.
    //
    // A row's identity here is its slot in the list, not its subscription id: a freshly added row
    // carries no id until it is saved, and a run of blank ids can move nothing. The permutation
    // returns old row numbers in their new order, so every lookup below starts from a row number.
    const int rowCount = table_->rowCount();
    QList<int> selectedRowNumbers = selectedRows();
    if (selectedRowNumbers.isEmpty()) {
        return;
    }

    QStringList orderedRows;
    orderedRows.reserve(rowCount);
    for (int row = 0; row < rowCount; ++row) {
        orderedRows.append(QString::number(row));
    }

    QStringList selectedIdentities;
    selectedIdentities.reserve(selectedRowNumbers.size());
    for (int row : selectedRowNumbers) {
        selectedIdentities.append(QString::number(row));
    }

    if (!SubscriptionOrder::moveKeys(orderedRows, selectedIdentities, operation)) {
        return;
    }

    QList<int> newOrder;
    newOrder.reserve(orderedRows.size());
    for (const QString& identity : orderedRows) {
        newOrder.append(identity.toInt());
    }

    const int previousCurrentRow = table_->currentRow();
    const int currentRowAfterMove = newOrder.indexOf(previousCurrentRow);
    const QStringList selectedIds = selectedSubscriptionIds();
    const int currentColumn = table_->currentColumn();

    {
        const QSignalBlocker blocker(table_);
        moveRowsToOrder(newOrder);
    }

    // The permutation rebuilds the rows it moved, so the selection the move was made from is gone.
    // Restoring it is what makes a second press of U/D (a shortcut, not a menu item -- the menu
    // re-selects on right-click) act on the same rows instead of on row 0. The current cell comes
    // first: selecting a cell also selects it, and doing that afterwards would leave one extra
    // cell selected next to the rows.
    table_->clearSelection();
    if (currentRowAfterMove >= 0 && currentRowAfterMove < table_->rowCount()) {
        const int column = currentColumn < 0 ? 0 : currentColumn;
        table_->setCurrentCell(currentRowAfterMove, column);
        table_->selectionModel()->select(
            table_->model()->index(currentRowAfterMove, column),
            QItemSelectionModel::Deselect);
    }
    // The rows the move was made from are named the way they were read. A row that already had a
    // subscription id still has the same one, so the id finds it; a row added a moment ago has none,
    // and only its position can say where it went.
    const auto selectRowForId = [this](const QString& id) {
        for (int row = 0; row < table_->rowCount(); ++row) {
            if (subscriptionIdAtRow(row) == id) {
                table_->selectionModel()->select(
                    table_->model()->index(row, 0),
                    QItemSelectionModel::Select | QItemSelectionModel::Rows);
                return;
            }
        }
    };

    const auto selectRowAt = [this](int row) {
        if (row >= 0 && row < table_->rowCount()) {
            table_->selectionModel()->select(
                table_->model()->index(row, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
    };

    if (selectedIds.size() == selectedRowNumbers.size()) {
        for (const QString& id : selectedIds) {
            selectRowForId(id);
        }
    } else {
        for (int previousRow : selectedRowNumbers) {
            selectRowAt(newOrder.indexOf(previousRow));
        }
    }
    updateActionState();
}

QStringList SubscriptionSettingsPageWidget::selectedSubscriptionIds() const
{
    QStringList ids;
    for (int row : selectedRows()) {
        const QString id = subscriptionIdAtRow(row);
        if (!id.isEmpty()) {
            ids.append(id);
        }
    }
    return ids;
}

void SubscriptionSettingsPageWidget::showTableContextMenu(const QPoint& position)
{
    if (table_ == nullptr || table_->selectionModel() == nullptr) {
        return;
    }

    const QModelIndex clickedIndex = table_->indexAt(position);
    if (clickedIndex.isValid()
        && !table_->selectionModel()->isRowSelected(clickedIndex.row(), QModelIndex())) {
        table_->clearSelection();
        table_->selectRow(clickedIndex.row());
        table_->setCurrentIndex(clickedIndex);
    }

    updateActionState();
    // A row added from this page has no id until it is saved, so its "is anything selected" answer
    // has to be about rows, not about ids. Asking about ids refused to open the menu for exactly
    // the rows the move was rewritten to handle.
    if (selectedRows().isEmpty()) {
        return;
    }

    auto* menu = new QMenu(table_);
    menu->setObjectName(QStringLiteral("subscriptionRowContextMenu"));
    menu->addAction(moveUpAction_);
    menu->addAction(moveDownAction_);
    menu->addAction(moveTopAction_);
    menu->addAction(moveBottomAction_);
    QObject::connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    menu->popup(table_->viewport()->mapToGlobal(position));
}

QString SubscriptionSettingsPageWidget::subscriptionIdAtRow(int row) const
{
    if (table_ == nullptr || row < 0 || row >= table_->rowCount()) {
        return {};
    }

    auto* remarksItem = table_->item(row, kRemarksColumn);
    return remarksItem == nullptr ? QString() : remarksItem->data(Qt::UserRole).toString().trimmed();
}

void SubscriptionSettingsPageWidget::moveRowsToOrder(const QList<int>& newOrder)
{
    // QTableWidget cannot permute rows, and removeRow() deletes the row's cell widget -- the user
    // agent combo. The rows therefore travel through this container: each is taken out as a bundle
    // of items plus its cell widget, and the bundles are put back at the positions `newOrder`
    // names. `newOrder.at(destination)` is the row that belongs at `destination`.
    //
    // Only rows that actually move travel. A middle-row move otherwise takes the whole table
    // apart -- every item re-parented and every combo re-created -- for a result that is mostly
    // the same table.
    QList<int> movedRows;
    movedRows.reserve(newOrder.size());
    for (int destination = 0; destination < newOrder.size(); ++destination) {
        if (newOrder.at(destination) != destination) {
            movedRows.append(newOrder.at(destination));
        }
    }
    if (movedRows.isEmpty()) {
        return;
    }

    struct RowBundle {
        QList<QTableWidgetItem*> items;
        QWidget* cellWidget = nullptr;
    };

    const int columnCount = table_->columnCount();
    QHash<int, RowBundle> bundles;
    for (int row : movedRows) {
        RowBundle bundle;
        bundle.items.reserve(columnCount);
        for (int column = 0; column < columnCount; ++column) {
            // takeItem() hands ownership over, so the items survive the row's removal.
            bundle.items.append(table_->takeItem(row, column));
        }
        bundle.cellWidget = table_->cellWidget(row, kUserAgentColumn);
        if (bundle.cellWidget != nullptr) {
            // Detached so the bundle owns it: removeRow() destroys whatever the row still points
            // at, and rows shift up as others are removed, so a later row can share the index of
            // a row whose widget is already in a bundle.
            bundle.cellWidget->setParent(nullptr);
        }
        bundles.insert(row, bundle);
    }

    QList<int> rowsToRemove = movedRows;
    std::sort(rowsToRemove.begin(), rowsToRemove.end(), [](int left, int right) { return left > right; });
    for (int row : rowsToRemove) {
        table_->removeRow(row);
    }

    for (int destination = 0; destination < newOrder.size(); ++destination) {
        const auto bundle = bundles.find(newOrder.at(destination));
        if (bundle == bundles.end()) {
            continue;
        }

        table_->insertRow(destination);
        for (int column = 0; column < columnCount; ++column) {
            if (QTableWidgetItem* item = bundle->items.at(column)) {
                table_->setItem(destination, column, item);
            }
        }
        if (bundle->cellWidget != nullptr) {
            table_->setCellWidget(destination, kUserAgentColumn, bundle->cellWidget);
        }
    }
}

void SubscriptionSettingsPageWidget::updateActionState()
{
    const bool hasSelection = !selectedRows().isEmpty();
    if (removeButton_ != nullptr) {
        removeButton_->setEnabled(hasSelection);
        removeButton_->setToolTip(hasSelection
            ? QString()
            : tr("Select a subscription first."));
    }
    if (updateButton_ != nullptr) {
        updateButton_->setEnabled(hasSelection);
        if (!hasSelection) {
            updateButton_->setToolTip(tr("Select a subscription first."));
        } else {
            updateButton_->setToolTip(tr(
                "Marks the selected subscriptions to refresh after you click OK. "
                "Nothing is downloaded while this dialog is open."));
        }
    }

    // The order actions are reachable as shortcuts as well as through the menu, so the edge cases
    // ("nothing to swap with") are disabled here rather than silently doing nothing.
    const bool canMove = hasSelection && table_ != nullptr && table_->rowCount() > 1;
    for (QAction* action : {moveTopAction_, moveUpAction_, moveDownAction_, moveBottomAction_}) {
        if (action != nullptr) {
            action->setEnabled(canMove);
        }
    }
}
