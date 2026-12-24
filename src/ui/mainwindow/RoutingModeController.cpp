#include "ui/mainwindow/RoutingModeController.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QSignalBlocker>

namespace {

// The combo sizes to its longest label instead of a fixed 90px that
// truncated custom routing names at the window's usual ~800px. The cap
// keeps one very long name from pushing START/TUN off the toolbar; past
// it the full label lives in the tooltip and the popup.
constexpr int RoutingComboMinimumWidth = 90;
constexpr int RoutingComboMaximumWidth = 180;
constexpr int RoutingComboChromeWidth = 34;

void fitRoutingComboToLabels(QComboBox* combo)
{
    const QFontMetrics metrics(combo->font());
    int longestLabelWidth = 0;
    for (int index = 0; index < combo->count(); ++index) {
        longestLabelWidth = qMax(
            longestLabelWidth, metrics.horizontalAdvance(combo->itemText(index)));
        combo->setItemData(index, combo->itemText(index), Qt::ToolTipRole);
    }
    const int width = qBound(
        RoutingComboMinimumWidth,
        longestLabelWidth + RoutingComboChromeWidth,
        RoutingComboMaximumWidth);
    combo->setFixedWidth(width);
    combo->setToolTip(combo->currentText());
    if (combo->view() != nullptr) {
        combo->view()->setMinimumWidth(
            qMax(width, longestLabelWidth + RoutingComboChromeWidth));
    }
}

} // namespace

RoutingModeController::RoutingModeController(
    QComboBox* routingModeCombo,
    std::function<void(const QString&)> routingModeSelected,
    QObject* parent)
    : QObject(parent)
    , routingModeCombo_(routingModeCombo)
    , routingModeSelected_(std::move(routingModeSelected))
{
}

void RoutingModeController::setup()
{
    if (routingModeCombo_ == nullptr) {
        return;
    }

    routingModeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    QObject::connect(routingModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (routingModeCombo_ == nullptr || index < 0) {
            return;
        }

        routingModeCombo_->setToolTip(routingModeCombo_->itemText(index));
        routingModeSelected_(routingModeCombo_->itemData(index).toString());
    });
}

void RoutingModeController::setRoutingOptions(const QList<RoutingItem>& routingItems, const QString& routingModeId)
{
    if (routingModeCombo_ == nullptr) {
        return;
    }

    const QSignalBlocker blocker(routingModeCombo_);
    routingModeCombo_->clear();

    for (int index = 0; index < routingItems.size(); ++index) {
        routingModeCombo_->addItem(describeRoutingMode(routingItems.at(index), index), routingItems.at(index).id);
    }

    const int comboIndex = routingModeCombo_->findData(routingModeId);
    routingModeCombo_->setCurrentIndex(comboIndex >= 0 ? comboIndex : (routingModeCombo_->count() > 0 ? 0 : -1));
    fitRoutingComboToLabels(routingModeCombo_);
}

QString RoutingModeController::describeRoutingMode(const RoutingItem& item, int index)
{
    const QString remarks = item.remarks.trimmed();
    if (!remarks.isEmpty()) {
        return remarks;
    }

    return QCoreApplication::translate("MainWindow", "Routing %1").arg(index + 1);
}
