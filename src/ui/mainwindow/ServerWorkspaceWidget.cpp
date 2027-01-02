#include "ui/mainwindow/ServerWorkspaceWidget.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QFrame>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QIcon>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMenu>
#include <QMetaObject>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "common/TextElision.h"
#include "ui/mainwindow/LocationTabBar.h"
#include "ui/mainwindow/ConnectionsPanelWidget.h"
#include "ui/mainwindow/LogPanelWidget.h"
#include "ui/mainwindow/ServerEmptyStatePolicy.h"
#include "ui/mainwindow/ServerTableColumnLayoutPolicy.h"
#include "ui/mainwindow/ServerTableEmptyStateWidget.h"
#include "ui/mainwindow/ServerTableView.h"
#include "ui/mainwindow/SharePanelWidget.h"
#include "ui/mainwindow/SubscriptionViewSupport.h"
#include "ui/models/ServerFilterProxyModel.h"
#include "ui/models/ServerTableModel.h"
#include "ui/theme/AppTheme.h"

namespace {

constexpr int HeaderFilterMinimumCharacters = 14;
constexpr int HeaderFilterShrunkMinimumWidth = 72;
namespace ColumnLayout = ServerTableColumnLayoutPolicy;
constexpr int CompactPanelPadding = 4;
constexpr int CompactSectionSpacing = 4;
constexpr int CompactHeaderHorizontalPadding = 10;
constexpr int CompactHeaderIconTextSpacing = 10;

void paintCompactDisclosureArrow(QPainter& painter, const QRect& rect, bool expanded, const QColor& color)
{
    if (!rect.isValid()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    const QPointF center(rect.center());
    QPainterPath arrow;
    if (expanded) {
        arrow.moveTo(center.x() - 4.0, center.y() - 2.0);
        arrow.lineTo(center.x(), center.y() + 2.5);
        arrow.lineTo(center.x() + 4.0, center.y() - 2.0);
    } else {
        arrow.moveTo(center.x() - 2.0, center.y() - 4.0);
        arrow.lineTo(center.x() + 2.5, center.y());
        arrow.lineTo(center.x() - 2.0, center.y() + 4.0);
    }

    painter.drawPath(arrow);
    painter.restore();
}

class CompactSubscriptionHeader final : public QToolButton {
public:
    CompactSubscriptionHeader(const QString& tabKey, QWidget* parent = nullptr)
        : QToolButton(parent)
        , tabKey_(tabKey)
    {
        setObjectName(QStringLiteral("compactSubscriptionHeader"));
        setProperty("tabKey", tabKey_);
        setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        setLayoutDirection(Qt::LeftToRight);
        setIconSize(QSize(12, 12));
        setAutoRaise(true);
        setCheckable(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setContextMenuPolicy(Qt::CustomContextMenu);
        AppTheme::applyCompactFont(this);
    }

    QString tabKey() const
    {
        return tabKey_;
    }

    void setExpanded(bool expanded)
    {
        setChecked(expanded);
        setProperty("expanded", expanded);
        QFont titleFont = font();
        titleFont.setBold(expanded);
        setFont(titleFont);
        refreshThemeAssets();
        setText(label_);
        AppTheme::refreshStyle(this);
    }

    void setLabel(const QString& label)
    {
        label_ = label;
        setExpanded(isChecked());
    }

    Q_INVOKABLE void refreshThemeAssets() { update(); }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);

        QStyleOptionToolButton panelOption = option;
        panelOption.text.clear();
        panelOption.icon = QIcon();

        QPainter painter(this);
        style()->drawComplexControl(QStyle::CC_ToolButton, &panelOption, &painter, this);

        const QSize currentIconSize = iconSize();
        const QRect contentRect = rect().adjusted(
            CompactHeaderHorizontalPadding,
            0,
            -CompactHeaderHorizontalPadding,
            0);
        const QRect iconRect(
            contentRect.left(),
            contentRect.top() + ((contentRect.height() - currentIconSize.height()) / 2),
            currentIconSize.width(),
            currentIconSize.height());
        const QColor textColor = option.palette.color(QPalette::ButtonText);
        paintCompactDisclosureArrow(painter, iconRect, isChecked(), textColor);

        const QRect textRect = contentRect.adjusted(
            currentIconSize.width() + CompactHeaderIconTextSpacing,
            0,
            0,
            0);
        painter.setFont(font());
        painter.setPen(textColor);
        painter.drawText(
            textRect,
            Qt::AlignLeft | Qt::AlignVCenter,
            TextElision::elideRight(fontMetrics(), text(), textRect.width()));
    }

private:
    QString tabKey_;
    QString label_;
};

void configureContentSizedLineEdit(QLineEdit* edit, int minimumCharacters)
{
    AppTheme::configureContentSizedLineEdit(edit, minimumCharacters);
}

} // namespace

