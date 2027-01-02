#pragma once

#include <QPoint>
#include <QString>
#include <QWidget>

#include "common/LogSeverity.h"

class QAction;
class QLabel;
class QLineEdit;
class QListView;
class QMenu;
class QToolButton;
class QWidget;
class LogFilterProxyModel;
class LogItemDelegate;
class LogListModel;
class QTimer;

class LogPanelWidget final : public QWidget {
    Q_OBJECT

public:
    explicit LogPanelWidget(QWidget* parent = nullptr);

    void appendLog(const QString& message, LogSeverity severity = LogSeverity::Info);
    void setCompactMode(bool compact);

    // The header row (title, count, copy/clear/stick, filter) is hosted by
    // the workspace in the diagnostics panel's single header row, beside
    // the Information/Connections tabs, instead of taking a row of its
    // own above the log. Ownership stays here; the caller reparents it
    // into that row. The title only shows when the tabs do not (log-only
    // panel), or the row would say "Information" twice.
    QWidget* takeHeaderRow();
    void setTitleVisible(bool visible);

    // Re-reads the theme colour cached in the count label's palette.
    // Called by AppTheme::polishThemedWidgets() on every theme application.
    Q_INVOKABLE void refreshThemeAssets();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void applyLogFilter();
    void setCollapsed(bool collapsed);
    void toggleCollapsed();
    bool shouldStickLogViewToBottom(bool filterActive) const;
    void updateLogContextActions();
    void updateLogCountLabel();
    void showLogContextMenu(const QPoint& position);
    void copySelectedLogLines();
    void copyAllLogLines();
    void updateWrapConfiguration();

    LogListModel* logModel_ = nullptr;
    LogFilterProxyModel* logFilterModel_ = nullptr;
    LogItemDelegate* logItemDelegate_ = nullptr;
    QWidget* logHeaderRow_ = nullptr;
    QLabel* logTitleLabel_ = nullptr;
    QListView* logView_ = nullptr;
    QLineEdit* logFilterEdit_ = nullptr;
    QLabel* logCountLabel_ = nullptr;
    QToolButton* logCopyAllButton_ = nullptr;
    QToolButton* logClearButton_ = nullptr;
    QToolButton* logStickToBottomButton_ = nullptr;
    QMenu* logContextMenu_ = nullptr;
    QAction* selectAllLogAction_ = nullptr;
    QAction* copySelectedLogAction_ = nullptr;
    QAction* copyAllLogAction_ = nullptr;
    QAction* clearLogAction_ = nullptr;
    QTimer* logScrollTimer_ = nullptr;
    bool logStickToBottomEnabled_ = true;
    bool logWasAtBottom_ = false;
    bool collapsed_ = false;
    bool compactMode_ = false;
};
