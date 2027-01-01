#include "ui/dialogs/SettingsAdvancedSection.h"

#include <QFont>
#include <QFormLayout>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>

#include "ui/theme/AppTheme.h"

SettingsAdvancedSection::SettingsAdvancedSection(const QString& objectName, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(objectName);

    toggleButton_ = new QToolButton(this);
    toggleButton_->setObjectName(objectName + QStringLiteral("Toggle"));
    toggleButton_->setText(tr("Advanced"));
    toggleButton_->setCheckable(true);
    toggleButton_->setChecked(false);
    toggleButton_->setArrowType(Qt::RightArrow);
    toggleButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggleButton_->setAutoRaise(true);
    toggleButton_->setProperty("settingsAdvancedToggle", true);
    AppTheme::applyCompactFont(toggleButton_);
    QFont titleFont = toggleButton_->font();
    titleFont.setBold(true);
    toggleButton_->setFont(titleFont);

    content_ = new QWidget(this);
    content_->setObjectName(objectName + QStringLiteral("Content"));
    formLayout_ = new QFormLayout(content_);
    formLayout_->setContentsMargins(0, 0, 0, 0);
    formLayout_->setRowWrapPolicy(QFormLayout::WrapLongRows);
    content_->setVisible(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(toggleButton_, 0, Qt::AlignLeft);
    layout->addWidget(content_);

    connect(toggleButton_, &QToolButton::toggled, this, [this](bool expanded) {
        content_->setVisible(expanded);
        toggleButton_->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    });
}

QFormLayout* SettingsAdvancedSection::formLayout() const
{
    return formLayout_;
}

bool SettingsAdvancedSection::isExpanded() const
{
    return toggleButton_ != nullptr && toggleButton_->isChecked();
}

void SettingsAdvancedSection::setExpanded(bool expanded)
{
    if (toggleButton_ != nullptr) {
        toggleButton_->setChecked(expanded);
    }
}
