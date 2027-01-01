#pragma once

#include <QString>
#include <QWidget>

class QFormLayout;
class QToolButton;

// Collapsed-by-default "Advanced" block for a settings page: a checkable
// header row that shows or hides a form of long-tail options. The controls
// inside stay live while hidden, so values a user set in an older version
// keep round-tripping through the dialog untouched; only the entry point
// is out of a first-time user's way.
class SettingsAdvancedSection final : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsAdvancedSection(const QString& objectName, QWidget* parent = nullptr);

    // Rows go into this form, exactly like the page's own form layout.
    QFormLayout* formLayout() const;
    bool isExpanded() const;
    void setExpanded(bool expanded);

private:
    QToolButton* toggleButton_ = nullptr;
    QWidget* content_ = nullptr;
    QFormLayout* formLayout_ = nullptr;
};
