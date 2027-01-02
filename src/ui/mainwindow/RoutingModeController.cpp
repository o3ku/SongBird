#include "ui/mainwindow/RoutingModeController.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QToolButton>
#include <QVariant>

#include "ui/theme/AppTheme.h"

namespace {

const QString kRuleId = QStringLiteral("builtin:rule");
const QString kGlobalId = QStringLiteral("builtin:global");
const QString kDirectId = QStringLiteral("builtin:direct");

QToolButton* createSegment(QWidget* parent, const QString& objectName, const QString& text)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(objectName);
    button->setText(text);
    button->setCheckable(true);
    button->setFocusPolicy(Qt::StrongFocus);
    // Segments fill the capsule height so all five toolbar buttons match.
    button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    AppTheme::applyCompactFont(button);
    return button;
}

} // namespace

RoutingModeCapsule::RoutingModeCapsule(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("routingModeCapsule"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    ruleButton_ = createSegment(
        this, QStringLiteral("routingRuleButton"),
        QCoreApplication::translate("RoutingProfiles", "Rule"));
    globalButton_ = createSegment(
        this, QStringLiteral("routingGlobalButton"),
        QCoreApplication::translate("RoutingProfiles", "Global"));
    directButton_ = createSegment(
        this, QStringLiteral("routingDirectButton"),
        QCoreApplication::translate("RoutingProfiles", "Direct"));
    // Corner rounding lives in the stylesheet; the property tells it which
    // segment is which end of the capsule.
    ruleButton_->setProperty("capsulePosition", QStringLiteral("first"));
    globalButton_->setProperty("capsulePosition", QStringLiteral("middle"));
    directButton_->setProperty("capsulePosition", QStringLiteral("last"));

    group_ = new QButtonGroup(this);
    group_->setExclusive(true);
    group_->addButton(ruleButton_);
    group_->addButton(globalButton_);
    group_->addButton(directButton_);

    layout->addWidget(ruleButton_);
    layout->addWidget(globalButton_);
    layout->addWidget(directButton_);

    connect(group_, qOverload<QAbstractButton*>(&QButtonGroup::buttonClicked), this, [this](QAbstractButton* button) {
        const QString modeId = button == globalButton_ ? kGlobalId
            : button == directButton_ ? kDirectId
                                      : kRuleId;
        // Clicking the lit segment is not a switch; the old combo did not
        // emit for it either, and a redundant emit costs a save and a log
        // line for nothing.
        if (modeId == selectedModeId_) {
            return;
        }
        selectedModeId_ = modeId;
        emit routingModeSelected(modeId);
    });
}

void RoutingModeCapsule::setRoutingOptions(
    const QList<RoutingItem>& routingItems, const QString& routingModeId)
{
    // Segment labels follow the builtin items' remarks so a language switch
    // (which rebuilds the options) renames them with everything else.
    for (const RoutingItem& item : routingItems) {
        if (item.id == kRuleId && !item.remarks.trimmed().isEmpty()) {
            ruleButton_->setText(item.remarks.trimmed());
        } else if (item.id == kGlobalId && !item.remarks.trimmed().isEmpty()) {
            globalButton_->setText(item.remarks.trimmed());
        } else if (item.id == kDirectId && !item.remarks.trimmed().isEmpty()) {
            directButton_->setText(item.remarks.trimmed());
        }
    }

    QToolButton* selected = ruleButton_;
    if (routingModeId == kGlobalId) {
        selected = globalButton_;
    } else if (routingModeId == kDirectId) {
        selected = directButton_;
    }

    selectedModeId_ = selected == globalButton_ ? kGlobalId
        : selected == directButton_ ? kDirectId
                                    : kRuleId;
    const QSignalBlocker blocker(group_);
    selected->setChecked(true);
    setToolTip(selected->text());
}

RoutingModeController::RoutingModeController(
    RoutingModeCapsule* capsule,
    std::function<void(const QString&)> routingModeSelected,
    QObject* parent)
    : QObject(parent)
    , capsule_(capsule)
    , routingModeSelected_(std::move(routingModeSelected))
{
}

void RoutingModeController::setup()
{
    if (capsule_ == nullptr) {
        return;
    }
    connect(capsule_, &RoutingModeCapsule::routingModeSelected, this,
        [this](const QString& routingModeId) { routingModeSelected_(routingModeId); });
}

void RoutingModeController::setRoutingOptions(
    const QList<RoutingItem>& routingItems, const QString& routingModeId)
{
    if (capsule_ != nullptr) {
        capsule_->setRoutingOptions(routingItems, routingModeId);
    }
}
