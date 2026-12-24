#include "ui/theme/ServerTableTheme.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QEvent>
#include <QHeaderView>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QWidget>

#include "ui/theme/AppTheme.h"
#include "ui/theme/AppThemePalette.h"

namespace {

using namespace AppThemeInternal;

constexpr auto kServerTableStyleProperty = "serverTableStyle";
constexpr auto kServerTableHoveredRowProperty = "serverTableHoveredRow";
constexpr auto kServerTableHoverTrackerName = "serverTableHoverTracker";
constexpr auto kServerTableStyleDelegateName = "serverTableStyleDelegate";

// Row height follows the current font metrics (the same fontMetrics + 8
// formula the workspace uses at construction). Recomputed on every theme
// application and on FontChange, so a font or DPI-driven metrics change
// after construction does not leave rows clipped or over-tall. Logical
// pixels: Qt scales them by the screen's devicePixelRatio when painting.
void updateRowHeight(QTableView* tableView)
{
    if (tableView == nullptr || tableView->verticalHeader() == nullptr) {
        return;
    }
    const int rowHeight = tableView->fontMetrics().height() + 8;
    QHeaderView* header = tableView->verticalHeader();
    if (header->defaultSectionSize() != rowHeight) {
        header->setDefaultSectionSize(rowHeight);
    }
    if (header->minimumSectionSize() != rowHeight) {
        header->setMinimumSectionSize(rowHeight);
    }
}

class ServerTableStyleDelegate final : public QStyledItemDelegate {
public:
    explicit ServerTableStyleDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
        setObjectName(QString::fromLatin1(kServerTableStyleDelegateName));
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem styledOption(option);
        initStyleOption(&styledOption, index);

        const auto* tableView = qobject_cast<const QTableView*>(parent());
        const bool selected = (styledOption.state & QStyle::State_Selected) != 0;
        const int hoveredRow = tableView == nullptr
            ? -1
            : tableView->property(kServerTableHoveredRowProperty).toInt();
        const bool hovered = !selected && hoveredRow == index.row();
        const ThemePalette& palette = currentPalette();
        const QColor rowDividerColor(color(palette.borderMuted));
        const QColor hoveredDividerColor(color(palette.border));
        const QColor selectedDividerColor(color(palette.accent));
        const QColor currentDividerColor(color(palette.success));
        const QColor selectedBackgroundColor(color(palette.serverSelectedBackground));
        const QColor currentBackgroundColor(color(palette.serverCurrentBackground));
        const bool currentServer = index.data(Qt::UserRole + 1).toBool();
        const bool currentServerMarkerCell = currentServer && index.column() == 0;
        const QIcon currentServerIcon = currentServerMarkerCell
            ? qvariant_cast<QIcon>(index.data(Qt::DecorationRole))
            : QIcon();
        const QColor baseColor = tableView == nullptr
            ? QColor(color(palette.surface))
            : tableView->palette().color(QPalette::Base);
        const QColor alternateBaseColor = tableView == nullptr
            ? QColor(color(palette.surfaceSubtle))
            : tableView->palette().color(QPalette::AlternateBase);
        const QColor bgColor = selected
            ? selectedBackgroundColor
            : (currentServer
                    ? currentBackgroundColor
                    : (hovered
                    ? QColor(color(palette.hover))
                    : (((index.row() % 2) != 0) ? alternateBaseColor : baseColor)));
        const QColor themeTextColor(color(palette.text));

        if (currentServer) {
            styledOption.font.setBold(true);
        }
        styledOption.palette.setColor(QPalette::Base, baseColor);
        styledOption.palette.setColor(QPalette::AlternateBase, alternateBaseColor);
        const QVariant foregroundData = index.data(Qt::ForegroundRole);
        if (foregroundData.isValid()) {
            // The model's own colour wins, including on the current-server
            // row: its result cell keeps the latency band (a slow current
            // node reads red) instead of being repainted row-green. The row
            // is still unmistakable from the accent bar, bold text, and
            // background below.
            const QColor foregroundColor = qvariant_cast<QBrush>(foregroundData).color();
            styledOption.palette.setColor(QPalette::Text, foregroundColor);
            styledOption.palette.setColor(QPalette::WindowText, foregroundColor);
            styledOption.palette.setColor(QPalette::HighlightedText, foregroundColor);
        } else {
            // No model colour: the current row's other cells take the success
            // colour, but an uncoloured result (empty, or a bandwidth figure
            // with no latency band) stays in the theme text colour.
            constexpr int resultColumn = 4;
            const QColor cellTextColor = currentServer && index.column() != resultColumn
                ? QColor(color(palette.success))
                : themeTextColor;
            styledOption.palette.setColor(QPalette::Text, cellTextColor);
            styledOption.palette.setColor(QPalette::WindowText, cellTextColor);
            styledOption.palette.setColor(QPalette::HighlightedText, cellTextColor);
        }
        styledOption.palette.setColor(QPalette::Highlight, selectedBackgroundColor);

        styledOption.state &= ~QStyle::State_HasFocus;
        styledOption.state &= ~QStyle::State_MouseOver;
        styledOption.state &= ~QStyle::State_Selected;
        styledOption.features.setFlag(QStyleOptionViewItem::Alternate, false);
        styledOption.backgroundBrush = QBrush(Qt::NoBrush);
        if (currentServerMarkerCell) {
            styledOption.text.clear();
            styledOption.icon = QIcon();
        }
        painter->fillRect(option.rect, bgColor);

