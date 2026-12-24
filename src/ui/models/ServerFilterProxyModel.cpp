#include "ui/models/ServerFilterProxyModel.h"

#include <QAbstractItemModel>
#include <QCollator>
#include <QRegularExpression>

#include "appcore/LocationCatalog.h"
#include "ui/models/ServerTableResultMetric.h"
#include "ui/models/ServerTableModel.h"

namespace {

enum ServerColumn {
    DefaultColumn = 0,
    TypeColumn,
    RemarksColumn,
    AddressColumn,
    TestResultColumn
};

// Natural, locale-aware text order: "node2" before "node10", case folded by
// the collator rather than by lower-casing (which is wrong for some locales'
// alphabets). Empty text always sorts last in ascending order, so a row with
// no alias/address does not jump to the top of the list.
int compareText(const QString& left, const QString& right)
{
    const QString trimmedLeft = left.trimmed();
    const QString trimmedRight = right.trimmed();
    if (trimmedLeft.isEmpty() != trimmedRight.isEmpty()) {
        return trimmedLeft.isEmpty() ? 1 : -1;
    }
    if (trimmedLeft.isEmpty()) {
        return 0;
    }

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const int comparison = collator.compare(trimmedLeft, trimmedRight);
    if (comparison < 0) {
        return -1;
    }
    if (comparison > 0) {
        return 1;
    }

    return 0;
}

template<typename T>
int compareValues(const T& left, const T& right)
{
    if (left < right) {
        return -1;
    }
    if (right < left) {
        return 1;
    }

    return 0;
}

int resultKindRank(ServerTableResultMetric::Kind kind)
{
    switch (kind) {
    case ServerTableResultMetric::Kind::Latency:
        return 0;
    case ServerTableResultMetric::Kind::Speed:
        return 1;
    case ServerTableResultMetric::Kind::Failure:
        return 2;
    case ServerTableResultMetric::Kind::None:
    default:
        return 3;
    }
}

// Ascending order is "best first" for both result forms, which is the order a
// first header click should produce: latency ascending is fastest first, so
// bandwidth has to run descending (largest first) to mean the same thing.
// Sorting bandwidth numerically ascending put the slowest node on top, the
// exact opposite of the latency column sharing the same header. Parsed
// results outrank failures, and an untested row sorts last.
int compareTestResults(const QString& left, const QString& right)
{
    const ServerTableResultMetric::Metric leftMetric = ServerTableResultMetric::parse(left);
    const ServerTableResultMetric::Metric rightMetric = ServerTableResultMetric::parse(right);

    const int rankComparison = compareValues(resultKindRank(leftMetric.kind), resultKindRank(rightMetric.kind));
    if (rankComparison != 0) {
        return rankComparison;
    }

    switch (leftMetric.kind) {
    case ServerTableResultMetric::Kind::Latency:
        return compareValues(leftMetric.value, rightMetric.value);
    case ServerTableResultMetric::Kind::Speed:
        return compareValues(rightMetric.value, leftMetric.value);
    case ServerTableResultMetric::Kind::Failure:
        return compareText(left, right);
    case ServerTableResultMetric::Kind::None:
    default:
        return 0;
    }
}

} // namespace

ServerFilterProxyModel::ServerFilterProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent)
{
}

void ServerFilterProxyModel::setKnownSubscriptionIds(const QSet<QString>& subscriptionIds)
{
    if (knownSubscriptionIds_ == subscriptionIds) {
        return;
    }

    knownSubscriptionIds_ = subscriptionIds;
    invalidateFilter();
}

void ServerFilterProxyModel::setSubscriptionFilterMode(SubscriptionFilterMode mode, QString subscriptionId)
{
    subscriptionId = subscriptionId.trimmed();
    if (subscriptionFilterMode_ == mode && subscriptionId_ == subscriptionId) {
        return;
    }

    subscriptionFilterMode_ = mode;
    subscriptionId_ = std::move(subscriptionId);
    invalidateFilter();
}

QString ServerFilterProxyModel::subscriptionId() const
{
    return subscriptionId_;
}

void ServerFilterProxyModel::setLocationFilterMode(LocationFilterMode mode, QString locationId)
{
    locationId = locationId.trimmed();
    if (locationModeActive_ && locationFilterMode_ == mode && locationId_ == locationId) {
        return;
    }

    locationModeActive_ = true;
    locationFilterMode_ = mode;
    locationId_ = std::move(locationId);
    invalidateFilter();
}

void ServerFilterProxyModel::clearLocationFilterMode()
{
    if (!locationModeActive_) {
        return;
    }

    locationModeActive_ = false;
    invalidateFilter();
}