ServerWorkspaceWidget::ServerWorkspaceWidget(
    ServerFilterProxyModel* serverFilterModel,
    bool qrPreviewVisible,
    const QList<int>& defaultColumnWidths,
    QWidget* parent)
    : QWidget(parent)
{
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    serverView_ = new ServerTableView(this);
    serverView_->setObjectName(QStringLiteral("serverTableView"));
    serverView_->setProperty("compactServerTable", false);
    serverView_->setModel(serverFilterModel);
    serverView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    serverView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    serverView_->setSortingEnabled(false);
    serverView_->setMinimumHeight(0);
    serverView_->setFrameShape(QFrame::NoFrame);
    serverView_->setContentsMargins(0, 0, 0, 0);
    // AlwaysOff, with no scrollbar fallback: compact is reserved for a
    // future phone layout, where sideways scrolling is not an answer. The
    // column fit (ServerTableColumnLayoutPolicy) shrinks columns below
    // their minimums instead -- Alias/Address elide first, Result keeps a
    // readable floor -- so the visible total always equals the viewport.
    // Elision is explicit rather than the delegate default, and cells
    // never wrap, so a squeezed column truncates instead of growing rows.
    serverView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    serverView_->setTextElideMode(Qt::ElideRight);
    serverView_->setWordWrap(false);
    serverView_->verticalHeader()->setVisible(false);
    const int rowHeight = serverView_->fontMetrics().height() + 8;
    serverView_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    serverView_->verticalHeader()->setDefaultSectionSize(rowHeight);
    serverView_->verticalHeader()->setMinimumSectionSize(rowHeight);
    // No stretch section: fitServerColumnWidths() distributes spare width
    // and clamps overflow explicitly (ServerTableColumnLayoutPolicy), which
    // a stretch section cannot do -- it let a manually widened column push
    // the fixed Result column past the viewport edge, and gave every extra
    // pixel of a wide window to the alias alone. Result stays Fixed for the
    // user (a short figure like "120 ms" needs no dragging) and is capped
    // by the policy; the rest are Interactive so the user can drag them,
    // with the fit honouring the dragged column and shrinking the others.
    serverView_->horizontalHeader()->setStretchLastSection(false);
    serverView_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    serverView_->horizontalHeader()->setSectionResizeMode(ColumnLayout::ResultColumn, QHeaderView::Fixed);
    serverView_->horizontalHeader()->setSectionsClickable(true);
    serverView_->horizontalHeader()->setHighlightSections(false);
    const int headerHeight = serverView_->horizontalHeader()->fontMetrics().height() + 8;
    serverView_->horizontalHeader()->setDefaultSectionSize(headerHeight);
    // No header-imposed floor: for a horizontal header the minimum section
    // size is a width, and the column policy's compact floors (below the
    // header height at large system text sizes) must be reachable, or the
    // fit could not land the total on the viewport. A user drag below the
    // policy minimum still snaps back through the fit, as before.
    serverView_->horizontalHeader()->setMinimumSectionSize(0);
    serverView_->horizontalHeader()->setSortIndicatorShown(true);
    serverView_->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    preferredColumnWidths_ = defaultColumnWidths;
    while (preferredColumnWidths_.size() < ColumnLayout::ColumnCount) {
        preferredColumnWidths_.append(
            ColumnLayout::fallbackWidths().at(preferredColumnWidths_.size()));
    }
    for (int index = 0; index < ColumnLayout::ColumnCount; ++index) {
        preferredColumnWidths_[index] = ColumnLayout::clampPreferredWidth(
            index, preferredColumnWidths_.at(index));
        serverView_->horizontalHeader()->resizeSection(index, preferredColumnWidths_.at(index));
    }
    // A user drag (or a restored width, which arrives the same way) updates
    // the preferred width and schedules a fit that honours that column;
    // the fit's own resizes are flagged so they neither overwrite the
    // preference nor reschedule themselves. The viewport filter catches
    // every width change the table actually gets -- window resize, share
    // panel opening, splitter drag -- without each caller having to know.
    connect(serverView_->horizontalHeader(), &QHeaderView::sectionResized, this,
            [this](int logicalIndex, int, int newSize) {
                if (applyingResponsiveColumnWidths_
                    || logicalIndex < 0 || logicalIndex >= ColumnLayout::ColumnCount) {
                    return;
                }
                preferredColumnWidths_[logicalIndex] =
                    ColumnLayout::clampPreferredWidth(logicalIndex, newSize);
                scheduleColumnFit(logicalIndex);
            });
    serverView_->viewport()->installEventFilter(this);

    subscriptionTabBar_ = new LocationTabBar(this);
    subscriptionTabBar_->setObjectName(QStringLiteral("subscriptionTabBar"));
    // QSS backgrounds on a plain QWidget-derived class are skipped without this attribute (the
    // style never paints the widget's own background); the location mode's accentSoft bar wash
    // lives on exactly that background, so opt in explicitly. Tabs themselves need nothing --
    // they are painted by the style regardless.
    subscriptionTabBar_->setAttribute(Qt::WA_StyledBackground, true);
    AppTheme::applyCompactFont(subscriptionTabBar_);
    QFont subscriptionTabFont = subscriptionTabBar_->font();
    subscriptionTabFont.setBold(true);
    subscriptionTabBar_->setFont(subscriptionTabFont);
    subscriptionTabBar_->setContextMenuPolicy(Qt::CustomContextMenu);
    subscriptionTabBar_->setDocumentMode(true);
    subscriptionTabBar_->setDrawBase(false);
    subscriptionTabBar_->setExpanding(false);
    subscriptionTabBar_->setAutoHide(false);
    subscriptionTabBar_->setUsesScrollButtons(true);

    auto* subscriptionTabBarContainer = new QWidget(this);
    subscriptionTabBarContainer->setObjectName(QStringLiteral("subscriptionTabBarContainer"));
    subscriptionTabBarContainer->setAttribute(Qt::WA_StyledBackground, true);
    auto* subscriptionTabBarLayout = new QHBoxLayout(subscriptionTabBarContainer);
    subscriptionTabBarLayout->setContentsMargins(4, 4, 4, 4);
    // Spacing matches the 4px side margins, so the gap between the grouping
    // toggle and the first tab reads the same as the gap at the bar's edge.
    subscriptionTabBarLayout->setSpacing(4);

    // The grouping toggle, leftmost in the bar so it reads as acting on the tabs to its right.
    // Checkable rather than two buttons: the state is "which mode am I in", and the checked look
    // is what makes the current mode visible at a glance. The icon is a globe; the flag emoji are
    // deliberately not used anywhere on this control (no regional-indicator glyphs on Windows).
    groupByLocationButton_ = new QToolButton(subscriptionTabBarContainer);
    groupByLocationButton_->setObjectName(QStringLiteral("groupByLocationButton"));
    groupByLocationButton_->setCheckable(true);
    // Toolbar-consistent rendering: the SVG is stroke-on-currentColor (same style as the
    // toolbar icons) and themedSvgIcon resolves currentColor to the theme's icon colour, so
    // light and dark themes both get a legible glyph for free. The checked face is a hard white
    // stroke (it sits on the accent ground; see the QSS note) and is loaded directly, without
    // the theme tint.
    groupByLocationButton_->setIcon(AppTheme::accentSvgIcon(QStringLiteral(":/flags/group.svg")));
    groupByLocationButton_->setToolTip(tr("Group servers"));
    groupByLocationButton_->setStatusTip(tr("Group servers"));
    // An accessible name, because the icon alone carries no text: screen readers and UI
    // automation both address the button by this name (an icon-only control is otherwise
    // invisible to both, which is also how it slipped past the runtime probe).
    groupByLocationButton_->setAccessibleName(tr("Group servers"));
    groupByLocationButton_->setAutoRaise(true);
    groupByLocationButton_->setFocusPolicy(Qt::NoFocus);
    // Same icon size as the location tabs' flags (the globe reads at the same scale), and same
    // font as the tab bar (compact + bold): the button's height comes from these through the QSS
    // padding/border/min-height box, so matching them is what makes the button and the tabs the
    // same height (see the QSS note by the groupByLocationButton rules).
    // Toolbar-scale globe (matches the toolbar icons' 16px; the location tabs' flags stay 12x8
    // -- different surfaces, different scales). Height itself is pinned to the tabs' below.
    // Toolbar-scale glyph (matches the toolbar icons' 16px; the location tabs' flags stay 12x8
    // -- different surfaces, different scales). The checked/unchecked faces are swapped by
    // setGroupByLocationMode, not here: the restore path sets checked with signals blocked, and
    // an icon swap wired to toggled would never run for it.
    groupByLocationButton_->setIconSize(QSize(16, 16));
    groupByLocationButton_->setFont(subscriptionTabBar_->font());
    // The toggle's context menu (the auto-switch preference): built on demand from the injected
    // state/callback pair. Wired here rather than through a signal because the workspace owns the
    // button; the window owns the preference.
    connect(groupByLocationButton_, &QToolButton::customContextMenuRequested, this, [this](const QPoint& position) {
        // Only in the grouped mode: unchecked means the subscription view is showing, and the
        // preference would be adjusting a mode the user is not looking at.
        // While a group session runs, the core's auto-select owns in-group switching, so the
        // toggle is shown disabled with the reason rather than vanishing -- the preference
        // still governs the whole-group failure fallback, and hiding it would only look like
        // the feature disappeared.
        const bool autoSwitchSuperseded = groupMenuAutoSwitchAvailable_ != nullptr
            && !groupMenuAutoSwitchAvailable_();
        if (groupMenuAutoSwitchChecked_ == nullptr || !groupByLocationButton_->isChecked()) {
            return;
        }
        QMenu menu(groupByLocationButton_);
        auto* autoSwitchAction = menu.addAction(tr("Auto Switch in Group on Failure"));
        autoSwitchAction->setObjectName(QStringLiteral("autoSwitchInGroupAction"));
        autoSwitchAction->setCheckable(true);
        autoSwitchAction->setChecked(groupMenuAutoSwitchChecked_());
        if (autoSwitchSuperseded) {
            autoSwitchAction->setEnabled(false);
            autoSwitchAction->setToolTip(tr(
                "In-group switching is handled by the auto-select group while it runs.\n"
                "This setting still controls the fallback when the whole group fails."));
        } else if (groupMenuAutoSwitchToggled_) {
            connect(autoSwitchAction, &QAction::toggled, this, [this](bool checked) {
                groupMenuAutoSwitchToggled_(checked);
            });
        }
        menu.exec(groupByLocationButton_->mapToGlobal(position));
    });
    // Same height as the tabs: the tab bar's sizeHint is one tab's box (same vertical padding in
    // both modes -- only the horizontal QSS differs), so pinning the button to it is exact and
    // survives font changes, where a hard-coded pixel height would not. QSS height/min-height
    // were tried first and QStyleSheetStyle ignores both for QToolButton's size hint. Deferred
    // by an event-loop turn (the bar has no tabs yet, so the measurement is only meaningful once
    // the style has been applied), and posted to this rather than the button: the continuation
    // touches both widgets through this, so this is the owner the guard expects it posted to.
    QMetaObject::invokeMethod(
        this,
        [this]() {
            if (groupByLocationButton_ != nullptr && subscriptionTabBar_ != nullptr) {
                const int tabHeight = subscriptionTabBar_->sizeHint().height();
                if (tabHeight > 0) {
                    groupByLocationButton_->setFixedHeight(tabHeight);
                }
            }
        },
        Qt::QueuedConnection);
    subscriptionTabBarLayout->addWidget(groupByLocationButton_, 0, Qt::AlignVCenter);

    subscriptionTabBarLayout->addWidget(subscriptionTabBar_, 1, Qt::AlignVCenter);

    serverFilterEdit_ = new QLineEdit(this);
    serverFilterEdit_->setObjectName(QStringLiteral("serverFilterEdit"));
    AppTheme::applyCompactFont(serverFilterEdit_);
    serverFilterEdit_->setClearButtonEnabled(true);
    serverFilterEdit_->setPlaceholderText(tr("Filter servers"));
    configureContentSizedLineEdit(serverFilterEdit_, HeaderFilterMinimumCharacters);
    filterPreferredMinimumWidth_ = serverFilterEdit_->minimumWidth();
    subscriptionTabBarLayout->addWidget(serverFilterEdit_, 0, Qt::AlignVCenter);

    sharePanel_ = new SharePanelWidget(this);
    sharePanel_->setPreviewVisible(qrPreviewVisible);

    serverPanel_ = new QWidget(this);
    serverPanel_->setMinimumHeight(0);
    serverPanel_->setProperty("sectionBody", true);
    serverPanelLayout_ = new QVBoxLayout(serverPanel_);
    serverPanelLayout_->setContentsMargins(0, 0, 0, 0);
    serverPanelLayout_->setSpacing(0);

    serverHeaderRow_ = new QWidget(serverPanel_);
    serverHeaderRow_->setObjectName(QStringLiteral("serverHeaderRow"));
    serverHeaderRow_->setAttribute(Qt::WA_StyledBackground, true);
    serverHeaderRow_->setProperty("sectionHeader", true);
    auto* serverHeaderLayout = new QHBoxLayout(serverHeaderRow_);
    serverHeaderLayout->setContentsMargins(0, 0, 0, 0);
    serverHeaderLayout->setSpacing(0);
    serverHeaderLayout->addWidget(subscriptionTabBarContainer);
    subscriptionTabBarContainer_ = subscriptionTabBarContainer;
    subscriptionTabBarLayout_ = subscriptionTabBarLayout;
    serverPanelLayout_->addWidget(serverHeaderRow_);

    // The table and the empty-state panel share the layout and only one is ever
    // visible: Qt lays out hidden widgets as zero-sized, so showing the overlay
    // genuinely replaces the table instead of stacking under it. Siblings rather
    // than a QStackedLayout because setCompactMode() reparents the table into
    // compactSectionsWidget_, which a stack would fight.
    //
    // Both must be mounted here: the desktop path is the initial one, and
    // setCompactMode(false) never runs moveServerViewToDesktop() because the
    // compact flag already matches, so nothing else would put the table in a
    // layout on a wide window.
    serverPanelLayout_->addWidget(serverView_, 1);
    emptyState_ = new ServerTableEmptyStateWidget(serverPanel_);
    if (emptyStateCanStartBackgroundTask_) {
        emptyState_->setCanStartBackgroundTask(emptyStateCanStartBackgroundTask_);
    }
    emptyState_->hide();
    serverPanelLayout_->addWidget(emptyState_, 1);
    // The two fixes the panel can offer for its own states are wired here
    // because the workspace owns both controls they act on: the filter box
    // and the tab bar. The window never has to know the panel asked.
    connect(emptyState_, &ServerTableEmptyStateWidget::clearFilterRequested, this, [this]() {
        if (serverFilterEdit_ != nullptr) {
            serverFilterEdit_->clear();
            serverFilterEdit_->setFocus(Qt::OtherFocusReason);
        }
    });
    connect(emptyState_, &ServerTableEmptyStateWidget::goToTabRequested, this, [this]() {
        goToSubscriptionTabWithNodes();
    });

    connect(serverFilterModel, &QAbstractItemModel::rowsInserted, this, [this]() {
        syncEmptyStateVisibility();
    });
    connect(serverFilterModel, &QAbstractItemModel::rowsRemoved, this, [this]() {
        syncEmptyStateVisibility();
    });
    connect(serverFilterModel, &QAbstractItemModel::modelReset, this, [this]() {
        syncEmptyStateVisibility();
    });
    connect(serverFilterModel, &QAbstractItemModel::layoutChanged, this, [this]() {
        syncEmptyStateVisibility();
    });
    // No dataChanged connection: a row-count change always arrives as one of the
    // signals above (the filter is re-applied through rowsInserted/rowsRemoved/
    // layoutChanged), and a cell edit cannot change how many rows are visible.
    // The text box is watched separately: typing while the table is already empty
    // changes which message the panel should show but emits no model signal at all.
    if (serverFilterEdit_ != nullptr) {
        connect(serverFilterEdit_, &QLineEdit::textChanged, this, [this]() {
            syncEmptyStateVisibility();
        });
    }
    syncEmptyStateVisibility();

    compactPanel_ = new QWidget(this);
    compactPanel_->setObjectName(QStringLiteral("compactServerPanel"));
    compactPanel_->setMinimumHeight(0);
    compactPanel_->setProperty("sectionBody", true);
    compactPanelLayout_ = new QVBoxLayout(compactPanel_);
    compactPanelLayout_->setContentsMargins(0, 0, 0, 0);
    compactPanelLayout_->setSpacing(0);
    compactPanel_->hide();

    // Header row above the sections: the grouping toggle and the filter
    // move here while compact (the window parks its auto-switch toggle
    // between them), so location/subscription switching and auto-switch
    // stay visible instead of hiding with the desktop tab row. The
    // section headers below remain the subscription/location picker.
    compactHeaderRow_ = new QWidget(compactPanel_);
    compactHeaderRow_->setObjectName(QStringLiteral("compactHeaderRow"));
    compactHeaderLayout_ = new QHBoxLayout(compactHeaderRow_);
    compactHeaderLayout_->setContentsMargins(0, 0, 0, 0);
    compactHeaderLayout_->setSpacing(6);
    compactPanelLayout_->addWidget(compactHeaderRow_);

    compactSectionsWidget_ = new QWidget(compactPanel_);
    compactSectionsWidget_->setObjectName(QStringLiteral("compactSubscriptionSections"));
    compactSectionsWidget_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    compactSectionsLayout_ = new QVBoxLayout(compactSectionsWidget_);
    compactSectionsLayout_->setContentsMargins(0, 0, 0, 0);
    compactSectionsLayout_->setSpacing(0);
    compactPanelLayout_->addWidget(compactSectionsWidget_, 1);

    topSplitter_ = new QSplitter(Qt::Horizontal, this);
    topSplitter_->setObjectName(QStringLiteral("topSplitter"));
    topSplitter_->setChildrenCollapsible(false);
    topSplitter_->addWidget(serverPanel_);
    topSplitter_->addWidget(sharePanel_);
    topSplitter_->addWidget(compactPanel_);
    topSplitter_->setStretchFactor(0, 4);
    topSplitter_->setStretchFactor(1, 1);
    topSplitter_->setStretchFactor(2, 4);
    topSplitter_->setCollapsible(0, false);
    topSplitter_->setCollapsible(1, false);
    topSplitter_->setCollapsible(2, false);

    logPanel_ = new LogPanelWidget(this);
    logPanel_->setMinimumHeight(0);
    connectionsPanel_ = new ConnectionsPanelWidget(this);

    diagnosticsPanel_ = new QWidget(this);
    diagnosticsPanel_->setObjectName(QStringLiteral("diagnosticsPanel"));
    diagnosticsTabBar_ = new QTabBar(diagnosticsPanel_);
    diagnosticsTabBar_->setObjectName(QStringLiteral("diagnosticsTabBar"));
    diagnosticsTabBar_->addTab(tr("Information"));
    diagnosticsTabBar_->addTab(tr("Connections"));
    diagnosticsTabBar_->setDrawBase(false);
    // Single-tab (log only) until a sing-box/mihomo session proves the
    // connections API exists.
    diagnosticsTabBar_->hide();
    diagnosticsStack_ = new QStackedWidget(diagnosticsPanel_);
    diagnosticsStack_->addWidget(logPanel_);
    diagnosticsStack_->addWidget(connectionsPanel_);
    // One header row: tabs on the left, the current page's own controls
    // (log filter/copy/clear, or the connections count) on the right,
    // instead of a tab row stacked over a title row. The header stack
    // follows the page stack in every path that switches it.
    diagnosticsHeaderStack_ = new QStackedWidget(diagnosticsPanel_);
    diagnosticsHeaderStack_->setObjectName(QStringLiteral("diagnosticsHeaderStack"));
    diagnosticsHeaderStack_->addWidget(logPanel_->takeHeaderRow());
    diagnosticsHeaderStack_->addWidget(connectionsPanel_->takeCountLabel());
    connect(diagnosticsTabBar_, &QTabBar::currentChanged, this, [this](int index) {
        rememberedDiagnosticsTab_ = index;
        diagnosticsStack_->setCurrentIndex(index);
        diagnosticsHeaderStack_->setCurrentIndex(index);
    });
    auto* diagnosticsHeaderRow = new QWidget(diagnosticsPanel_);
    diagnosticsHeaderRow->setObjectName(QStringLiteral("diagnosticsHeaderRow"));
    auto* diagnosticsHeaderLayout = new QHBoxLayout(diagnosticsHeaderRow);
    diagnosticsHeaderLayout->setContentsMargins(0, 0, 0, 0);
    diagnosticsHeaderLayout->setSpacing(6);
    diagnosticsHeaderLayout->addWidget(diagnosticsTabBar_);
    diagnosticsHeaderLayout->addWidget(diagnosticsHeaderStack_, 1);
    auto* diagnosticsLayout = new QVBoxLayout(diagnosticsPanel_);
    diagnosticsLayout->setContentsMargins(0, 0, 0, 0);
    diagnosticsLayout->setSpacing(0);
    diagnosticsLayout->addWidget(diagnosticsHeaderRow);
    diagnosticsLayout->addWidget(diagnosticsStack_, 1);
    // Hidden until the status-bar Information entry (or a restored
    // preference) shows it: the table gets the height by default.
    diagnosticsPanel_->hide();

    rootSplitter_ = new QSplitter(Qt::Vertical, this);
    rootSplitter_->setObjectName(QStringLiteral("rootSplitter"));
    rootSplitter_->setContentsMargins(0, 0, 0, 0);
    rootSplitter_->setChildrenCollapsible(false);
    rootSplitter_->addWidget(topSplitter_);
    rootSplitter_->addWidget(diagnosticsPanel_);
    rootSplitter_->setStretchFactor(0, 4);
    rootSplitter_->setStretchFactor(1, 1);
    rootSplitter_->setCollapsible(0, false);
    rootSplitter_->setCollapsible(1, false);

    outerLayout->addWidget(rootSplitter_);
}

