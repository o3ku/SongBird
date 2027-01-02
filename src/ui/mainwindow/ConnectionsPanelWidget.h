#pragma once

#include <QHash>
#include <QVector>
#include <QWidget>

#include "services/CoreControlApiParsing.h"

class QLabel;
class QShowEvent;
class QTableWidget;

// Live/recent connections table fed by the core control API polls. The API
// only reports active connections, so recently closed ones are kept here
// by diffing successive snapshots (greyed, capped) -- that is what makes
// this a "recent connections" view rather than a momentary one.
class ConnectionsPanelWidget final : public QWidget {
    Q_OBJECT

public:
    explicit ConnectionsPanelWidget(QWidget* parent = nullptr);

    // Feeds one poll snapshot into the live/recent cache. The table itself
    // is rebuilt only while the panel is visible: the poll runs every
    // second, the panel is hidden by default, and rebuilding every row
    // (new items, formatting, sorting) for nobody was pure waste. The
    // cache still updates while hidden, so a connection that closes in
    // the meantime is diffed into the recently-closed list as usual; the
    // rebuild happens on show.
    void setConnections(const QVector<CoreControlApiParsing::ConnectionInfo>& active);
    void clearConnections();

    // The count label is hosted by the workspace in the diagnostics
    // panel's single header row, beside the tabs, instead of taking a
    // row of its own above the table. Ownership stays here.
    QWidget* takeCountLabel();

signals:
    void closeConnectionRequested(const QString& id);
    // The panel just became visible. The composition root answers with an
    // immediate control-API poll, so the table is fresh on open instead of
    // showing the last snapshot until the next one-second tick (detail
    // rows are not even fetched while the panel is hidden).
    void panelShown();

protected:
    void showEvent(QShowEvent* event) override;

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