        const QWidget* widget = styledOption.widget;
        QStyle* style = widget == nullptr ? QApplication::style() : widget->style();
        style->drawControl(QStyle::CE_ItemViewItem, &styledOption, painter, widget);

        painter->save();
        if (currentServerMarkerCell && !currentServerIcon.isNull()) {
            const int iconExtent = qMax(12, qMin(option.rect.width(), option.rect.height()) - 8);
            const QRect iconRect(
                option.rect.left() + ((option.rect.width() - iconExtent) / 2),
                option.rect.top() + ((option.rect.height() - iconExtent) / 2),
                iconExtent,
                iconExtent);
            currentServerIcon.paint(painter, iconRect, Qt::AlignCenter);
        }
        painter->setPen(QPen(selected ? selectedDividerColor : (currentServer ? currentDividerColor : (hovered ? hoveredDividerColor : rowDividerColor))));
        painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
        if (currentServerMarkerCell) {
            // The current node's marker is a bar down the row's left edge, so
            // it survives selection (which repaints the background) and does
            // not depend on the row's text colour.
            painter->fillRect(
                QRect(option.rect.left(), option.rect.top(), 3, option.rect.height()),
                QColor(color(palette.accent)));
        }
        painter->restore();
    }
};

class ServerTableHoverTracker final : public QObject {
public:
    explicit ServerTableHoverTracker(QTableView* tableView)
        : QObject(tableView)
        , tableView_(tableView)
    {
        setObjectName(QString::fromLatin1(kServerTableHoverTrackerName));
        if (tableView_ != nullptr) {
            tableView_->installEventFilter(this);
            if (tableView_->viewport() != nullptr) {
                tableView_->viewport()->installEventFilter(this);
            }
        }
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (tableView_ == nullptr || event == nullptr) {
            return QObject::eventFilter(watched, event);
        }
        if (watched == tableView_) {
            if (event->type() == QEvent::FontChange) {
                updateRowHeight(tableView_);
            }
            return QObject::eventFilter(watched, event);
        }
        if (tableView_->viewport() == nullptr || watched != tableView_->viewport()) {
            return QObject::eventFilter(watched, event);
        }

        switch (event->type()) {
        case QEvent::MouseMove: {
            const auto* mouseEvent = static_cast<QMouseEvent*>(event);
            const QModelIndex index = tableView_->indexAt(mouseEvent->pos());
            setHoveredRow(index.isValid() ? index.row() : -1);
            break;
        }
        case QEvent::Leave:
            setHoveredRow(-1);
            break;
        default:
            break;
        }

        return QObject::eventFilter(watched, event);
    }

private:
    void setHoveredRow(int row)
    {
        if (tableView_ == nullptr) {
            return;
        }

        const int previousRow = tableView_->property(kServerTableHoveredRowProperty).toInt();
        if (previousRow == row) {
            return;
        }

        tableView_->setProperty(kServerTableHoveredRowProperty, row);

        if (tableView_->model() == nullptr) {
            tableView_->viewport()->update();
            return;
        }

        const int columnCount = tableView_->model()->columnCount();
        for (int column = 0; column < columnCount; ++column) {
            if (previousRow >= 0) {
                tableView_->update(tableView_->model()->index(previousRow, column));
            }
            if (row >= 0) {
                tableView_->update(tableView_->model()->index(row, column));
            }
        }
    }

    QPointer<QTableView> tableView_;
};

} // namespace

void ServerTableTheme::apply(QTableView* tableView)
{
    if (tableView == nullptr) {
        return;
    }

    tableView->setProperty(kServerTableStyleProperty, true);
    tableView->setProperty(kServerTableHoveredRowProperty, -1);
    tableView->setAlternatingRowColors(true);
    tableView->setShowGrid(false);
    tableView->setMouseTracking(true);

    if (tableView->viewport() != nullptr) {
        tableView->viewport()->setMouseTracking(true);
    }

    const ThemePalette& theme = currentPalette();

    if (tableView->findChild<QObject*>(QString::fromLatin1(kServerTableHoverTrackerName)) == nullptr) {
        new ServerTableHoverTracker(tableView);
    }

    if (tableView->itemDelegate() == nullptr
        || tableView->itemDelegate()->objectName() != QString::fromLatin1(kServerTableStyleDelegateName)) {
        tableView->setItemDelegate(new ServerTableStyleDelegate(tableView));
    }

    AppTheme::refreshStyle(tableView);
    updateRowHeight(tableView);

    QPalette palette = tableView->palette();
    palette.setColor(QPalette::Base, QColor(color(theme.surface)));
    palette.setColor(QPalette::AlternateBase, QColor(color(theme.surfaceSubtle)));
    palette.setColor(QPalette::Text, QColor(color(theme.text)));
    palette.setColor(QPalette::WindowText, QColor(color(theme.text)));
    palette.setColor(QPalette::HighlightedText, QColor(color(theme.text)));
    palette.setColor(QPalette::Highlight, QColor(color(theme.accentSoft)));
    tableView->setPalette(palette);
    if (tableView->viewport() != nullptr) {
        tableView->viewport()->setPalette(palette);
    }

    tableView->update();
}

void ServerTableTheme::applyIfStyled(QWidget* widget)
{
    auto* tableView = qobject_cast<QTableView*>(widget);
    if (tableView != nullptr && tableView->property(kServerTableStyleProperty).toBool()) {
        apply(tableView);
    }
}