ServerTableView* ServerWorkspaceWidget::serverView() const
{
    return serverView_;
}

QTabBar* ServerWorkspaceWidget::subscriptionTabBar() const
{
    return subscriptionTabBar_;
}

QToolButton* ServerWorkspaceWidget::groupByLocationButton() const
{
    return groupByLocationButton_;
}

QLineEdit* ServerWorkspaceWidget::serverFilterEdit() const
{
    return serverFilterEdit_;
}

SharePanelWidget* ServerWorkspaceWidget::sharePanel() const
{
    return sharePanel_;
}

LogPanelWidget* ServerWorkspaceWidget::logPanel() const
{
    return logPanel_;
}

ConnectionsPanelWidget* ServerWorkspaceWidget::connectionsPanel() const
{
    return connectionsPanel_;
}

QWidget* ServerWorkspaceWidget::diagnosticsPanel() const
{
    return diagnosticsPanel_;
}

void ServerWorkspaceWidget::setConnectionsTabAvailable(bool available)
{
    diagnosticsTabBar_->setVisible(available);
    // With no tabs the log header's own title names the panel; with tabs
    // it would duplicate the Information tab.
    logPanel_->setTitleVisible(!available);
    const int index = available ? rememberedDiagnosticsTab_ : 0;
    diagnosticsStack_->setCurrentIndex(index);
    diagnosticsHeaderStack_->setCurrentIndex(index);
    if (available) {
        diagnosticsTabBar_->setCurrentIndex(rememberedDiagnosticsTab_);
    }
}

