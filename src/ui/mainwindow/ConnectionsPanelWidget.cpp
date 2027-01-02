#include "ui/mainwindow/ConnectionsPanelWidget.h"

#include <QAction>
#include <QCoreApplication>
#include <QDateTime>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QShowEvent>
#include <QTableWidget>
#include <QVBoxLayout>

#include "common/DataSizeFormatter.h"
#include "ui/theme/AppTheme.h"

namespace {

constexpr int kMaximumClosedRows = 100;

QString durationText(const QDateTime& start)
{
    if (!start.isValid()) {
        return QString();
    }
    const qint64 seconds = qMax<qint64>(0, start.secsTo(QDateTime::currentDateTime()));
    if (seconds < 60) {
        return QCoreApplication::translate("ConnectionsPanelWidget", "%1s").arg(seconds);
    }
    if (seconds < 3600) {
        return QCoreApplication::translate("ConnectionsPanelWidget", "%1m %2s").arg(seconds / 60).arg(seconds % 60);
    }
    return QCoreApplication::translate("ConnectionsPanelWidget", "%1h %2m").arg(seconds / 3600).arg((seconds % 3600) / 60);
}

QString processDisplayName(const QString& process)
{
    const int slash = qMax(process.lastIndexOf(QLatin1Char('/')),
                           process.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? process.mid(slash + 1) : process;
}

} // namespace

ConnectionsPanelWidget::ConnectionsPanelWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("connectionsPanel"));

    countLabel_ = new QLabel(this);
    countLabel_->setObjectName(QStringLiteral("connectionsCountLabel"));

    table_ = new QTableWidget(this);
    table_->setObjectName(QStringLiteral("connectionsTable"));
    table_->setColumnCount(7);
    table_->setHorizontalHeaderLabels({
        tr("Host"), tr("Process"), tr("Rule"), tr("Chain"),
        tr("Upload"), tr("Download"), tr("Duration")});
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table_, &QTableWidget::customContextMenuRequested, this,
            [this](const QPoint& position) {
                QTableWidgetItem* item = table_->itemAt(position);
                if (item == nullptr) {
                    return;
                }
                const QString id = table_->item(item->row(), 0)
                                       ->data(Qt::UserRole).toString();
                const bool active = table_->item(item->row(), 0)
                                        ->data(Qt::UserRole + 1).toBool();
                if (id.isEmpty() || !active) {
                    return;
                }
                QMenu menu(this);
                QAction* closeAction = menu.addAction(tr("Close connection"));
                if (menu.exec(table_->viewport()->mapToGlobal(position)) == closeAction) {
                    emit closeConnectionRequested(id);
                }
            });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(countLabel_);
    layout->addWidget(table_, 1);
    AppTheme::applyCompactFont({countLabel_, table_});
    rebuildRows();
}

QWidget* ConnectionsPanelWidget::takeCountLabel()
{
    if (layout() != nullptr) {
        layout()->removeWidget(countLabel_);
    }
    return countLabel_;
}

void ConnectionsPanelWidget::setConnections(
    const QVector<CoreControlApiParsing::ConnectionInfo>& active)
{
    QHash<QString, bool> seen;
    for (const auto& info : active) {
        const QString key = info.id.isEmpty()
            ? info.host + info.destination + info.startTime.toString(Qt::ISODateWithMs)
            : info.id;
        seen.insert(key, true);
        known_.insert(key, Row{info, true});
    }
    for (auto it = known_.begin(); it != known_.end(); ++it) {
        if (it->active && !seen.contains(it.key())) {
            it->active = false;
            closedOrder_.append(it.key());
        }
    }
    while (closedOrder_.size() > kMaximumClosedRows) {
        known_.remove(closedOrder_.takeFirst());
    }
    if (isVisible()) {
        rebuildRows();
    }
}

void ConnectionsPanelWidget::clearConnections()
{
    known_.clear();
    closedOrder_.clear();
    if (isVisible()) {
        rebuildRows();
    }
}

void ConnectionsPanelWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    // Whatever the cache accumulated while hidden (including connections
    // that closed in the meantime) becomes the table now, and the fresh
    // snapshot the composition root polls for replaces it a moment later.
    rebuildRows();
    emit panelShown();
}

void ConnectionsPanelWidget::rebuildRows()
{
    QVector<Row> activeRows;
    for (const Row& row : known_) {
        if (row.active) {
            activeRows.append(row);
        }
    }
    std::sort(activeRows.begin(), activeRows.end(), [](const Row& a, const Row& b) {
        return a.info.downloadBytes + a.info.uploadBytes
            > b.info.downloadBytes + b.info.uploadBytes;
    });

    countLabel_->setText(tr("%1 active · %2 recent")
                             .arg(activeRows.size())
                             .arg(closedOrder_.size()));

    const QString selectedId = table_->currentRow() >= 0
            && table_->item(table_->currentRow(), 0) != nullptr
        ? table_->item(table_->currentRow(), 0)->data(Qt::UserRole).toString()
        : QString();

    QVector<Row> rows = activeRows;
    for (int i = closedOrder_.size() - 1; i >= 0; --i) {
        const auto it = known_.constFind(closedOrder_.at(i));
        if (it != known_.constEnd()) {
            rows.append(*it);
        }
    }

    table_->setRowCount(rows.size());
    for (int r = 0; r < rows.size(); ++r) {
        const Row& row = rows.at(r);
        const auto& info = row.info;
        const QString host = !info.host.isEmpty() ? info.host : info.destination;
        const QStringList cells = {
            host,
            processDisplayName(info.process),
            info.rule,
            info.chainText,
            formatByteCount(static_cast<quint64>(qMax<qint64>(0, info.uploadBytes))),
            formatByteCount(static_cast<quint64>(qMax<qint64>(0, info.downloadBytes))),
            durationText(info.startTime)};
        for (int c = 0; c < cells.size(); ++c) {
            auto* item = new QTableWidgetItem(cells.at(c));
            if (!row.active) {
                item->setForeground(QColor(AppTheme::mutedTextColor()));
            }
            if (c == 0) {
                item->setData(Qt::UserRole, info.id);
                item->setData(Qt::UserRole + 1, row.active);
                item->setToolTip(QStringLiteral("%1\n%2\n%3")
                                     .arg(info.destination, info.source, info.process));
            }
            if (c >= 4) {
                item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            }
            table_->setItem(r, c, item);
        }
        if (!selectedId.isEmpty() && info.id == selectedId) {
            table_->setCurrentCell(r, 0);
        }
    }
}