QVariant ServerFilterProxyModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return {};
    }

    if (role == Qt::DisplayRole && index.column() == DefaultColumn) {
        const QModelIndex sourceIndex = mapToSource(index);
        if (!sourceIndex.isValid()) {
            return {};
        }

        const auto* tableModel = qobject_cast<const ServerTableModel*>(sourceModel());
        const ServerTableRow* item = tableModel == nullptr ? nullptr : tableModel->itemAt(sourceIndex.row());
        if (tableModel != nullptr && item != nullptr
            && !tableModel->currentIndexId().isEmpty()
            && item->indexId == tableModel->currentIndexId()) {
            return {};
        }

        return QVariant(QString::number(index.row() + 1));
    }

    return QSortFilterProxyModel::data(index, role);
}

bool ServerFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const auto* tableModel = qobject_cast<const ServerTableModel*>(sourceModel());
    const ServerTableRow* item = tableModel == nullptr ? nullptr : tableModel->itemAt(sourceRow);
    if (item == nullptr) {
        return false;
    }

    if (locationModeActive_) {
        if (!matchesLocationFilter(item->locationOverride, item->displayName, item->favorite)) {
            return false;
        }
    } else if (!matchesSubscriptionFilter(item->subId)) {
        return false;
    }

    return matchesTextFilter(sourceRow, sourceParent);
}

bool ServerFilterProxyModel::lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const
{
    const auto* tableModel = qobject_cast<const ServerTableModel*>(sourceModel());
    const ServerTableRow* leftItem = tableModel == nullptr ? nullptr : tableModel->itemAt(sourceLeft.row());
    const ServerTableRow* rightItem = tableModel == nullptr ? nullptr : tableModel->itemAt(sourceRight.row());
    if (tableModel == nullptr || leftItem == nullptr || rightItem == nullptr) {
        return QSortFilterProxyModel::lessThan(sourceLeft, sourceRight);
    }

    int comparison = 0;
    switch (sourceLeft.column()) {
    case DefaultColumn:
        comparison = compareValues(sourceLeft.row(), sourceRight.row());
        break;
    case TypeColumn:
        comparison = compareText(configTypeDisplayName(leftItem->configType), configTypeDisplayName(rightItem->configType));
        break;
    case RemarksColumn:
        comparison = compareText(leftItem->displayName, rightItem->displayName);
        break;
    case AddressColumn:
        comparison = compareText(leftItem->address, rightItem->address);
        if (comparison == 0) {
            comparison = compareValues(leftItem->port, rightItem->port);
        }
        break;
    case TestResultColumn:
        comparison = compareTestResults(leftItem->testResult, rightItem->testResult);
        break;
    default:
        comparison = compareText(sourceLeft.data(Qt::DisplayRole).toString(), sourceRight.data(Qt::DisplayRole).toString());
        break;
    }

    if (comparison == 0) {
        comparison = compareValues(sourceLeft.row(), sourceRight.row());
    }
    if (comparison == 0) {
        comparison = compareText(leftItem->indexId, rightItem->indexId);
    }

    return comparison < 0;
}

bool ServerFilterProxyModel::matchesSubscriptionFilter(const QString& subscriptionId) const
{
    const QString trimmedSubscriptionId = subscriptionId.trimmed();

    switch (subscriptionFilterMode_) {
    case SubscriptionFilterMode::Ungrouped:
        return trimmedSubscriptionId.isEmpty() || !knownSubscriptionIds_.contains(trimmedSubscriptionId);
    case SubscriptionFilterMode::Subscription:
        return !subscriptionId_.isEmpty() && trimmedSubscriptionId == subscriptionId_;
    default:
        return true;
    }
}

bool ServerFilterProxyModel::matchesLocationFilter(
    const QString& locationOverride,
    const QString& displayName,
    bool favorite) const
{
    switch (locationFilterMode_) {
    case LocationFilterMode::Favorite:
        return favorite;
    case LocationFilterMode::Location:
        return !locationId_.isEmpty()
            && LocationCatalog::resolvedLocationId(locationOverride, displayName) == locationId_;
    default:
        return true;
    }
}

bool ServerFilterProxyModel::matchesTextFilter(int sourceRow, const QModelIndex& sourceParent) const
{
    const QRegularExpression expression = filterRegularExpression();
    if (expression.pattern().trimmed().isEmpty()) {
        return true;
    }

    if (sourceModel() == nullptr) {
        return false;
    }

    for (int column = 0; column < sourceModel()->columnCount(sourceParent); ++column) {
        const QString text = sourceModel()->index(sourceRow, column, sourceParent).data(Qt::DisplayRole).toString();
        if (expression.match(text).hasMatch()) {
            return true;
        }
    }

    return false;
}