void ServerWorkspaceWidget::setDiagnosticsTab(int index)
{
    rememberedDiagnosticsTab_ = qBound(0, index, 1);
    diagnosticsTabBar_->setCurrentIndex(rememberedDiagnosticsTab_);
    const int current = diagnosticsTabBar_->isVisible() ? rememberedDiagnosticsTab_ : 0;
    diagnosticsStack_->setCurrentIndex(current);
    diagnosticsHeaderStack_->setCurrentIndex(current);
}

int ServerWorkspaceWidget::diagnosticsTab() const
{
    return rememberedDiagnosticsTab_;
}

QSplitter* ServerWorkspaceWidget::topSplitter() const
{
    return topSplitter_;
}

QSplitter* ServerWorkspaceWidget::rootSplitter() const
{
    return rootSplitter_;
}

ServerTableEmptyStateWidget* ServerWorkspaceWidget::emptyState() const
{
    return emptyState_;
}

int ServerWorkspaceWidget::countSourceNodesForSubscription(const QAbstractItemModel* sourceModel) const
{
    const auto* tableModel = qobject_cast<const ServerTableModel*>(sourceModel);
    if (tableModel == nullptr || emptyStateListedSubscriptionId_.isEmpty()) {
        return 0;
    }

    // Counted straight off the table rows rather than through a model role: the row set
    // lives in ServerTableModel and asking it is one loop, while the panel only needs the
    // number for the tab that is on screen.
    int count = 0;
    const int rowCount = tableModel->rowCount();
    for (int row = 0; row < rowCount; ++row) {
        const ServerTableRow* item = tableModel->itemAt(row);
        if (item != nullptr && item->subId.trimmed() == emptyStateListedSubscriptionId_) {
            ++count;
        }
    }
    return count;
}

