#pragma once

#include <QHash>
#include <QVector>
#include <QWidget>

#include "services/CoreControlApiParsing.h"

class QLabel;
class QTableWidget;

// Live/recent connections table fed by the core control API polls. The API
// only reports active connections, so recently closed ones are kept here
// by diffing successive snapshots (greyed, capped) -- that is what makes
// this a "recent connections" view rather than a momentary one.
class ConnectionsPanelWidget final : public QWidget {
    Q_OBJECT

public:
    explicit ConnectionsPanelWidget(QWidget* parent = nullptr);

    void setConnections(const QVector<CoreControlApiParsing::ConnectionInfo>& active);
    void clearConnections();

    // The count label is hosted by the workspace in the diagnostics
    // panel's single header row, beside the tabs, instead of taking a
    // row of its own above the table. Ownership stays here.
    QWidget* takeCountLabel();

signals:
    void closeConnectionRequested(const QString& id);

private:
    struct Row {
        CoreControlApiParsing::ConnectionInfo info;
        bool active = true;
    };

    void rebuildRows();

    QTableWidget* table_ = nullptr;
    QLabel* countLabel_ = nullptr;
    QHash<QString, Row> known_;
    QVector<QString> closedOrder_;
};
