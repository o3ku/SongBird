#pragma once

#include <QDialog>

#include "common/NetworkCheckReport.h"

class QLabel;
class QPushButton;
class QTableWidget;
class QTextBrowser;

// Shows one NetworkCheckReport. Owns no probe and no config: the window asks for a run, the
// coordinator answers, this renders. That split is what keeps `ui/` free of services.
class NetworkCheckDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit NetworkCheckDialog(QWidget* parent = nullptr);

    // Renders a finished check. `running` false re-enables the "run again" button.
    void setReport(const NetworkCheckReport& report);
    // Shown while the check runs, so the dialog never looks empty.
    void setRunning(const QString& step);

signals:
    void runAgainRequested();

private:
    void setupUi();
    void applyRunningState(const QString& step);
    void copyReport();

    QLabel* statusLabel_ = nullptr;
    QTableWidget* table_ = nullptr;
    QTextBrowser* findingsView_ = nullptr;
    QPushButton* runAgainButton_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QPushButton* closeButton_ = nullptr;
    NetworkCheckReport report_;
};