QString ServerWorkspaceWidget::subscriptionIdWithNodes() const
{
    const auto* proxyModel = serverView_ == nullptr
        ? nullptr
        : qobject_cast<const QSortFilterProxyModel*>(serverView_->model());
    const auto* tableModel = proxyModel == nullptr
        ? nullptr
        : qobject_cast<const ServerTableModel*>(proxyModel->sourceModel());
    if (tableModel == nullptr) {
        return {};
    }

    for (const SubItem& subscription : emptyStateSubscriptions_) {
        const QString subscriptionId = subscription.id.trimmed();
        if (!subscription.enabled || subscriptionId.isEmpty()) {
            continue;
        }
        for (int row = 0; row < tableModel->rowCount(); ++row) {
            const ServerTableRow* item = tableModel->itemAt(row);
            if (item != nullptr && item->subId.trimmed() == subscriptionId) {
                return subscriptionId;
            }
        }
    }

    return {};
}

bool ServerWorkspaceWidget::hasTabForSubscription(const QString& subscriptionId) const
{
    if (subscriptionTabBar_ == nullptr || subscriptionId.trimmed().isEmpty()) {
        return false;
    }

    const QString tabKey = SubscriptionViewSupport::tabKeyFromSelectionId(subscriptionId);
    for (int index = 0; index < subscriptionTabBar_->count(); ++index) {
        if (subscriptionTabBar_->tabData(index).toString() == tabKey) {
            return true;
        }
    }

    return false;
}

void ServerWorkspaceWidget::goToSubscriptionTabWithNodes()
{
    if (subscriptionTabBar_ == nullptr) {
        return;
    }

    const QString tabKey = SubscriptionViewSupport::tabKeyFromSelectionId(subscriptionIdWithNodes());
    for (int index = 0; index < subscriptionTabBar_->count(); ++index) {
        if (subscriptionTabBar_->tabData(index).toString() == tabKey) {
            subscriptionTabBar_->setCurrentIndex(index);
            return;
        }
    }
}

void ServerWorkspaceWidget::setImportFailure(const QString& reason)
{
    if (emptyState_ == nullptr) {
        return;
    }

    emptyState_->setImportFailure(reason);
}

QString ServerWorkspaceWidget::importFailure() const
{
    return emptyState_ == nullptr ? QString() : emptyState_->importFailure();
}

