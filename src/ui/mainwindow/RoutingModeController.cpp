#include "ui/mainwindow/RoutingModeController.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QToolButton>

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

    customLabel_ = new QLabel(this);
    customLabel_->setObjectName(QStringLiteral("routingCustomLabel"));
    AppTheme::applyCompactFont(customLabel_);
    customLabel_->hide();
    layout->addSpacing(6);
    layout->addWidget(customLabel_);

    connect(group_, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* button) {
        if (button == ruleButton_) {
            emit routingModeSelected(kRuleId);
        } else if (button == globalButton_) {
            emit routingModeSelected(kGlobalId);
        } else if (button == directButton_) {
            emit routingModeSelected(kDirectId);
        }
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

    QToolButton* selected = nullptr;
    if (routingModeId == kRuleId) {
        selected = ruleButton_;
    } else if (routingModeId == kGlobalId) {
        selected = globalButton_;
    } else if (routingModeId == kDirectId) {
        selected = directButton_;
    }

    const QSignalBlocker blocker(group_);
    if (selected != nullptr) {
        selected->setChecked(true);
        customLabel_->hide();
        customLabel_->clear();
        setToolTip(selected->text());
        return;
    }

    // Custom item (or an id nothing matches): no segment lights, the name
    // beside the capsule says what is actually running.
    group_->setExclusive(false);
    for (QAbstractButton* button : group_->buttons()) {
        button->setChecked(false);
    }
    group_->setExclusive(true);

    QString customName;
    for (int index = 0; index < routingItems.size(); ++index) {
        if (routingItems.at(index).id == routingModeId) {
            customName = routingItems.at(index).remarks.trimmed();
            if (customName.isEmpty()) {
                customName = QCoreApplication::translate("MainWindow", "Routing %1").arg(index + 1);
            }
            break;
        }
    }
    customLabel_->setText(customName);
    customLabel_->setToolTip(customName);
    customLabel_->setVisible(!customName.isEmpty());
    setToolTip(customName);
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