void ServerWorkspaceWidget::syncEmptyStateVisibility()
{
    if (serverView_ == nullptr || emptyState_ == nullptr) {
        return;
    }

    // The view is given the proxy model, so its own rowCount() is the visible row set
    // and the proxy's source is what the app actually holds. The source count is the
    // one signal that separates "nothing imported" from "imported but produced
    // nothing" -- both leave the visible count at zero.
    const auto* proxyModel = qobject_cast<const QSortFilterProxyModel*>(serverView_->model());
    const bool hasRows = proxyModel != nullptr && proxyModel->rowCount() > 0;
    // The panel's "no match" wording is only right when the user's own text filter is
    // what emptied the table. Read it from the box rather than from the proxy: the
    // subscription-tab filter also empties the table, and when both are active the
    // visible row set does not change, so the proxy emits no signal to react to.
    const bool textFilterActive = serverFilterEdit_ != nullptr
        && !serverFilterEdit_->text().trimmed().isEmpty();
    const QAbstractItemModel* sourceModel = proxyModel == nullptr ? nullptr : proxyModel->sourceModel();
    const int sourceRowCount = sourceModel == nullptr ? 0 : sourceModel->rowCount();
    // How many nodes the app holds for the tab that is on screen. The model's total
    // count cannot answer that: a broken subscription sitting next to a healthy one
    // leaves the total non-zero while the subscription itself downloaded nothing, and
    // that is precisely the state whose fix is a refresh.
    const int listedSubscriptionNodeCount = countSourceNodesForSubscription(sourceModel);

    const ServerEmptyStatePolicy::State state = ServerEmptyStatePolicy::decide(
        hasRows,
        textFilterActive,
        sourceRowCount,
        emptyStateSubscriptions_,
        emptyStateListedSubscriptionId_,
        listedSubscriptionNodeCount);

    // The id names the subscription in the wording, and "Ungrouped" has no name to print
    // -- an empty id already falls back to the generic phrasing there.
    emptyState_->setSubscriptions(emptyStateSubscriptions_, emptyStateListedSubscriptionId_);
    emptyState_->setState(state, emptyStateListedSubscriptionId_, textFilterActive);
    // The "go to tab" button is only offered when there is a tab to go to:
    // in location mode the bar holds location items, not subscriptions, and
    // a button that switches nothing would be worse than no button.
    emptyState_->setGoToTabAvailable(hasTabForSubscription(subscriptionIdWithNodes()));
    // setState() rebuilds the wording only when the state or the named subscription
    // changed, and setSubscriptions() only when the context did. A repaint that moves
    // neither -- same tab, same state -- still has to re-ask the button's gate, so the
    // rebuild path is not the only place this happens.
    // Both calls above can return early when nothing they compare changed, and the button
    // is the one thing neither of them owns -- its gate lives in the window. Re-asking it
    // is what keeps a repaint honest without depending on either early return.
    emptyState_->refreshActionEnablement();
    // Exactly one of the two is visible. The table is hidden while the empty
    // state shows, so the panel reads as a single placeholder instead of a blank
    // grid above a block of text.
    serverView_->setVisible(hasRows);
    emptyState_->setVisible(!hasRows);
}

void ServerWorkspaceWidget::setGroupByLocationMode(bool enabled)
{
    if (subscriptionTabBarContainer_ == nullptr || groupByLocationButton_ == nullptr) {
        return;
    }
    // The QSS half of the location mode: the container property keys the tab-bar-only rules
    // (compact padding), the header row property turns the table's top edge accent green. Both
    // need property + repolish, because a stylesheet only re-evaluates after the widget is told
    // its style changed.
    subscriptionTabBarContainer_->setProperty("locationMode", enabled ? QVariant(true) : QVariant());
    subscriptionTabBarContainer_->style()->unpolish(subscriptionTabBarContainer_);
    subscriptionTabBarContainer_->style()->polish(subscriptionTabBarContainer_);
    if (serverHeaderRow_ != nullptr) {
        serverHeaderRow_->setProperty("locationMode", enabled ? QVariant(true) : QVariant());
        serverHeaderRow_->style()->unpolish(serverHeaderRow_);
        serverHeaderRow_->style()->polish(serverHeaderRow_);
    }

    // The icon must match the checked state even when that state was set with signals blocked
    // (the restore path): a checked button showing the unchecked glyph paints accent-on-accent,
    // which reads as an empty button. setChecked is signal-blocked here because the mode change
    // is this call's input, not an event to react to again.
    if (groupByLocationButton_->isChecked() != enabled) {
        const QSignalBlocker blocker(groupByLocationButton_);
        groupByLocationButton_->setChecked(enabled);
    }
    groupByLocationButton_->setIcon(enabled
        ? QIcon(QStringLiteral(":/flags/group-checked.svg"))
        : AppTheme::accentSvgIcon(QStringLiteral(":/flags/group.svg")));
}

void ServerWorkspaceWidget::setEmptyStateCanStartBackgroundTask(std::function<bool()> predicate)
{
    emptyStateCanStartBackgroundTask_ = std::move(predicate);
    if (emptyState_ != nullptr) {
        emptyState_->setCanStartBackgroundTask(emptyStateCanStartBackgroundTask_);
    }
}

void ServerWorkspaceWidget::setEmptyStateContext(
    const QList<SubItem>& subscriptions,
    const QString& listedSubscriptionId)
{
    emptyStateSubscriptions_ = subscriptions;
    emptyStateListedSubscriptionId_ = listedSubscriptionId.trimmed();
    syncEmptyStateVisibility();
}

void ServerWorkspaceWidget::setCompactMode(bool compact)
{
    if (compactMode_ == compact) {
        syncCompactSections();
        return;
    }

    compactMode_ = compact;
    if (compactMode_) {
        if (compactPanelLayout_ != nullptr) {
            compactPanelLayout_->setContentsMargins(
                CompactPanelPadding,
                CompactPanelPadding,
                CompactPanelPadding,
                CompactPanelPadding);
            compactPanelLayout_->setSpacing(CompactSectionSpacing);
        }
        if (serverPanel_ != nullptr) {
            serverPanel_->hide();
        }
        if (compactPanel_ != nullptr) {
            compactPanel_->show();
        }
        if (sharePanel_ != nullptr) {
            // A share panel that was open (manually, in the medium band)
            // comes back when compact ends; only an auto-collapsed one
            // stays collapsed in the medium band.
            if (sharePanel_->isVisible()) {
                shareAutoCollapsed_ = false;
            }
            sharePanel_->hide();
        }
        moveGroupByLocationButtonToCompact();
        moveServerFilterToCompact();
        rebuildCompactSections();
        moveServerViewToCompact();
        syncResponsiveColumnVisibility();
        syncResponsiveFilterWidth();
        scheduleColumnFit(-1);
    } else {
        if (compactPanelLayout_ != nullptr) {
            compactPanelLayout_->setContentsMargins(0, 0, 0, 0);
            compactPanelLayout_->setSpacing(0);
        }
        moveGroupByLocationButtonToDesktop();
        moveServerFilterToDesktop();
        moveServerViewToDesktop();
        if (compactPanel_ != nullptr) {
            compactPanel_->hide();
        }
        if (serverPanel_ != nullptr) {
            serverPanel_->show();
        }
        // Leaving compact may land in the medium band, where Address stays
        // hidden and an auto-collapsed share panel stays collapsed.
        syncResponsiveColumnVisibility();
        syncResponsiveFilterWidth();
        syncSharePanelVisibility();
        scheduleColumnFit(-1);
    }
}

bool ServerWorkspaceWidget::compactMode() const
{
    return compactMode_;
}

bool ServerWorkspaceWidget::mediumMode() const
{
    return mediumMode_;
}

bool ServerWorkspaceWidget::revealSharePanelIfAutoCollapsed()
{
    if (!shareAutoCollapsed_ || sharePanel_ == nullptr || sharePanel_->isVisible()) {
        return false;
    }
    shareAutoCollapsed_ = false;
    sharePanel_->setVisible(sharePanel_->previewVisible());
    scheduleColumnFit(-1);
    return true;
}

QList<int> ServerWorkspaceWidget::preferredServerColumnWidths() const
{
    return preferredColumnWidths_;
}

void ServerWorkspaceWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    setMediumMode(ColumnLayout::isMediumWidth(width()));
}

bool ServerWorkspaceWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (serverView_ != nullptr && watched == serverView_->viewport()
        && event != nullptr && event->type() == QEvent::Resize) {
        fitServerColumnWidths();
    }
    return QWidget::eventFilter(watched, event);
}

void ServerWorkspaceWidget::setMediumMode(bool medium)
{
    if (mediumMode_ == medium) {
        return;
    }
    mediumMode_ = medium;
    if (mediumMode_ && !compactMode_ && sharePanel_ != nullptr && sharePanel_->isVisible()) {
        // Entering the band auto-collapses the share panel so the table
        // keeps the full width; reopening it manually still works, and the
        // hidden Address column plus the column fit keep Result in view
        // even at 800px with the panel open.
        shareAutoCollapsed_ = true;
        sharePanel_->hide();
    }
    syncResponsiveColumnVisibility();
    syncResponsiveFilterWidth();
    if (!mediumMode_) {
        syncSharePanelVisibility();
    }
    scheduleColumnFit(-1);
}

void ServerWorkspaceWidget::syncResponsiveColumnVisibility()
{
    if (serverView_ == nullptr) {
        return;
    }
    serverView_->setColumnHidden(ColumnLayout::TypeColumn, compactMode_);
    serverView_->setColumnHidden(ColumnLayout::AddressColumn, compactMode_ || mediumMode_);
}

void ServerWorkspaceWidget::syncResponsiveFilterWidth()
{
    if (serverFilterEdit_ == nullptr || filterPreferredMinimumWidth_ <= 0) {
        return;
    }
    // In the medium band (and compact) the filter box may shrink well below
    // its preferred width instead of squeezing the tab bar out; the clear
    // button and placeholder still read at this width.
    serverFilterEdit_->setMinimumWidth(
        (compactMode_ || mediumMode_)
            ? qMin(filterPreferredMinimumWidth_, HeaderFilterShrunkMinimumWidth)
            : filterPreferredMinimumWidth_);
}

void ServerWorkspaceWidget::syncSharePanelVisibility()
{
    if (sharePanel_ == nullptr) {
        return;
    }
    const bool visible = sharePanel_->previewVisible()
        && !compactMode_
        && !(mediumMode_ && shareAutoCollapsed_);
    sharePanel_->setVisible(visible);
    if (!mediumMode_) {
        shareAutoCollapsed_ = false;
    }
}

void ServerWorkspaceWidget::scheduleColumnFit(int honoredColumn)
{
    pendingHonoredColumn_ = honoredColumn;
    if (columnFitScheduled_) {
        return;
    }
    columnFitScheduled_ = true;
    QMetaObject::invokeMethod(
        this,
        [this]() {
            columnFitScheduled_ = false;
            const int honored = pendingHonoredColumn_;
            pendingHonoredColumn_ = -1;
            fitServerColumnWidths(honored);
        },
        Qt::QueuedConnection);
}

void ServerWorkspaceWidget::fitServerColumnWidths(int honoredColumn)
{
    if (serverView_ == nullptr || serverView_->horizontalHeader() == nullptr
        || preferredColumnWidths_.size() < ColumnLayout::ColumnCount) {
        return;
    }
    const int viewportWidth = serverView_->viewport()->width();
    if (viewportWidth <= 0) {
        return;
    }

    std::array<int, ColumnLayout::ColumnCount> preferred{};
    std::array<bool, ColumnLayout::ColumnCount> visible{};
    for (int column = 0; column < ColumnLayout::ColumnCount; ++column) {
        preferred.at(column) = preferredColumnWidths_.at(column);
        visible.at(column) = !serverView_->isColumnHidden(column);
    }
    const auto fitted = ColumnLayout::fitColumnWidths(
        preferred, visible, viewportWidth, honoredColumn);

    QHeaderView* header = serverView_->horizontalHeader();
    applyingResponsiveColumnWidths_ = true;
    // Mirrored as a property so WindowLayoutStateController can tell these
    // layout resizes from a user drag and not persist them as manual widths.
    setProperty("applyingResponsiveColumnWidths", true);
    for (int column = 0; column < ColumnLayout::ColumnCount; ++column) {
        if (header->sectionSize(column) != fitted.at(column)) {
            header->resizeSection(column, fitted.at(column));
        }
    }
    setProperty("applyingResponsiveColumnWidths", false);
    applyingResponsiveColumnWidths_ = false;
}

QHBoxLayout* ServerWorkspaceWidget::compactHeaderLayout() const
{
    return compactHeaderLayout_;
}

void ServerWorkspaceWidget::syncCompactSections()
{
    if (compactMode_) {
        rebuildCompactSections();
        moveServerViewToCompact();
    }
}

void ServerWorkspaceWidget::setCompactContextMenuHandler(std::function<void(const QString&, const QPoint&)> handler)
{
    compactContextMenuHandler_ = std::move(handler);
}

void ServerWorkspaceWidget::setCompactSelectionHandler(std::function<void(const QString&)> handler)
{
    compactSelectionHandler_ = std::move(handler);
}

void ServerWorkspaceWidget::setGroupByLocationContextMenu(
    std::function<bool()> autoSwitchChecked,
    std::function<void(bool)> autoSwitchToggled,
    std::function<bool()> autoSwitchAvailable)
{
    groupMenuAutoSwitchChecked_ = std::move(autoSwitchChecked);
    groupMenuAutoSwitchToggled_ = std::move(autoSwitchToggled);
    groupMenuAutoSwitchAvailable_ = std::move(autoSwitchAvailable);
    if (groupByLocationButton_ != nullptr) {
        groupByLocationButton_->setContextMenuPolicy(Qt::CustomContextMenu);
    }
}

void ServerWorkspaceWidget::rebuildCompactSections()
{
    if (compactSectionsLayout_ == nullptr || subscriptionTabBar_ == nullptr) {
        return;
    }

    const QString currentTabKey = subscriptionTabBar_->currentIndex() < 0
        ? QStringLiteral("ungrouped")
        : subscriptionTabBar_->tabData(subscriptionTabBar_->currentIndex()).toString();

    while (compactSectionsLayout_->count() > 0) {
        QLayoutItem* item = compactSectionsLayout_->takeAt(0);
        // serverView_ and emptyState_ are borrowed for the section body, not
        // owned by the layout, so they survive the rebuild.
        if (item->widget() != nullptr && item->widget() != serverView_ && item->widget() != emptyState_) {
            item->widget()->hide();
            item->widget()->deleteLater();
        }
        delete item;
    }

    for (int index = 0; index < subscriptionTabBar_->count(); ++index) {
        const QString tabKey = subscriptionTabBar_->tabData(index).toString();
        auto* header = new CompactSubscriptionHeader(tabKey, compactSectionsWidget_);
        header->setLabel(subscriptionTabBar_->tabText(index));
        header->setExpanded(tabKey == currentTabKey);
        const auto selectSection = [this, tabKey]() {
            if (subscriptionTabBar_ == nullptr) {
                return;
            }
            for (int tabIndex = 0; tabIndex < subscriptionTabBar_->count(); ++tabIndex) {
                if (subscriptionTabBar_->tabData(tabIndex).toString() == tabKey) {
                    subscriptionTabBar_->setCurrentIndex(tabIndex);
                    break;
                }
            }
            if (compactSelectionHandler_) {
                compactSelectionHandler_(tabKey);
            } else {
                syncCompactSections();
            }
        };
        connect(header, &QToolButton::clicked, this, [selectSection](bool) {
            selectSection();
        });
        connect(header, &QWidget::customContextMenuRequested, this, [this, header, tabKey](const QPoint& position) {
            if (compactContextMenuHandler_) {
                compactContextMenuHandler_(tabKey, header->mapToGlobal(position));
            }
        });
        compactSectionsLayout_->addWidget(header);

        if (tabKey == currentTabKey && serverView_ != nullptr) {
            compactSectionsLayout_->addWidget(serverView_, 1);
            if (emptyState_ != nullptr) {
                // Same section body as the table; only one of the two is ever
                // visible, and syncEmptyStateVisibility() decides which.
                compactSectionsLayout_->addWidget(emptyState_, 1);
            }
        }
        if (index + 1 < subscriptionTabBar_->count()) {
            compactSectionsLayout_->addSpacing(CompactSectionSpacing);
        }
    }
}

void ServerWorkspaceWidget::moveServerFilterToDesktop()
{
    if (subscriptionTabBarLayout_ == nullptr || serverFilterEdit_ == nullptr) {
        return;
    }

    serverFilterEdit_->setParent(subscriptionTabBarContainer_);
    subscriptionTabBarLayout_->addWidget(serverFilterEdit_, 0, Qt::AlignVCenter);
    serverFilterEdit_->show();
}

void ServerWorkspaceWidget::moveServerFilterToCompact()
{
    if (compactHeaderLayout_ == nullptr || serverFilterEdit_ == nullptr) {
        return;
    }

    serverFilterEdit_->setParent(compactHeaderRow_);
    compactHeaderLayout_->addWidget(serverFilterEdit_, 1, Qt::AlignVCenter);
    serverFilterEdit_->show();
}

void ServerWorkspaceWidget::moveGroupByLocationButtonToDesktop()
{
    if (subscriptionTabBarLayout_ == nullptr || groupByLocationButton_ == nullptr) {
        return;
    }

    groupByLocationButton_->setParent(subscriptionTabBarContainer_);
    subscriptionTabBarLayout_->insertWidget(0, groupByLocationButton_, 0, Qt::AlignVCenter);
    groupByLocationButton_->show();
}

void ServerWorkspaceWidget::moveGroupByLocationButtonToCompact()
{
    if (compactHeaderLayout_ == nullptr || groupByLocationButton_ == nullptr) {
        return;
    }

    groupByLocationButton_->setParent(compactHeaderRow_);
    compactHeaderLayout_->insertWidget(0, groupByLocationButton_, 0, Qt::AlignVCenter);
    groupByLocationButton_->show();
}

void ServerWorkspaceWidget::moveServerViewToDesktop()
{
    if (serverPanelLayout_ == nullptr || serverView_ == nullptr) {
        return;
    }

    serverView_->setParent(serverPanel_);
    serverView_->setProperty("compactServerTable", false);
    AppTheme::refreshStyle(serverView_);
    serverPanelLayout_->addWidget(serverView_, 1);
    if (emptyState_ != nullptr) {
        // Re-inserted after the table so the two keep their declaration order in
        // the layout; the empty state is only ever the visible one.
        serverPanelLayout_->addWidget(emptyState_, 1);
    }
    syncEmptyStateVisibility();
}

void ServerWorkspaceWidget::moveServerViewToCompact()
{
    if (compactSectionsLayout_ == nullptr || serverView_ == nullptr) {
        return;
    }

    serverView_->setParent(compactSectionsWidget_);
    serverView_->setProperty("compactServerTable", true);
    AppTheme::refreshStyle(serverView_);
    if (emptyState_ != nullptr) {
        // The empty state follows the table into the compact sections, otherwise
        // the hidden serverPanel_ would take it off screen with it. It is added
        // to the section layout by rebuildCompactSections(), which runs before
        // this on every path that enters compact mode.
        emptyState_->setParent(compactSectionsWidget_);
    }
    syncEmptyStateVisibility();
}
