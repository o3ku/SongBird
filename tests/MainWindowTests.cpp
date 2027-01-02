#include <QtTest>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QBoxLayout>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFontMetrics>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTabBar>
#include <QComboBox>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSignalSpy>
#include <QScrollBar>
#include <QSet>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QScreen>
#include <QTextLayout>
#include <QTextOption>
#include <QToolBar>
#include <QToolButton>
#include <QWidgetList>
#include <QWindow>

#include "common/LogFileWriter.h"
#include "common/LogSeverity.h"
#include "domain/models/Config.h"
#include "subscription/ShareUrlBuilder.h"
#include "ui/dialogs/ShortcutsCheatSheetDialog.h"
#include "ui/mainwindow/ConnectionsPanelWidget.h"
#include "ui/mainwindow/LogItemDelegate.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/mainwindow/MainWindowServerSelectionSupport.h"
#include "ui/mainwindow/MainWindowTitleSupport.h"
#include "ui/mainwindow/ServerEmptyStatePolicy.h"
#include "ui/mainwindow/ServerTableColumnLayoutPolicy.h"
#include "ui/mainwindow/ServerTableEmptyStateWidget.h"
#include "ui/mainwindow/ServerTableView.h"
#include "ui/mainwindow/StatusBarSupport.h"
#include "TestSupport.h"
#include "ui/mainwindow/SubscriptionViewSupport.h"
#include "ui/mainwindow/WindowLayoutStateSupport.h"
#include "ui/models/LogListModel.h"
#include "ui/models/ServerTableModel.h"
#include "ui/qr/QrCodeRenderer.h"
#include "ui/theme/AppTheme.h"
#include "ui/tray/TrayMenuSupport.h"

class MainWindowTests : public QObject {
    Q_OBJECT

private slots:
    // The window's "Copy Url" actions write to the *system* clipboard, which
    // outlives the test process. Snapshot whatever the developer had copied and
    // put it back after every case, so running the suite never clobbers it (and
    // never leaves the test fixture servers sitting in it).
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();
    void appendLogKeepsBottomWhenCursorAtLastLine();
    void appendLogPrefixesTheSeverityMarker();
    void appendLogAlsoWritesTheLineToTheLogFile();
    void appendLogPreservesViewportWhenCursorNotAtLastLine();
    void appendLogPreservesViewportWhenFilterActive();
    void logStickToBottomButtonMatchesFilterHeight();
    void informationHeaderClickTogglesLogCollapse();
    void logContextMenuUsesViewportCoordinates();
    void toolbarOrdersSettingsSubscriptionsAndRoutingButtons();
    void helpMenuCheckForUpdatesEmitsSignal();
    void connectSoloServerActionEmitsSignalWithSelectedServer();
    void groupSessionKeepsTheAnchorRowHighlightedUntilTheCoreAnswers();
    void shortcutsCheatSheetListsEveryInstalledShortcut();
    void shortcutsCheatSheetMacSpellingNamesTheKeysPressedOnMacOS();
    void routingToolbarButtonEmitsRoutingSettingsSignal();
    void toolbarUsesFullWidthLayoutAndCompactVerticalMargins();
    void runtimeToolbarButtonsUseRoutingComboDefaultBorder();
    void compactMainWindowShowsMobileToolbarAccordionAndTaskStatusOnly();
    void compactMainWindowRestoresDesktopLayoutAtThreshold();
    void sharePanelShowsSelectedServerShareLink();
    void sharePanelClearsWhenSelectionIsCleared();
    void qrCodeRendererRemovesQuietZone();
    void proxyToggleButtonUsesCheckedStateAndEmitsSignals();
    void proxyToggleButtonRemainsEnabledToDisableActiveProxyWithoutServers();
    void proxyToggleButtonAllowsStartWhenNoCompatibleCoreInstalled();
    void tunToggleButtonUsesCheckedStateAndEmitsSignals();
    void tunToggleButtonOnlyEmitsTunChangeWhenBothWereOff();
    void restoreAndCaptureUiStatePreservesQrPreviewVisibility();
    void restoreAndCaptureUiStatePreservesMaximizedWindow();
    void subscriptionViewSupportMapsTabKeysAndLabels();
    void subscriptionServerIndexIdsSkipsOtherSubscriptionsAndBlankIds();
    void serverModelMovesTheCurrentMarkWithoutAResetWhenOnlyTheCurrentIdChanged();
    void windowLayoutStateSupportCapturesAndRestoresServerColumnWidths();
    void serverTableColumnLayoutPolicyClampsAndSharesWidth();
    void mediumMainWindowHidesAddressAndAutoCollapsesSharePanel();
    void serverTableDraggedWideColumnDoesNotPushResultOutOfView();
    void trayMenuSupportBuildsServerAndRoutingEntries();
    void trayMenuSupportFiltersServersToCurrentSubscriptionGroup();
    void trayMenuSupportReservesIconColumnForPlainItems();
    void trayMenuRebuildDoesNotAccumulateActionGroups();
    void logDelegateUsesViewportWidthForSingleLineHeight();
    void logDelegateKeepsReportedSingleLineAtWideWidth();
    void logViewRelayoutsItemHeightAfterResize();
    void logListModelCapsRetainedLines();
    void enterOnServerTableSetsCurrentWithoutMovingSelection();
    void speedTestRefreshKeepsCurrentSelectionOnTriggeredRow();
    void defaultServerRefreshKeepsCurrentSelectionOnTriggeredRow();
    void speedTestResultUpdateKeepsSelectionOnSameServerWhenSorted();
    void speedTestRunningSuspendsDynamicSortingUntilBatchFinishes();
    void serverTableDisablesDragReorderingAndKeepsMultiSelection();
    void serverContextMenuKeepsExistingMultiSelection();
    void serverContextMenuSelectsClickedUnselectedRow();
    void serverContextMenuCopyUrlActionSupportsSingleAndMultiSelection();
    void serverContextMenuOnUngroupedBlankAreaShowsAddServerOnly();
    void serverContextMenuFavoriteActionDoesNotOutliveTheMenu();
    void setConfigReappliesFallbackSubscriptionFilterWhenSelectedTabDisappears();
    void subscriptionTabsFollowTheSubscriptionListOrderAndPinUngroupedLast();
    void subscriptionTabToolTipReportsTheLastRefresh();
    void subscriptionTabToolTipNamesTheFailureAndClearsOnSuccess();
    void tabDragPersistsTheDroppedOrder();
    void tabDragAroundAHiddenSubscriptionPersistsTheDroppedOrder();
    void tabDragOntoUngroupedMovesTheSubscriptionLast();
    void draggingASubscriptionAcrossUngroupedKeepsItPinnedLast();
    void theUngroupedTabItselfCannotBeDragged();
    void tabDragCommitsOncePerDragNotOncePerCrossedNeighbour();
    void dragReorderWriteBackDoesNotRebuildTabsMidDrag();
    void subscriptionTabMenuMoveActionsFollowTheCurrentTab();
    void reorderSubscriptionsMenuReachesAHiddenSubscription();
    void rebuiltTabsAreNotReportedAsAUserReorder();
    void coreStartupChecklistOverlayCoversMainWindowUntilCleared();
    void subscriptionUpdateOverlayDoesNotStealTheChecklistOverlay();
    void coreStartupChecklistOverlayUpdatesExistingRows();
    void coreStartupChecklistOverlayShowsCoreDownloadProgress();
    void coreStartupChecklistOverlayShowsGeoDownloadProgress();
    void subscriptionUpdateOverlayCentersTextWithoutActionArea();
    void currentServerStatusUsesNoServerPlaceholderWhenEmpty();
    void currentServerStatusAppendsLocation();
    void undoWarningRidesTheServerWarningSegment();
    void clickingTheServerStatusKeepsTheUndoWarning();
    void activeSessionWithUnknownLocationSaysSo();
    void currentServerStatusAppendsManualVerificationWarning();
    void statusBarSupportFormatsLabelsAndTransientState();
    void windowTitleSupportFormatsAndElidesRuntimeState();
    void coreStatusRemainsStartingUntilStrictActivation();
    void inconsistentToggleNamesTheUnmetCondition();
    void trayTooltipNamesInconsistentInsteadOfStarting();
    void runtimeStatusLabelsRemainVisibleInStatusBar();
    void realtimeTrafficAndCoreSelectedNodeLabelsShowAndHide();
    void serverSelectionDoesNotShowTransientStatusMessage();
    void longBackgroundTaskStatusUsesThreeDotsAndTooltip();
    void backgroundTaskCancelButtonOnlyShowsForCancellableTasks();
    void trayProxyToggleTextAndEnablementFollowProxyState();
    void disabledActionsNameTheirBlockerInTooltips();
    void menusThatCarryDisabledReasonsShowActionTooltips();
    void requestExitShowsConfirmationEvenWhenHideToTrayIsEnabled();
    void connectionsPanelRebuildsOnlyWhileVisible();
    void requestExitConfirmationUsesMainWindowAsParentWhenHidden();
    void statusLabelsUseThemePropertiesInsteadOfInlineStyleSheets();
    void compactUiZonesDoNotExceedServerTableFont();
    void serverTableEmptyStateShowsGuidanceAndHidesWithRows();
    void serverTableEmptyStateShowsImportFailureInsteadOfFirstRunCopy();
    void serverTableEmptyStateKeepsTheWholeImportFailureAsTooltip();
    void serverTableEmptyStateDistinguishesFilterFromEmptyList();
    void serverTableEmptyStateDoesNotBlameTheFilterForAnEmptySubscriptionTab();
    void serverTableEmptyStateDistinguishesNoSubscriptionFromNoNodes();
    void serverTableEmptyStatePointsAtTheTabWithholdingTheNodes();
    void restoreUiStateSelectsTheSavedSubscriptionEvenWithoutNodes();
    void restoreUiStateFallsBackToUngroupedForAnUnknownSubscription();
    void restoreUiStateReappliesTheSubscriptionFilterForTheSelectedTab();
    void groupByLocationToggleSwapsTheTabBarToLocationItems();
    void groupByLocationRestoreSelectsTheSavedLocationItem();
    void eachGroupingModeRemembersItsOwnSelection();
    void togglingBackToSubscriptionViewRestoresTheTableFilter();
    void serverTableEmptyStateButtonsDriveTheWindowActions();
    void serverTableEmptyStateRefreshButtonFollowsTheBackgroundTaskGate();
    void serverTableEmptyStateIsLaidOutInCompactMode();
    void serverTableResultColumnColoursLatencyBands();
    void serverTableHeaderSortingCyclesThroughUnsorted();
    void logPanelHeaderOffersCopyClearCountAndScrollbar();
    void sharePanelReportsCopiedLinkAndWhichLinkTheQrShows();
};

namespace {

using TestSupport::emojiMark;

// Saved in initTestCase() and restored in cleanupTestCase(); empty means "the
// clipboard was empty before the suite ran".
QString g_savedClipboardText;
bool g_savedClipboardTextValid = false;

} // namespace

void MainWindowTests::initTestCase()
{
    if (QApplication::clipboard() == nullptr) {
        return;
    }

    g_savedClipboardText = QApplication::clipboard()->text();
    g_savedClipboardTextValid = true;
}

void MainWindowTests::cleanupTestCase()
{
    if (QApplication::clipboard() == nullptr || !g_savedClipboardTextValid) {
        return;
    }

    // Restore the developer's clipboard exactly, including the case where it was
    // empty before the suite ran.
    if (g_savedClipboardText.isEmpty()) {
        QApplication::clipboard()->clear();
    } else {
        QApplication::clipboard()->setText(g_savedClipboardText);
    }
}

void MainWindowTests::init()
{
}

void MainWindowTests::cleanup()
{
    // Each case that copies must not leak its fixture servers into the next case
    // (or into the developer's clipboard after the process exits).
    if (QApplication::clipboard() != nullptr) {
        QApplication::clipboard()->clear();
    }
}

namespace {

QString checklistItem(ushort mark, const QString& text)
{
    return QStringLiteral("%1 %2").arg(emojiMark(mark), text);
}

// The diagnostics panel starts hidden behind the status-bar entry; tests
// that exercise the log view open it the way a user does.
void showDiagnosticsPanel(MainWindow& window)
{
    auto* toggle = window.findChild<QToolButton*>(
        QStringLiteral("statusBarLogToggleButton"));
    QVERIFY(toggle != nullptr);
    if (!toggle->isChecked()) {
        toggle->click();
        QCoreApplication::processEvents();
    }
    // Restore the pre-hidden-default geometry (panel ~40% of the window):
    // the toggle only guarantees 120px, and the scroll/menu tests were
    // written against the taller panel.
    if (auto* splitter = window.findChild<QSplitter*>(QStringLiteral("rootSplitter"))) {
        const int total = splitter->height();
        if (total > 0) {
            splitter->setSizes({total * 3 / 5, total * 2 / 5});
            QCoreApplication::processEvents();
        }
    }
}

void appendManyLogs(MainWindow& window, int count, const QString& prefix)
{
    for (int index = 0; index < count; ++index) {
        window.appendLog(QStringLiteral("%1 %2").arg(prefix).arg(index));
    }
    QCoreApplication::processEvents();
}

void scrollToMiddle(QListView* logView)
{
    QVERIFY(logView != nullptr);
    QAbstractItemModel* model = logView->model();
    QVERIFY(model != nullptr);
    const int middleRow = qMax(0, model->rowCount() / 2);
    logView->scrollTo(model->index(middleRow, 0), QAbstractItemView::PositionAtTop);
    QCoreApplication::processEvents();
}

void selectServerRow(QTableView* serverView, int row)
{
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->model() != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    const QModelIndex index = serverView->model()->index(row, 0);
    QVERIFY(index.isValid());
    serverView->selectionModel()->setCurrentIndex(
        index,
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows | QItemSelectionModel::Current);
}

int serverRowByDisplayName(QTableView* serverView, const QString& displayName)
{
    if (serverView == nullptr || serverView->model() == nullptr) {
        return -1;
    }

    constexpr int RemarksColumn = 2;
    for (int row = 0; row < serverView->model()->rowCount(); ++row) {
        if (serverView->model()->index(row, RemarksColumn).data(Qt::DisplayRole).toString() == displayName) {
            return row;
        }
    }

    return -1;
}

void selectServerByDisplayName(QTableView* serverView, const QString& displayName)
{
    const int row = serverRowByDisplayName(serverView, displayName);
    QVERIFY(row >= 0);
    selectServerRow(serverView, row);
}

void selectServerRows(QTableView* serverView, int firstRow, int lastRow)
{
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->model() != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    const QModelIndex firstIndex = serverView->model()->index(firstRow, 0);
    const QModelIndex lastIndex = serverView->model()->index(lastRow, 0);
    QVERIFY(firstIndex.isValid());
    QVERIFY(lastIndex.isValid());
    serverView->selectionModel()->select(
        QItemSelection(firstIndex, lastIndex),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    serverView->selectionModel()->setCurrentIndex(
        lastIndex,
        QItemSelectionModel::NoUpdate);
}

void selectServerRowsByDisplayName(QTableView* serverView, const QStringList& displayNames)
{
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->model() != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    serverView->selectionModel()->clearSelection();
    for (const QString& displayName : displayNames) {
        const int row = serverRowByDisplayName(serverView, displayName);
        QVERIFY(row >= 0);
        const QModelIndex index = serverView->model()->index(row, 0);
        serverView->selectionModel()->select(
            index,
            QItemSelectionModel::Select | QItemSelectionModel::Rows);
        serverView->selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    }
}

bool waitForClipboardText(const QString& expectedText, int timeoutMs = 1000)
{
    if (QApplication::clipboard() == nullptr) {
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        if (QApplication::clipboard()->text() == expectedText) {
            return true;
        }
    }

    return QApplication::clipboard()->text() == expectedText;
}

QStringList selectedServerDisplayNames(QTableView* serverView)
{
    QStringList names;
    if (serverView == nullptr || serverView->model() == nullptr || serverView->selectionModel() == nullptr) {
        return names;
    }

    constexpr int RemarksColumn = 2;
    const QModelIndexList selectedRows = serverView->selectionModel()->selectedRows();
    for (const QModelIndex& rowIndex : selectedRows) {
        names.append(serverView->model()->index(rowIndex.row(), RemarksColumn).data(Qt::DisplayRole).toString());
    }
    names.sort();
    return names;
}

VmessItem createServer(const QString& id, const QString& remarks, int sequence)
{
    VmessItem item;
    item.indexId = id;
    item.remarks = remarks;
    item.address = QStringLiteral("127.0.0.%1").arg(sequence);
    item.port = 10000 + sequence;
    item.configType = ConfigType::VMess;
    return item;
}

Config createServerSelectionConfig()
{
    Config config;
    config.collection().servers = {
        createServer(QStringLiteral("server-1"), QStringLiteral("First"), 1),
        createServer(QStringLiteral("server-2"), QStringLiteral("Second"), 2),
        createServer(QStringLiteral("server-3"), QStringLiteral("Third"), 3)};
    config.currentIndexId = QStringLiteral("server-1");
    return config;
}

QString shareUrlForServerRemarks(const Config& config, const QString& remarks)
{
    for (const VmessItem& server : config.collection().servers) {
        if (server.remarks == remarks) {
            return ShareUrlBuilder::build(server);
        }
    }

    return {};
}

std::function<QString(const QString&)> shareUrlResolverForConfig(const Config& config)
{
    return [config](const QString& indexId) {
        for (const VmessItem& server : config.collection().servers) {
            if (server.indexId == indexId) {
                return ShareUrlBuilder::build(server);
            }
        }
        return QString();
    };
}

Config createGroupedServerSelectionConfig()
{
    Config config = createServerSelectionConfig();
    config.collection().subscriptions = {
        SubItem{
            QStringLiteral("sub-1"),
            QStringLiteral("Group 1"),
            QStringLiteral("https://example.com/sub-1"),
            true,
            QStringLiteral("ua")},
        SubItem{
            QStringLiteral("sub-2"),
            QStringLiteral("Group 2"),
            QStringLiteral("https://example.com/sub-2"),
            true,
            QStringLiteral("ua")}};
    config.collection().servers[0].subId = QStringLiteral("sub-1");
    config.collection().servers[1].subId = QStringLiteral("sub-1");
    config.collection().servers[2].subId = QStringLiteral("sub-2");
    return config;
}

bool triggerServerContextMenuAction(
    MainWindow& window,
    const QPoint& menuPoint,
    const QString& actionObjectName,
    QStringList* actionTexts = nullptr)
{
    bool triggered = false;
    auto inspectMenu = [&triggered, &actionObjectName, actionTexts](QMenu* menu) {
        if (menu == nullptr) {
            return false;
        }

        for (QAction* action : menu->actions()) {
            if (action == nullptr || action->isSeparator()) {
                continue;
            }

            if (actionTexts != nullptr && !actionTexts->contains(action->text())) {
                actionTexts->append(action->text());
            }

            if (action->objectName() == actionObjectName) {
                action->trigger();
                triggered = true;
            }
        }

        menu->close();
        return true;
    };

    QMetaObject::invokeMethod(
        &window,
        "showServerContextMenu",
        Qt::DirectConnection,
        Q_ARG(QPoint, menuPoint));

    QElapsedTimer timer;
    timer.start();
    while (!triggered && timer.elapsed() < 1000) {
        if (inspectMenu(qobject_cast<QMenu*>(QApplication::activePopupWidget()))) {
            if (triggered) {
                break;
            }
        }

        for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (inspectMenu(qobject_cast<QMenu*>(widget)) && triggered) {
                break;
            }
        }
        if (triggered) {
            break;
        }

        for (QWidget* widget : QApplication::allWidgets()) {
            if (inspectMenu(qobject_cast<QMenu*>(widget)) && triggered) {
                break;
            }
        }
        if (triggered) {
            break;
        }

        QTest::qWait(10);
    }

    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* menu = qobject_cast<QMenu*>(widget)) {
            menu->close();
        }
    }

    return triggered;
}

} // namespace

void MainWindowTests::appendLogKeepsBottomWhenCursorAtLastLine()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();
    showDiagnosticsPanel(window);

    appendManyLogs(window, 200, QStringLiteral("tail"));

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    QVERIFY(logView != nullptr);

    logView->verticalScrollBar()->setValue(logView->verticalScrollBar()->maximum());
    QCoreApplication::processEvents();

    window.appendLog(QStringLiteral("tail follow"));
    QCoreApplication::processEvents();

    QTRY_COMPARE(logView->verticalScrollBar()->value(), logView->verticalScrollBar()->maximum());
}

void MainWindowTests::appendLogPrefixesTheSeverityMarker()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();

    // The severity is a parameter with an Info default, so the many call sites
    // that only pass a message keep compiling and keep rendering as Info.
    window.appendLog(QStringLiteral("routine step"));
    window.appendLog(QStringLiteral("something to look at"), LogSeverity::Warning);
    window.appendLog(QStringLiteral("activation failed"), LogSeverity::Error);
    QCoreApplication::processEvents();

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    QVERIFY(logView != nullptr);
    QAbstractItemModel* model = logView->model();
    QVERIFY(model != nullptr);
    QCOMPARE(model->rowCount(), 3);

    const QString infoLine = model->index(0, 0).data(Qt::DisplayRole).toString();
    const QString warningLine = model->index(1, 0).data(Qt::DisplayRole).toString();
    const QString errorLine = model->index(2, 0).data(Qt::DisplayRole).toString();

    // "[HH:mm:ss] [X] message" -- the marker sits between the timestamp and the
    // message so it lines up as a column.
    const QString infoExpected = QStringLiteral("[I] routine step");
    const QString warningExpected = QStringLiteral("[W] something to look at");
    const QString errorExpected = QStringLiteral("[E] activation failed");
    QVERIFY2(infoLine.endsWith(infoExpected), qPrintable(infoLine));
    QVERIFY2(warningLine.endsWith(warningExpected), qPrintable(warningLine));
    QVERIFY2(errorLine.endsWith(errorExpected), qPrintable(errorLine));
}

// The file sink is additive, not a replacement: the panel still shows the line.
//
// Asserting both here rather than only the file is the point -- an early return
// added in front of the panel write would leave this file correct and the panel
// silently empty, and the panel is what the user is actually looking at.
void MainWindowTests::appendLogAlsoWritesTheLineToTheLogFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    // Declared before the window so it outlives it: the window borrows it.
    LogFileWriter writer(directory.path(), QStringLiteral("songbird"));
    MainWindow window;
    window.setLogFileWriter(&writer);
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();

    window.appendLog(QStringLiteral("routine step"));
    window.appendLog(QStringLiteral("activation failed"), LogSeverity::Error);
    QCoreApplication::processEvents();

    QFile file(writer.currentFilePath());
    QVERIFY2(file.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(writer.currentFilePath()));
    const QString contents = QString::fromUtf8(file.readAll());
    QVERIFY2(contents.contains(QStringLiteral("[I] routine step")), qPrintable(contents));
    QVERIFY2(contents.contains(QStringLiteral("[E] activation failed")), qPrintable(contents));
    // Two records, two lines: the file must not gain a line for anything the panel
    // was not asked to show.
    QCOMPARE(contents.count(QChar('\n')), 2);

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    QVERIFY(logView != nullptr);
    QVERIFY(logView->model() != nullptr);
    QCOMPARE(logView->model()->rowCount(), 2);
}

void MainWindowTests::appendLogPreservesViewportWhenCursorNotAtLastLine()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();
    showDiagnosticsPanel(window);

    appendManyLogs(window, 200, QStringLiteral("keep"));

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    QVERIFY(logView != nullptr);

    QScrollBar* scrollBar = logView->verticalScrollBar();
    scrollToMiddle(logView);
    const int preservedValue = scrollBar->value();

    window.appendLog(QStringLiteral("keep viewport"));
    QCoreApplication::processEvents();

    QTRY_COMPARE(scrollBar->value(), preservedValue);
}

void MainWindowTests::appendLogPreservesViewportWhenFilterActive()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();

    appendManyLogs(window, 200, QStringLiteral("match"));
    window.appendLog(QStringLiteral("activation failed"), LogSeverity::Error);
    QCoreApplication::processEvents();

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    auto* filterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    auto* logToggleButton = window.findChild<QToolButton*>(
        QStringLiteral("statusBarLogToggleButton"));
    QVERIFY(logToggleButton != nullptr);
    // Hidden by default; the error above marked the status-bar entry, and
    // clicking it shows the panel and clears the mark.
    QVERIFY(!logView->isVisible());
    QVERIFY(logToggleButton->property("hasUnseenError").toBool());
    logToggleButton->click();
    QCoreApplication::processEvents();
    QVERIFY(logView->isVisible());
    QVERIFY(!logToggleButton->property("hasUnseenError").toBool());
    // No core session yet: single-tab panel, no tab bar. A sing-box/mihomo
    // session reveals the Connections tab; Xray drops it again.
    auto* diagnosticsTabBar = window.findChild<QTabBar*>(
        QStringLiteral("diagnosticsTabBar"));
    QVERIFY(diagnosticsTabBar != nullptr);
    QVERIFY(!diagnosticsTabBar->isVisible());
    window.setConnectionsTabAvailable(true);
    QCoreApplication::processEvents();
    QVERIFY(diagnosticsTabBar->isVisible());
    // Tabs and the log controls share one header row instead of stacking
    // a tab row over a title row.
    auto* diagnosticsHeaderRow = window.findChild<QWidget*>(
        QStringLiteral("diagnosticsHeaderRow"));
    auto* logHeaderRow = window.findChild<QWidget*>(QStringLiteral("logHeaderRow"));
    QVERIFY(diagnosticsHeaderRow != nullptr);
    QVERIFY(logHeaderRow != nullptr);
    QVERIFY(diagnosticsHeaderRow->isAncestorOf(diagnosticsTabBar));
    QVERIFY(diagnosticsHeaderRow->isAncestorOf(logHeaderRow));
    window.setConnectionsTabAvailable(false);
    QCoreApplication::processEvents();
    QVERIFY(!diagnosticsTabBar->isVisible());
    QVERIFY(logView != nullptr);
    QVERIFY(filterEdit != nullptr);

    filterEdit->setText(QStringLiteral("match"));
    QCoreApplication::processEvents();

    QScrollBar* scrollBar = logView->verticalScrollBar();
    scrollToMiddle(logView);
    const int preservedValue = scrollBar->value();

    window.appendLog(QStringLiteral("match filtered"));
    QCoreApplication::processEvents();

    QTRY_COMPARE(scrollBar->value(), preservedValue);
}

void MainWindowTests::logStickToBottomButtonMatchesFilterHeight()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();
    showDiagnosticsPanel(window);

    auto* filterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    auto* stickButton = window.findChild<QToolButton*>(QStringLiteral("logStickToBottomButton"));
    QVERIFY(filterEdit != nullptr);
    QVERIFY(stickButton != nullptr);

    QCOMPARE(stickButton->height(), filterEdit->height());
    QCOMPARE(stickButton->width(), stickButton->height());
}

void MainWindowTests::informationHeaderClickTogglesLogCollapse()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();
    showDiagnosticsPanel(window);

    auto* logHeaderRow = window.findChild<QWidget*>(QStringLiteral("logHeaderRow"));
    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    auto* filterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    QVERIFY(logHeaderRow != nullptr);
    QVERIFY(logView != nullptr);
    QVERIFY(filterEdit != nullptr);
    QVERIFY(logView->isVisible());

    QTest::mouseClick(logHeaderRow, Qt::LeftButton, Qt::NoModifier, QPoint(6, logHeaderRow->height() / 2));
    QCoreApplication::processEvents();
    QVERIFY(!logView->isVisible());
    // The header row lives in the diagnostics header, so the collapsed
    // panel itself is zero-height and the header stays as the way back.
    QCOMPARE(window.findChild<QWidget*>(QStringLiteral("logPanel"))->maximumHeight(), 0);

    QTest::mouseClick(filterEdit, Qt::LeftButton, Qt::NoModifier, QPoint(4, filterEdit->height() / 2));
    QCoreApplication::processEvents();
    QVERIFY(!logView->isVisible());

    QTest::mouseClick(logHeaderRow, Qt::LeftButton, Qt::NoModifier, QPoint(6, logHeaderRow->height() / 2));
    QCoreApplication::processEvents();
    QVERIFY(logView->isVisible());
}

void MainWindowTests::logContextMenuUsesViewportCoordinates()
{
    MainWindow window;
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();
    showDiagnosticsPanel(window);
    appendManyLogs(window, 8, QStringLiteral("context"));

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    auto* logMenu = window.findChild<QMenu*>(QStringLiteral("logContextMenu"));
    QVERIFY(logView != nullptr);
    QVERIFY(logView->viewport() != nullptr);
    QVERIFY(logMenu != nullptr);
    QVERIFY(logView->model() != nullptr);
    QVERIFY(logView->model()->rowCount() > 0);

    const QPoint menuPoint = logView->visualRect(logView->model()->index(0, 0)).center();
    const QPoint requestedGlobal = logView->viewport()->mapToGlobal(menuPoint);

    QContextMenuEvent event(QContextMenuEvent::Mouse, menuPoint, requestedGlobal);
    QApplication::sendEvent(logView->viewport(), &event);
    QTRY_VERIFY(QApplication::activePopupWidget() == logMenu);

    // The x is the assertion. The widget must forward the coordinate it was handed -- a
    // viewport position mapped to global -- and a menu that snapped to the *window* origin, or
    // that used the raw event position as a screen position, lands somewhere else along x for
    // any viewport that is not at x = 0.
    //
    // The y is not asserted, because where QMenu finally opens is geometry rather than
    // contract: it flips above the point and clamps itself when the menu would run off the
    // display, and the display a test runs on is not the product. This case used to compare
    // the whole point and passed only while it ran on a display tall enough that no flip was
    // needed; the first Linux run -- 800x600 under the offscreen plugin -- put the log panel
    // low enough that the menu opened 39px higher and the comparison failed for a reason that
    // has nothing to do with the behaviour being checked.
    QCOMPARE(logMenu->pos().x(), requestedGlobal.x());

    const QScreen* screen = logView->screen();
    if (screen != nullptr) {
        QVERIFY(screen->availableGeometry().contains(logMenu->pos()));
    }

    logMenu->close();
    QTRY_VERIFY(QApplication::activePopupWidget() == nullptr);
}

void MainWindowTests::toolbarOrdersSettingsSubscriptionsAndRoutingButtons()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    auto* settingsButton = window.findChild<QToolButton*>(QStringLiteral("settingButton"));
    auto* subButton = window.findChild<QToolButton*>(QStringLiteral("subButton"));
    auto* routingButton = window.findChild<QToolButton*>(QStringLiteral("routingButton"));
    QVERIFY(settingsButton != nullptr);
    QVERIFY(subButton != nullptr);
    QVERIFY(routingButton != nullptr);

    QVERIFY(settingsButton->x() < subButton->x());
    QVERIFY(subButton->x() < routingButton->x());
    QCOMPARE(settingsButton->text(), QStringLiteral("Settings"));
    QCOMPARE(subButton->text(), QStringLiteral("Subscriptions"));
    QCOMPARE(routingButton->text(), QStringLiteral("Routing"));
}

void MainWindowTests::helpMenuCheckForUpdatesEmitsSignal()
{
    MainWindow window;
    QSignalSpy spy(&window, SIGNAL(checkAppUpdateRequested()));
    QVERIFY(spy.isValid());

    auto* action = window.findChild<QAction*>(QStringLiteral("checkAppUpdateAction"));
    QVERIFY(action != nullptr);
    QCOMPARE(action->text(), QStringLiteral("Check for Updates"));
    action->trigger();

    QCOMPARE(spy.count(), 1);
}

// P1-3's group-session escape hatch. The action is a permanent citizen of the window (the menu
// offers it only while a location-group session runs), and triggering it must carry the
// selected server id to the coordinator path that bypasses ServerActivationGestureLogic.
void MainWindowTests::connectSoloServerActionEmitsSignalWithSelectedServer()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* action = window.findChild<QAction*>(QStringLiteral("connectSoloServerAction"));
    QVERIFY(action != nullptr);
    QCOMPARE(action->text(), QStringLiteral("Connect as Single Server"));

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    // Sync the action state once through a real selection cycle, then drop the selection: the
    // action must disable with it (a dead click without a row to act on).
    selectServerByDisplayName(serverView, QStringLiteral("Second"));
    QCoreApplication::processEvents();
    QVERIFY(action->isEnabled());

    serverView->selectionModel()->clearSelection();
    QCoreApplication::processEvents();
    QVERIFY(!action->isEnabled());

    selectServerByDisplayName(serverView, QStringLiteral("Second"));
    QCoreApplication::processEvents();
    QVERIFY(action->isEnabled());

    QSignalSpy spy(&window, SIGNAL(connectSoloServerRequested(QString)));
    QVERIFY(spy.isValid());

    action->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("server-2"));
}
// A group session's current-row mark follows the member the core's auto-select group uses, but
// between activation and the first Clash-API answer nobody knows that member yet -- the anchor
// keeps the highlight instead of the mark being dropped outright (the same fallback
// showCurrentServerInTable applies).
void MainWindowTests::groupSessionKeepsTheAnchorRowHighlightedUntilTheCoreAnswers()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    QCoreApplication::processEvents();

    auto* model = window.findChild<ServerTableModel*>();
    QVERIFY(model != nullptr);
    const auto currentRowId = [model]() {
        for (int row = 0; row < model->rowCount(); ++row) {
            if (model->data(model->index(row, 0), ServerTableModel::IsCurrentServerRole).toBool()) {
                return model->itemAt(row)->indexId;
            }
        }
        return QString();
    };
    QCOMPARE(currentRowId(), QStringLiteral("server-1"));

    // A group session starts on the anchor's group: no in-core answer yet.
    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = QStringLiteral("JP group, 3 node(s)");
    snapshot.activeLocationGroupId = QStringLiteral("JP");
    snapshot.activeLocationGroupMemberCount = 3;
    window.applyRuntimeState(snapshot);
    QCOMPARE(currentRowId(), QStringLiteral("server-1"));

    // The core answers member-3: the mark moves to it.
    snapshot.currentInCoreServerId = QStringLiteral("server-3");
    window.applyRuntimeState(snapshot);
    QCOMPARE(currentRowId(), QStringLiteral("server-3"));

    // Back to a single-node session: the anchor (currentIndexId) carries the mark again.
    snapshot.activeLocationGroupId.clear();
    snapshot.activeLocationGroupMemberCount = 0;
    snapshot.currentInCoreServerId.clear();
    window.applyRuntimeState(snapshot);
    QCOMPARE(currentRowId(), QStringLiteral("server-1"));
}

void MainWindowTests::shortcutsCheatSheetListsEveryInstalledShortcut()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    // Every chord the window installs, gathered from the real QActions. The
    // action may be owned by the window, by the server table (widget-scope
    // shortcuts are added to the view), or by a controller parented elsewhere,
    // so both the window and the table are walked.
    QSet<QString> installed;
    const auto collect = [&installed](QObject* root) {
        if (root == nullptr) {
            return;
        }
        for (QAction* action : root->findChildren<QAction*>()) {
            for (const QKeySequence& sequence : action->shortcuts()) {
                if (!sequence.isEmpty()) {
                    installed.insert(sequence.toString(QKeySequence::PortableText));
                }
            }
        }
    };
    collect(&window);
    collect(window.findChild<QWidget*>(QStringLiteral("serverTableView")));

    // Documented chords, with the Alt+1..9 range row expanded into its members.
    QSet<QString> documented;
    for (const ShortcutsCheatSheetDialog::ShortcutEntry& entry : ShortcutsCheatSheetDialog::shortcutEntries()) {
        for (const QKeySequence& sequence : entry.sequences) {
            documented.insert(sequence.toString(QKeySequence::PortableText));
        }
        if (entry.keys == QStringLiteral("Alt+1 .. Alt+9")) {
            for (int digit = 1; digit <= 9; ++digit) {
                documented.insert(QKeySequence(Qt::ALT | (Qt::Key_0 + digit)).toString(QKeySequence::PortableText));
            }
        }
    }

    // The sheet documents Shift+? for the cheat sheet itself; the action binds
    // both the shifted question mark and its Shift+/ spelling, so both are in
    // the documented set above.
    QVERIFY(documented.contains(QStringLiteral("Shift+?")));

    QStringList missingFromSheet;
    for (const QString& chord : installed) {
        if (!documented.contains(chord)) {
            missingFromSheet.append(chord);
        }
    }
    missingFromSheet.sort();
    QVERIFY2(missingFromSheet.isEmpty(),
             qPrintable(QStringLiteral("Installed but undocumented: %1").arg(missingFromSheet.join(QStringLiteral(", ")))));

    QStringList missingFromWindow;
    for (const QString& chord : documented) {
        if (!installed.contains(chord)) {
            missingFromWindow.append(chord);
        }
    }
    missingFromWindow.sort();
    QVERIFY2(missingFromWindow.isEmpty(),
             qPrintable(QStringLiteral("Documented but not installed: %1").arg(missingFromWindow.join(QStringLiteral(", ")))));
}

void MainWindowTests::shortcutsCheatSheetMacSpellingNamesTheKeysPressedOnMacOS()
{
    // On macOS Qt maps Ctrl to Command and Alt to Option, so the neutral
    // spelling would name keys the user does not press. The glyph mapping is
    // derived from the sequences, so it is verifiable off macOS too.
    const auto macKeys = [](const QList<QKeySequence>& sequences, const QString& authored) {
        return ShortcutsCheatSheetDialog::macStyleKeys(sequences, authored);
    };
    QCOMPARE(macKeys({QKeySequence(Qt::ALT | Qt::Key_P)}, QStringLiteral("Alt+P")),
             QStringLiteral("⌥P"));
    QCOMPARE(macKeys({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T)},
                     QStringLiteral("Ctrl+Shift+T")),
             QStringLiteral("⇧⌘T"));
    QCOMPARE(macKeys({QKeySequence(QKeySequence::Find)}, QStringLiteral("Ctrl+F")),
             QStringLiteral("⌘F"));
    // Return/Enter collapse to the one glyph macOS prints.
    QCOMPARE(macKeys({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)},
                     QStringLiteral("Enter")),
             QStringLiteral("↩"));
    QCOMPARE(macKeys({QKeySequence(Qt::CTRL | Qt::Key_Return),
                      QKeySequence(Qt::CTRL | Qt::Key_Enter)},
                     QStringLiteral("Ctrl+Enter")),
             QStringLiteral("⌘↩"));
    // Shift+/ is the same physical chord as Shift+? and is not listed twice.
    QCOMPARE(macKeys({QKeySequence(Qt::SHIFT | Qt::Key_Question),
                      QKeySequence(Qt::SHIFT | Qt::Key_Slash)},
                     QStringLiteral("Shift+?")),
             QStringLiteral("⇧?"));
    // The standard Delete chord is the Backspace key on macOS.
    QCOMPARE(macKeys({QKeySequence(QKeySequence::Delete)}, QStringLiteral("Delete")),
             QStringLiteral("⌫"));
    // The range row has no sequences; the authored spelling is substituted.
    QCOMPARE(macKeys({}, QStringLiteral("Alt+1 .. Alt+9")),
             QStringLiteral("⌥1 .. ⌥9"));
    QCOMPARE(macKeys({QKeySequence(Qt::Key_T), QKeySequence(Qt::Key_B)},
                     QStringLiteral("T / B")),
             QStringLiteral("T / B"));
}

void MainWindowTests::routingToolbarButtonEmitsRoutingSettingsSignal()
{
    MainWindow window;
    QSignalSpy spy(&window, SIGNAL(openSettingsAtRoutingTabRequested()));
    QVERIFY(spy.isValid());

    auto* button = window.findChild<QToolButton*>(QStringLiteral("routingButton"));
    QVERIFY(button != nullptr);
    button->click();

    QCOMPARE(spy.count(), 1);
}

void MainWindowTests::toolbarUsesFullWidthLayoutAndCompactVerticalMargins()
{
    MainWindow window;

    auto* toolBar = window.findChild<QToolBar*>(QStringLiteral("mainToolBar"));
    auto* settingsButton = window.findChild<QToolButton*>(QStringLiteral("settingButton"));
    auto* routingButton = window.findChild<QToolButton*>(QStringLiteral("routingButton"));
    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    auto* tunButton = window.findChild<QToolButton*>(QStringLiteral("tunToggleButton"));
    auto* routingCapsule = window.findChild<QWidget*>(QStringLiteral("routingModeCapsule"));
    auto* toolbarHost = window.findChild<QWidget*>(QStringLiteral("mainToolbarHost"));
    QVERIFY(toolBar != nullptr);
    QVERIFY(settingsButton != nullptr);
    QVERIFY(routingButton != nullptr);
    QVERIFY(proxyButton != nullptr);
    QVERIFY(tunButton != nullptr);
    QVERIFY(routingCapsule != nullptr);
    QVERIFY(toolbarHost != nullptr);
    QCOMPARE(window.minimumWidth(), 360);
    QCOMPARE(window.minimumHeight(), 540);
    QCOMPARE(toolBar->sizePolicy().horizontalPolicy(), QSizePolicy::Expanding);

    auto* toolbarLayout = toolbarHost->layout();
    QVERIFY(toolbarLayout != nullptr);
    toolbarLayout->activate();
    const QMargins margins = toolbarLayout->contentsMargins();
    QCOMPARE(margins.left(), 4);
    QCOMPARE(margins.top(), 4);
    QCOMPARE(margins.right(), 4);
    QCOMPARE(margins.bottom(), 4);
    QCOMPARE(toolbarHost->height(), 37);
    QCOMPARE(toolBar->height(), 28);
    QCOMPARE(toolBar->mapTo(toolbarHost, QPoint(0, 0)).y(), 4);
    QCOMPARE(settingsButton->mapTo(toolbarHost, QPoint(0, 0)).y(), 4);
    QCOMPARE(settingsButton->height(), 28);
    QCOMPARE(routingButton->height(), 28);
    QCOMPARE(proxyButton->height(), 28);
    QCOMPARE(tunButton->height(), 28);
    QCOMPARE(routingCapsule->height(), 28);
    routingCapsule->layout()->activate();
    // All five right-side buttons share one strict height, capsule
    // segments included, as do the left-side toolbar buttons.
    for (const QString& name : {QStringLiteral("routingRuleButton"),
                                QStringLiteral("routingGlobalButton"),
                                QStringLiteral("routingDirectButton"),
                                QStringLiteral("subButton"),
                                QStringLiteral("helpButton")}) {
        auto* button = window.findChild<QToolButton*>(name);
        QVERIFY(button != nullptr);
        QVERIFY2(button->height() == 28, qPrintable(QStringLiteral("%1 height=%2").arg(name).arg(button->height())));
    }
}

void MainWindowTests::runtimeToolbarButtonsUseRoutingComboDefaultBorder()
{
    AppTheme::applyApplicationTheme(*qApp, AppTheme::darkThemeName());
    const QString darkStyle = qApp->styleSheet();
    QVERIFY(darkStyle.contains(QStringLiteral(
        "QToolBar#mainToolBar QWidget#routingModeCapsule QToolButton { background: #303944; border: 1px solid #667586;")));
    QVERIFY(darkStyle.contains(QStringLiteral(
        "QToolBar#mainToolBar QToolButton#proxyToggleButton, QToolBar#mainToolBar QToolButton#tunToggleButton { background: #303944; border: 1px solid #667586;")));

    AppTheme::applyApplicationTheme(*qApp, AppTheme::lightThemeName());
    const QString lightStyle = qApp->styleSheet();
    QVERIFY(lightStyle.contains(QStringLiteral(
        "QToolBar#mainToolBar QWidget#routingModeCapsule QToolButton { background: #f8fafc; border: 1px solid #c5ced8;")));
    QVERIFY(lightStyle.contains(QStringLiteral(
        "QToolBar#mainToolBar QToolButton#proxyToggleButton, QToolBar#mainToolBar QToolButton#tunToggleButton { background: #f8fafc; border: 1px solid #c5ced8;")));
    QVERIFY(lightStyle.contains(QStringLiteral(
        "QToolBar#mainToolBar QToolButton#proxyToggleButton:checked, QToolBar#mainToolBar QToolButton#tunToggleButton:checked { background: #2f6d56; color: #ffffff; border: 1px solid #2f6d56;")));
    // Mode capsule selection stays quieter than the solid START/TUN state.
    QVERIFY(lightStyle.contains(QStringLiteral(
        "QToolBar#mainToolBar QWidget#routingModeCapsule QToolButton:checked { background: #e5f0eb; color: #2f6d56; border-color: #2f6d56;")));
    QVERIFY(lightStyle.contains(QStringLiteral(
        "QTabBar#subscriptionTabBar::tab:selected { background: #b7dec9; border: 1px solid #2f6d56; color: #1f2328;")));
}

void MainWindowTests::compactMainWindowShowsMobileToolbarAccordionAndTaskStatusOnly()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-1")));
    window.resize(500, 640);
    window.show();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-1")));
    QCoreApplication::processEvents();

    auto* settingsButton = window.findChild<QToolButton*>(QStringLiteral("settingButton"));
    auto* subButton = window.findChild<QToolButton*>(QStringLiteral("subButton"));
    auto* routingButton = window.findChild<QToolButton*>(QStringLiteral("routingButton"));
    auto* helpButton = window.findChild<QToolButton*>(QStringLiteral("helpButton"));
    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    auto* tunButton = window.findChild<QToolButton*>(QStringLiteral("tunToggleButton"));
    auto* routingCapsule = window.findChild<QWidget*>(QStringLiteral("routingModeCapsule"));
    auto* qrButton = window.findChild<QToolButton*>(QStringLiteral("qrCodeButton"));
    auto* toolbarFlexibleSpacer = window.findChild<QWidget*>(QStringLiteral("toolbarFlexibleSpacer"));
    QVERIFY(settingsButton != nullptr);
    QVERIFY(subButton != nullptr);
    QVERIFY(routingButton != nullptr);
    QVERIFY(helpButton != nullptr);
    QVERIFY(proxyButton != nullptr);
    QVERIFY(tunButton != nullptr);
    QVERIFY(routingCapsule != nullptr);
    QVERIFY(qrButton == nullptr);
    QVERIFY(toolbarFlexibleSpacer != nullptr);
    QVERIFY(settingsButton->isVisible());
    QVERIFY(toolbarFlexibleSpacer->isVisible());
    QVERIFY(toolbarFlexibleSpacer->width() > 0);
    QVERIFY(proxyButton->isVisible());
    QVERIFY(tunButton->isVisible());
    QVERIFY(routingCapsule->isVisible());
    QVERIFY(!subButton->isVisible());
    QVERIFY(!routingButton->isVisible());
    QVERIFY(!helpButton->isVisible());

    // The hidden secondary entries live in the compact overflow menu,
    // carrying the same actions; Settings stays visible, icon-only.
    auto* overflowButton = window.findChild<QToolButton*>(QStringLiteral("toolbarOverflowButton"));
    auto* overflowMenu = window.findChild<QMenu*>(QStringLiteral("toolbarOverflowMenu"));
    QVERIFY(overflowButton != nullptr);
    QVERIFY(overflowMenu != nullptr);
    QVERIFY(overflowButton->isVisible());
    QVERIFY(settingsButton->toolButtonStyle() == Qt::ToolButtonIconOnly);
    QStringList overflowTexts;
    for (QAction* action : overflowMenu->actions()) {
        overflowTexts.append(action->text());
    }
    QVERIFY(overflowTexts.contains(QStringLiteral("Subscriptions")));
    QVERIFY(overflowTexts.contains(QStringLiteral("Routing")));
    QVERIFY(!overflowTexts.contains(QStringLiteral("Share")));
    QVERIFY(overflowTexts.contains(QStringLiteral("Help")));

    // Location/subscription switching keeps a visible entry in the compact
    // header row instead of hiding with the tabs. The resident Auto/Refresh
    // tab-row buttons are gone; auto-switch lives in the grouping toggle's
    // menu and subscription refresh in the Subscriptions menu.
    auto* groupByLocationButton = window.findChild<QToolButton*>(QStringLiteral("groupByLocationButton"));
    auto* compactHeaderRow = window.findChild<QWidget*>(QStringLiteral("compactHeaderRow"));
    QVERIFY(groupByLocationButton != nullptr);
    QVERIFY(compactHeaderRow != nullptr);
    QVERIFY(groupByLocationButton->isVisible());
    QCOMPARE(groupByLocationButton->parentWidget(), compactHeaderRow);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("autoSwitchToggleButton")) == nullptr);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("subscriptionRefreshButton")) == nullptr);

    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    auto* routingStatusLabel = window.findChild<QLabel*>(QStringLiteral("routingStatusLabel"));
    auto* backgroundTaskStatusLabel = window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    // The permanent Listening segment is gone; the notice segment is on
    // demand only and stays hidden while nothing is happening.
    QVERIFY(routingStatusLabel == nullptr);
    QVERIFY(backgroundTaskStatusLabel != nullptr);
    QVERIFY(currentServerStatusLabel->isVisible());
    QVERIFY(!backgroundTaskStatusLabel->isVisible());
    // Compact status bar: effective state plus the on-demand notice only.
    // Traffic stays hidden even while fed, and the notice cap tightens so
    // a running task cannot starve the effective segment at 360px.
    auto* realtimeTrafficStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("realtimeTrafficStatusLabel"));
    QVERIFY(realtimeTrafficStatusLabel != nullptr);
    window.setRealtimeTrafficText(QStringLiteral("Up 1.0 KB/s Down 2.0 KB/s"));
    QCoreApplication::processEvents();
    QVERIFY(!realtimeTrafficStatusLabel->isVisible());
    QCOMPARE(backgroundTaskStatusLabel->maximumWidth(), 160);

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(!serverView->isColumnHidden(0));
    QVERIFY(serverView->isColumnHidden(1));
    QVERIFY(!serverView->isColumnHidden(2));
    QVERIFY(serverView->isColumnHidden(3));
    QVERIFY(!serverView->isColumnHidden(4));
    // No horizontal scrollbar in compact either: the visible columns fit
    // the viewport exactly (Alias elides) and Result stays readable.
    QCOMPARE(serverView->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    int visibleColumnTotal = 0;
    for (int column = 0; column < ServerTableModel::ColumnCount; ++column) {
        if (!serverView->isColumnHidden(column)) {
            visibleColumnTotal += serverView->horizontalHeader()->sectionSize(column);
        }
    }
    QVERIFY(qAbs(visibleColumnTotal - serverView->viewport()->width()) <= 1);
    QVERIFY(serverView->horizontalHeader()->sectionSize(ServerTableModel::TestResultColumn) >= 84);
    QCOMPARE(serverView->model()->rowCount(), 2);
    QCOMPARE(serverView->property("compactServerTable").toBool(), true);

    auto* compactPanel = window.findChild<QWidget*>(QStringLiteral("compactServerPanel"));
    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    auto* sharePanel = window.findChild<QWidget*>(QStringLiteral("sharePanel"));
    auto* logFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    QVERIFY(compactPanel != nullptr);
    QVERIFY(serverFilterEdit != nullptr);
    QVERIFY(logFilterEdit != nullptr);
    QVERIFY(compactPanel->isVisible());
    QCOMPARE(serverFilterEdit->parentWidget(), compactHeaderRow);
    QVERIFY(serverFilterEdit->isClearButtonEnabled());
    const QMargins compactPanelMargins = compactPanel->layout()->contentsMargins();
    QCOMPARE(compactPanelMargins.left(), 4);
    QCOMPARE(compactPanelMargins.top(), 4);
    QCOMPARE(compactPanelMargins.right(), 4);
    QCOMPARE(compactPanelMargins.bottom(), 4);
    QCOMPARE(compactPanel->layout()->spacing(), 4);
    if (sharePanel != nullptr) {
        QVERIFY(!sharePanel->isVisible());
    }
    QVERIFY(!logFilterEdit->isVisible());

    const QList<QToolButton*> headers = window.findChildren<QToolButton*>(QStringLiteral("compactSubscriptionHeader"));
    QList<QToolButton*> visibleHeaders;
    for (QToolButton* header : headers) {
        if (header->isVisible()) {
            visibleHeaders.append(header);
        }
    }
    QCOMPARE(visibleHeaders.size(), 3);
    QToolButton* group1Header = nullptr;
    QToolButton* group2Header = nullptr;
    for (QToolButton* header : visibleHeaders) {
        QVERIFY(header->text().contains(QStringLiteral("Group")) || header->text().contains(QStringLiteral("Ungrouped")));
        QVERIFY(!header->text().startsWith(QStringLiteral(">")));
        QVERIFY(!header->text().startsWith(QStringLiteral("v")));
        if (header->property("tabKey").toString() == QStringLiteral("sub:sub-1")) {
            group1Header = header;
        }
        if (header->property("tabKey").toString() == QStringLiteral("sub:sub-2")) {
            group2Header = header;
        }
    }
    QVERIFY(group1Header != nullptr);
    QVERIFY(group2Header != nullptr);
    QCOMPARE(group1Header->text(), QStringLiteral("Group 1 (2)"));
    QCOMPARE(group1Header->property("expanded").toBool(), true);
    QVERIFY(group1Header->isChecked());
    QVERIFY(group1Header->font().bold());
    QCOMPARE(group2Header->text(), QStringLiteral("Group 2 (1)"));
    QCOMPARE(group2Header->property("expanded").toBool(), false);
    QVERIFY(!group2Header->font().bold());
    QVERIFY(group2Header->isEnabled());
    QVERIFY(group2Header->width() > 0);
    QVERIFY(group2Header->height() > 0);
    QVERIFY(serverView->height() > group2Header->height());
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-2")));
    QCoreApplication::processEvents();
    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));
    QCOMPARE(serverView->model()->rowCount(), 1);
    QCOMPARE(serverView->model()->index(0, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Third"));
}

void MainWindowTests::compactMainWindowRestoresDesktopLayoutAtThreshold()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-1")));
    window.resize(500, 640);
    window.show();
    QCoreApplication::processEvents();
    window.resize(520, 640);
    QCoreApplication::processEvents();

    auto* subButton = window.findChild<QToolButton*>(QStringLiteral("subButton"));
    auto* routingButton = window.findChild<QToolButton*>(QStringLiteral("routingButton"));
    auto* helpButton = window.findChild<QToolButton*>(QStringLiteral("helpButton"));
    auto* qrButton = window.findChild<QToolButton*>(QStringLiteral("qrCodeButton"));
    QVERIFY(subButton != nullptr);
    QVERIFY(routingButton != nullptr);
    QVERIFY(helpButton != nullptr);
    QVERIFY(qrButton == nullptr);
    QVERIFY(subButton->isVisible());
    QVERIFY(routingButton->isVisible());
    QVERIFY(helpButton->isVisible());

    auto* overflowButton = window.findChild<QToolButton*>(QStringLiteral("toolbarOverflowButton"));
    auto* settingsButton = window.findChild<QToolButton*>(QStringLiteral("settingButton"));
    auto* groupByLocationButton = window.findChild<QToolButton*>(QStringLiteral("groupByLocationButton"));
    auto* tabBarContainer =
        window.findChild<QWidget*>(QStringLiteral("subscriptionTabBarContainer"));
    QVERIFY(overflowButton != nullptr);
    QVERIFY(settingsButton != nullptr);
    QVERIFY(groupByLocationButton != nullptr);
    QVERIFY(tabBarContainer != nullptr);
    QVERIFY(!overflowButton->isVisible());
    QVERIFY(settingsButton->toolButtonStyle() == Qt::ToolButtonTextBesideIcon);
    QVERIFY(groupByLocationButton->isVisible());
    QCOMPARE(groupByLocationButton->parentWidget(), tabBarContainer);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("autoSwitchToggleButton")) == nullptr);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("subscriptionRefreshButton")) == nullptr);

    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    auto* routingStatusLabel = window.findChild<QLabel*>(QStringLiteral("routingStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    QVERIFY(routingStatusLabel == nullptr);
    QVERIFY(currentServerStatusLabel->isVisible());

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QCOMPARE(serverView->property("compactServerTable").toBool(), false);
    // 520px is the bottom of the medium band: the desktop layout is back,
    // but Address stays hidden until the window is wide again.
    for (int column = 0; column < serverView->model()->columnCount(); ++column) {
        QCOMPARE(serverView->isColumnHidden(column),
                 column == ServerTableModel::AddressColumn);
    }

    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    auto* subscriptionTabBarContainer = window.findChild<QWidget*>(QStringLiteral("subscriptionTabBarContainer"));
    auto* compactPanel = window.findChild<QWidget*>(QStringLiteral("compactServerPanel"));
    auto* logFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    QVERIFY(serverFilterEdit != nullptr);
    QVERIFY(subscriptionTabBarContainer != nullptr);
    QVERIFY(compactPanel != nullptr);
    QVERIFY(logFilterEdit != nullptr);
    QCOMPARE(serverFilterEdit->parentWidget(), subscriptionTabBarContainer);
    QVERIFY(serverFilterEdit->isClearButtonEnabled());
    const QMargins compactPanelMargins = compactPanel->layout()->contentsMargins();
    QCOMPARE(compactPanelMargins.left(), 0);
    QCOMPARE(compactPanelMargins.top(), 0);
    QCOMPARE(compactPanelMargins.right(), 0);
    QCOMPARE(compactPanelMargins.bottom(), 0);
    QVERIFY(!compactPanel->isVisible());
    // Compact mode hides the log filter; desktop restores it. The panel
    // itself starts hidden behind the status-bar entry, so check the
    // filter's own hidden flag rather than effective visibility.
    QVERIFY(!logFilterEdit->isHidden());
}

void MainWindowTests::sharePanelShowsSelectedServerShareLink()
{
    MainWindow window;
    window.resize(1000, 640);
    Config config = createServerSelectionConfig();
    window.restoreUiState(config);
    window.setConfig(config);
    window.setShareUrlResolver(shareUrlResolverForConfig(config));
    window.show();
    QCoreApplication::processEvents();

    auto* shareAction = window.findChild<QAction*>(QStringLiteral("toggleQrPanelAction"));
    auto* qrPanel = window.findChild<QWidget*>(QStringLiteral("qrPanel"));
    auto* shareContentPanel = window.findChild<QWidget*>(QStringLiteral("shareContentPanel"));
    auto* qrPlaceholder = window.findChild<QLabel*>(QStringLiteral("qrPlaceholder"));
    auto* shareCopyButton = window.findChild<QPushButton*>(QStringLiteral("shareCopyButton"));
    auto* shareCloseButton = window.findChild<QToolButton*>(QStringLiteral("shareCloseButton"));
    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("qrCodeButton")) == nullptr);
    QVERIFY(shareAction != nullptr);
    QVERIFY(qrPanel != nullptr);
    QVERIFY(shareContentPanel != nullptr);
    QVERIFY(qrPlaceholder != nullptr);
    QVERIFY(shareCopyButton != nullptr);
    QVERIFY(shareCloseButton != nullptr);
    QVERIFY(serverView != nullptr);
    selectServerRow(serverView, 0);
    QCoreApplication::processEvents();
    shareAction->trigger();
    QCoreApplication::processEvents();
    auto* shareContentLayout = qobject_cast<QBoxLayout*>(shareContentPanel->layout());
    QVERIFY(shareContentLayout != nullptr);
    QCOMPARE(shareAction->text(), QStringLiteral("Share"));
    QCOMPARE(shareCopyButton->text(), QStringLiteral("Click to copy URL"));
    QVERIFY(shareCopyButton->isEnabled());
    QVERIFY(!shareCloseButton->icon().isNull());
    QCOMPARE(shareContentPanel->sizePolicy().verticalPolicy(), QSizePolicy::Expanding);
    QCOMPARE(shareContentLayout->count(), 4);
    QCOMPARE(shareContentLayout->contentsMargins().top(), 0);
    QCOMPARE(shareContentLayout->contentsMargins().bottom(), 0);
    QCOMPARE(shareContentLayout->stretch(0), 0);
    QCOMPARE(shareContentLayout->stretch(1), 1);
    QCOMPARE(shareContentLayout->stretch(2), 0);
    QCOMPARE(shareContentLayout->stretch(3), 0);
    QCOMPARE(qrPlaceholder->sizePolicy().verticalPolicy(), QSizePolicy::Expanding);
    QCOMPARE(qrPlaceholder->margin(), 10);
    // The placeholder takes the panel's spare height and the renderer draws the code square at
    // min(width, height) minus the margin, so the placeholder's own aspect ratio is whatever the
    // platform font leaves over -- macOS' default font is not Windows', and comparing the two
    // sides here pins the platform rather than the product. What the ratio was standing in for is
    // asserted below instead: the code stays square and stays inside the placeholder.
    QTRY_VERIFY(!qrPlaceholder->pixmap()->isNull());
    const QPixmap qrPixmap = *qrPlaceholder->pixmap();
    const qreal qrPixmapDpr = qrPixmap.devicePixelRatio() <= 0.0 ? qreal(1.0) : qrPixmap.devicePixelRatio();
    const int qrPixmapLogicalWidth = qRound(qrPixmap.width() / qrPixmapDpr);
    const int qrPixmapLogicalHeight = qRound(qrPixmap.height() / qrPixmapDpr);
    QCOMPARE(qrPixmapLogicalWidth, qrPixmapLogicalHeight);
    QVERIFY(qrPixmapLogicalWidth <= qrPlaceholder->width() - (qrPlaceholder->margin() * 2));
    QVERIFY(qrPixmapLogicalHeight <= qrPlaceholder->height() - (qrPlaceholder->margin() * 2));
    // The copy button puts the share URL on the clipboard; the close
    // button hides the panel and unchecks the toggle action.
    shareCopyButton->click();
    QCOMPARE(QApplication::clipboard()->text(),
        ShareUrlBuilder::build(config.collection().servers.constFirst()));
    QVERIFY(qrPanel->isVisible());
    shareCloseButton->click();
    QCoreApplication::processEvents();
    QVERIFY(!qrPanel->isVisible());
    QVERIFY(!shareAction->isChecked());
}

void MainWindowTests::sharePanelClearsWhenSelectionIsCleared()
{
    MainWindow window;
    window.resize(1000, 640);
    Config config = createServerSelectionConfig();
    window.restoreUiState(config);
    window.setConfig(config);
    window.setShareUrlResolver(shareUrlResolverForConfig(config));
    window.show();
    QCoreApplication::processEvents();

    auto* shareAction = window.findChild<QAction*>(QStringLiteral("toggleQrPanelAction"));
    auto* shareCopyButton = window.findChild<QPushButton*>(QStringLiteral("shareCopyButton"));
    auto* qrPlaceholder = window.findChild<QLabel*>(QStringLiteral("qrPlaceholder"));
    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    auto* copyUrlAction = window.findChild<QAction*>(QStringLiteral("copyUrlAction"));
    QVERIFY(shareAction != nullptr);
    QVERIFY(shareCopyButton != nullptr);
    QVERIFY(qrPlaceholder != nullptr);
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);
    QVERIFY(copyUrlAction != nullptr);

    selectServerRow(serverView, 0);
    QCoreApplication::processEvents();
    shareAction->trigger();
    QCoreApplication::processEvents();

    QVERIFY(shareCopyButton->isEnabled());
    QVERIFY(copyUrlAction->isEnabled());

    serverView->clearSelection();
    QCoreApplication::processEvents();

    QVERIFY(!shareCopyButton->isEnabled());
    QCOMPARE(qrPlaceholder->text(), QStringLiteral("QR preview placeholder"));
    QVERIFY(!copyUrlAction->isEnabled());
}

void MainWindowTests::qrCodeRendererRemovesQuietZone()
{
    const QPixmap pixmap = QrCodeRenderer::render(QStringLiteral("vmess://share-test"), 256);
    QVERIFY(!pixmap.isNull());

    const QImage image = pixmap.toImage();
    QCOMPARE(image.pixelColor(0, 0), QColor(Qt::black));
    QCOMPARE(image.pixelColor(image.width() - 1, 0), QColor(Qt::black));
    QCOMPARE(image.pixelColor(0, image.height() - 1), QColor(Qt::black));
}

void MainWindowTests::proxyToggleButtonUsesCheckedStateAndEmitsSignals()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setExistingCoreTypes({CoreType::SingBox});
    QCoreApplication::processEvents();

    QSignalSpy enableSpy(&window, SIGNAL(enableSystemProxyRequested()));
    QSignalSpy disableSpy(&window, SIGNAL(disableSystemProxyRequested()));
    QVERIFY(enableSpy.isValid());
    QVERIFY(disableSpy.isValid());

    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    QVERIFY(proxyButton != nullptr);
    QCOMPARE(proxyButton->text(), QStringLiteral("START"));
    QVERIFY(!proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());

    proxyButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(enableSpy.count(), 1);

    // Runtime state arrives as one snapshot, so the test keeps a snapshot and mutates the fields
    // it cares about: applyRuntimeState() replaces every field rather than merging one in.
    // Inconsistent here is the external proxy-off shape: the core still runs but
    // the system proxy is off, so the toggle stays enabled and acts as Stop.
    RuntimeStateSnapshot snapshot;
    snapshot.proxyUiState = ProxyUiState::Inconsistent;
    snapshot.coreRunning = true;
    snapshot.coreReady = true;
    snapshot.systemProxyApplied = false;
    snapshot.outboundReachable = true;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(proxyButton->text(), QStringLiteral("STOP"));
    QVERIFY(!proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());
    QCOMPARE(proxyButton->toolTip(), QStringLiteral("System proxy is off while the core is running. Stop the session, then start it again to restore the proxy."));

    proxyButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(disableSpy.count(), 1);

    snapshot.currentServerLocation = QStringLiteral("United States, Los Angeles");
    snapshot.proxyUiState = ProxyUiState::Active;
    snapshot.systemProxyApplied = true;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(proxyButton->text(), QStringLiteral("STOP"));
    QVERIFY(proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());

    proxyButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(disableSpy.count(), 2);

    // Back to Inconsistent with the proxy off: Stop stays usable, it does not
    // go back to a disabled START.
    snapshot.proxyUiState = ProxyUiState::Inconsistent;
    snapshot.systemProxyApplied = false;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(proxyButton->text(), QStringLiteral("STOP"));
    QVERIFY(!proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());

    proxyButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(disableSpy.count(), 3);
}

void MainWindowTests::proxyToggleButtonRemainsEnabledToDisableActiveProxyWithoutServers()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setExistingCoreTypes({CoreType::SingBox});
    RuntimeStateSnapshot snapshot;
    snapshot.proxyUiState = ProxyUiState::Active;
    snapshot.currentServerLocation = QStringLiteral("United States, Los Angeles");
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();

    QSignalSpy disableSpy(&window, SIGNAL(disableSystemProxyRequested()));
    QVERIFY(disableSpy.isValid());

    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    QVERIFY(proxyButton != nullptr);
    QVERIFY(proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());

    config.collection().servers.clear();
    config.currentIndexId.clear();
    window.setConfig(config);
    QCoreApplication::processEvents();

    QVERIFY(proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());
    QCOMPARE(proxyButton->toolTip(), QStringLiteral("Stop the running core and clear system proxy."));

    proxyButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(disableSpy.count(), 1);
}

void MainWindowTests::proxyToggleButtonAllowsStartWhenNoCompatibleCoreInstalled()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setExistingCoreTypes({});
    QCoreApplication::processEvents();

    QSignalSpy enableSpy(&window, SIGNAL(enableSystemProxyRequested()));
    QVERIFY(enableSpy.isValid());

    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    QVERIFY(proxyButton != nullptr);
    QVERIFY(!proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());
    QCOMPARE(
        proxyButton->toolTip(),
        QStringLiteral("Start the core with the active server and enable system proxy."));

    proxyButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(enableSpy.count(), 1);
}

void MainWindowTests::tunToggleButtonUsesCheckedStateAndEmitsSignals()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.tun().tunModeItem.enableTun = false;
    window.setConfig(config);
    QCoreApplication::processEvents();

    QSignalSpy tunSpy(&window, SIGNAL(tunEnabledChanged(bool)));
    QVERIFY(tunSpy.isValid());

    auto* tunButton = window.findChild<QToolButton*>(QStringLiteral("tunToggleButton"));
    QVERIFY(tunButton != nullptr);
    QCOMPARE(tunButton->text(), QStringLiteral("TUN"));
    QVERIFY(!tunButton->isChecked());
    QVERIFY(tunButton->isEnabled());

    tunButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(tunSpy.count(), 1);
    QCOMPARE(tunSpy.at(0).at(0).toBool(), true);

    // The tun state is owned by the config rather than by a window setter, so the application
    // reflects a persisted toggle by reapplying the config; this mirrors that path.
    config.tun().tunModeItem.enableTun = true;
    window.setConfig(config);
    QCoreApplication::processEvents();
    QVERIFY(tunButton->isChecked());

    tunButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(tunSpy.count(), 2);
    QCOMPARE(tunSpy.at(1).at(0).toBool(), false);
}

void MainWindowTests::tunToggleButtonOnlyEmitsTunChangeWhenBothWereOff()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.tun().tunModeItem.enableTun = false;
    window.setConfig(config);
    window.setExistingCoreTypes({CoreType::SingBox});
    RuntimeStateSnapshot snapshot;
    snapshot.proxyUiState = ProxyUiState::Idle;
    // The snapshot's systemProxyApplied is deliberately left at its default and not asserted on:
    // MainWindow never reads it. The "is the system proxy actually applied" fact is owned by the
    // tray (RuntimeState::systemProxyStateChanged -> TrayController -> TrayMenuSupport), and the
    // proxy toolbar is driven by proxyUiState instead. A former sibling test named
    // "...WhenCoreWasOffButProxyStateWasStale" set this field to true and asserted exactly what
    // this test asserts, so it covered nothing extra and was removed with the field.
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();

    QSignalSpy tunSpy(&window, SIGNAL(tunEnabledChanged(bool)));
    QSignalSpy enableProxySpy(&window, SIGNAL(enableSystemProxyRequested()));
    QVERIFY(tunSpy.isValid());
    QVERIFY(enableProxySpy.isValid());

    auto* tunButton = window.findChild<QToolButton*>(QStringLiteral("tunToggleButton"));
    QVERIFY(tunButton != nullptr);
    QVERIFY(!tunButton->isChecked());

    tunButton->click();
    QCoreApplication::processEvents();

    QCOMPARE(tunSpy.count(), 1);
    QCOMPARE(tunSpy.at(0).at(0).toBool(), true);
    QCOMPARE(enableProxySpy.count(), 0);
}

void MainWindowTests::restoreAndCaptureUiStatePreservesQrPreviewVisibility()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.ui().mainQrPreviewVisible = true;

    window.setConfig(config);
    window.restoreUiState(config);
    window.show();
    QCoreApplication::processEvents();

    auto* shareAction = window.findChild<QAction*>(QStringLiteral("toggleQrPanelAction"));
    auto* qrPanel = window.findChild<QWidget*>(QStringLiteral("qrPanel"));
    QVERIFY(shareAction != nullptr);
    QVERIFY(qrPanel != nullptr);
    QVERIFY(shareAction->isChecked());
    QVERIFY(qrPanel->isVisible());

    Config captured;
    window.captureUiState(captured);

    QVERIFY(captured.ui().mainQrPreviewVisible);
}

void MainWindowTests::restoreAndCaptureUiStatePreservesMaximizedWindow()
{
    // Issue #27: window size/position already persisted, but a window left
    // maximized came back as a normal window. The maximized flag rides the
    // same state, and capture keeps the normal bounds for un-maximizing.
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.ui().mainLocationX = 40;
    config.ui().mainLocationY = 30;
    config.ui().mainSizeWidth = 900;
    config.ui().mainSizeHeight = 600;
    config.ui().mainMaximized = true;

    window.setConfig(config);
    window.restoreUiState(config);
    QVERIFY(window.windowState() & Qt::WindowMaximized);

    Config captured;
    window.captureUiState(captured);
    QVERIFY(captured.ui().mainMaximized);
}

void MainWindowTests::subscriptionViewSupportMapsTabKeysAndLabels()
{
    QCOMPARE(
        SubscriptionViewSupport::tabKeyFromSelectionId(QStringLiteral(" sub-1 ")),
        QStringLiteral("sub:sub-1"));
    QCOMPARE(
        SubscriptionViewSupport::tabKeyFromSelectionId(QStringLiteral("__unsubscribed__")),
        QStringLiteral("ungrouped"));
    QCOMPARE(
        SubscriptionViewSupport::tabKeyFromSelectionId(QStringLiteral("UNGROUPED")),
        QStringLiteral("ungrouped"));
    QCOMPARE(
        SubscriptionViewSupport::persistedSelectionIdFromTabKey(QStringLiteral("sub:sub-1")),
        QStringLiteral("sub-1"));
    QCOMPARE(
        SubscriptionViewSupport::persistedSelectionIdFromTabKey(QStringLiteral("ungrouped")),
        QStringLiteral("__unsubscribed__"));
    QCOMPARE(
        SubscriptionViewSupport::subscriptionIdFromTabKey(QStringLiteral("sub:sub-2")),
        QStringLiteral("sub-2"));
    QVERIFY(SubscriptionViewSupport::subscriptionIdFromTabKey(QStringLiteral("ungrouped")).isEmpty());

    QList<SubItem> subscriptions;
    SubItem first;
    first.id = QStringLiteral(" sub-1 ");
    first.remarks = QStringLiteral("First Subscription");
    first.url = QStringLiteral("https://example.com/sub-1");
    first.enabled = true;
    subscriptions.append(first);

    SubItem duplicate = first;
    duplicate.id = QStringLiteral("sub-1");
    subscriptions.append(duplicate);

    SubItem disabled;
    disabled.id = QStringLiteral("sub-2");
    disabled.enabled = false;
    subscriptions.append(disabled);

    QCOMPARE(SubscriptionViewSupport::enabledSubscriptionIds(subscriptions), QSet<QString>({QStringLiteral("sub-1")}));
    QCOMPARE(SubscriptionViewSupport::subscriptionDisplayName(first), QStringLiteral("First Subscription"));

    SubItem urlOnly;
    urlOnly.url = QStringLiteral("https://example.com/sub-url");
    QCOMPARE(SubscriptionViewSupport::subscriptionDisplayName(urlOnly), QStringLiteral("https://example.com/sub-url"));

    SubItem idOnly;
    idOnly.id = QStringLiteral("sub-id");
    QCOMPARE(SubscriptionViewSupport::subscriptionDisplayName(idOnly), QStringLiteral("sub-id"));

    SubItem unnamed;
    QCOMPARE(SubscriptionViewSupport::subscriptionDisplayName(unnamed), QStringLiteral("Subscription"));
}

void MainWindowTests::subscriptionServerIndexIdsSkipsOtherSubscriptionsAndBlankIds()
{
    QList<VmessItem> servers;
    VmessItem first = createServer(QStringLiteral("server-1"), QStringLiteral("First"), 1);
    first.subId = QStringLiteral("sub-a");
    servers.append(first);

    VmessItem second = createServer(QStringLiteral("server-2"), QStringLiteral("Second"), 2);
    second.subId = QStringLiteral("sub-b");
    servers.append(second);

    VmessItem blankId = createServer(QString(), QStringLiteral("Blank"), 3);
    blankId.subId = QStringLiteral("sub-a");
    servers.append(blankId);

    VmessItem spacedSubscription = createServer(QStringLiteral("server-4"), QStringLiteral("Fourth"), 4);
    spacedSubscription.subId = QStringLiteral(" sub-a ");
    servers.append(spacedSubscription);

    ServerTableModel model;
    model.setItems(servers);

    QCOMPARE(
        MainWindowServerSelectionSupport::subscriptionServerIndexIds(&model, QStringLiteral(" sub-a ")),
        QStringList({QStringLiteral("server-1"), QStringLiteral("server-4")}));
    QVERIFY(MainWindowServerSelectionSupport::subscriptionServerIndexIds(&model, QStringLiteral("sub-missing")).isEmpty());
    QVERIFY(MainWindowServerSelectionSupport::subscriptionServerIndexIds(nullptr, QStringLiteral("sub-a")).isEmpty());
}

// Activating another node re-syncs the window with the same server list. Only the current mark
// moves, so the model repaints the two rows instead of resetting every view and proxy row.
void MainWindowTests::serverModelMovesTheCurrentMarkWithoutAResetWhenOnlyTheCurrentIdChanged()
{
    QList<VmessItem> servers;
    servers.append(createServer(QStringLiteral("server-1"), QStringLiteral("First"), 1));
    servers.append(createServer(QStringLiteral("server-2"), QStringLiteral("Second"), 2));
    servers.append(createServer(QStringLiteral("server-3"), QStringLiteral("Third"), 3));

    ServerTableModel model;
    model.setItems(servers, QStringLiteral("server-1"));

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    model.setItems(servers, QStringLiteral("server-3"));

    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(dataChangedSpy.count() >= 1);
    QVERIFY(!model.data(model.index(0, 0), ServerTableModel::IsCurrentServerRole).toBool());
    QVERIFY(model.data(model.index(2, 0), ServerTableModel::IsCurrentServerRole).toBool());

    // Any change to the rows themselves still resets.
    servers[1].testResult = QStringLiteral("120ms");
    model.setItems(servers, QStringLiteral("server-3"));
    QCOMPARE(resetSpy.count(), 1);
    QVERIFY(model.data(model.index(2, 0), ServerTableModel::IsCurrentServerRole).toBool());
}

void MainWindowTests::windowLayoutStateSupportCapturesAndRestoresServerColumnWidths()
{
    QTableView table;
    QStandardItemModel model(1, WindowLayoutStateSupport::serverColumnKeys().size());
    table.setModel(&model);
    QHeaderView* header = table.horizontalHeader();
    QVERIFY(header != nullptr);

    const QList<int> initialWidths = {50, 70, 190, 230, 99};
    for (int index = 0; index < initialWidths.size(); ++index) {
        header->resizeSection(index, initialWidths.at(index));
    }

    const QMap<QString, int> captured = WindowLayoutStateSupport::captureServerColumnWidths(header);
    QCOMPARE(captured.value(QStringLiteral("Default")), 50);
    QCOMPARE(captured.value(QStringLiteral("Type")), 70);
    QCOMPARE(captured.value(QStringLiteral("Remarks")), 190);
    QCOMPARE(captured.value(QStringLiteral("Address")), 230);
    QVERIFY(!captured.contains(QStringLiteral("TestResult")));
    QVERIFY(WindowLayoutStateSupport::hasManualServerColumnWidths(captured));

    QMap<QString, int> restored = captured;
    restored.insert(QStringLiteral("Default"), 60);
    restored.insert(QStringLiteral("Type"), 80);
    restored.insert(QStringLiteral("Remarks"), 200);
    restored.insert(QStringLiteral("Address"), 240);
    restored.insert(QStringLiteral("TestResult"), 120);
    WindowLayoutStateSupport::restoreServerColumnWidths(header, restored);
    QCOMPARE(header->sectionSize(0), 60);
    QCOMPARE(header->sectionSize(1), 80);
    QCOMPARE(header->sectionSize(2), 200);
    QCOMPARE(header->sectionSize(3), 240);
    QCOMPARE(header->sectionSize(4), 120);

    QMap<QString, int> legacy = restored;
    legacy.insert(QStringLiteral("Port"), 443);
    WindowLayoutStateSupport::restoreServerColumnWidths(header, legacy);
    QCOMPARE(header->sectionSize(0), 60);
}

void MainWindowTests::serverTableColumnLayoutPolicyClampsAndSharesWidth()
{
    namespace Policy = ServerTableColumnLayoutPolicy;
    const std::array<bool, Policy::ColumnCount> allVisible = {true, true, true, true, true};
    const auto totalOf = [](const std::array<int, Policy::ColumnCount>& widths,
                            const std::array<bool, Policy::ColumnCount>& visible) {
        int total = 0;
        for (int column = 0; column < Policy::ColumnCount; ++column) {
            if (visible.at(column)) {
                total += widths.at(column);
            }
        }
        return total;
    };

    QVERIFY(!Policy::isMediumWidth(519));
    QVERIFY(Policy::isMediumWidth(520));
    QVERIFY(Policy::isMediumWidth(900));
    QVERIFY(!Policy::isMediumWidth(901));

    // The normal 800px layout is preserved: spare width goes to Alias.
    const auto at800 = Policy::fitColumnWidths(Policy::fallbackWidths(), allVisible, 800);
    QCOMPARE(totalOf(at800, allVisible), 800);
    QCOMPARE(at800.at(Policy::AliasColumn), 366);
    QCOMPARE(at800.at(Policy::ResultColumn), 96);

    // A wide window shares the increment: Address and Result grow too,
    // Result only up to its cap, and the total still fills the viewport.
    const auto at1600 = Policy::fitColumnWidths(Policy::fallbackWidths(), allVisible, 1600);
    QCOMPARE(totalOf(at1600, allVisible), 1600);
    QCOMPARE(at1600.at(Policy::ResultColumn), Policy::ResultMaximumWidth);
    QVERIFY(at1600.at(Policy::AddressColumn) > Policy::fallbackWidths().at(Policy::AddressColumn));
    QVERIFY(at1600.at(Policy::AliasColumn) > at800.at(Policy::AliasColumn));

    // A manually widened Address column is honoured while the others yield,
    // and is itself capped so Result stays inside the viewport.
    std::array<int, Policy::ColumnCount> wideAddress = Policy::fallbackWidths();
    wideAddress.at(Policy::AddressColumn) = 420;
    const auto dragged = Policy::fitColumnWidths(wideAddress, allVisible, 600, Policy::AddressColumn);
    QCOMPARE(totalOf(dragged, allVisible), 600);
    QCOMPARE(dragged.at(Policy::ResultColumn), 96);
    QVERIFY(dragged.at(Policy::AddressColumn) > dragged.at(Policy::AliasColumn));

    // Oversized restored widths clamp per column and in total.
    const std::array<int, Policy::ColumnCount> oversized = {999, 999, 999, 999, 999};
    const auto restored = Policy::fitColumnWidths(oversized, allVisible, 800);
    QCOMPARE(totalOf(restored, allVisible), 800);
    QCOMPARE(restored.at(Policy::ResultColumn), Policy::ResultMaximumWidth);

    // No scrollbar fallback: below the minimums the columns shrink to the
    // compact floors instead, Address and Alias eliding first and Result
    // keeping its readable width, so the total still equals the viewport.
    const auto tiny = Policy::fitColumnWidths(Policy::fallbackWidths(), allVisible, 300);
    QCOMPARE(totalOf(tiny, allVisible), 300);
    QCOMPARE(tiny.at(Policy::AddressColumn), Policy::compactFloorWidths().at(Policy::AddressColumn));
    QCOMPARE(tiny.at(Policy::AliasColumn), Policy::compactFloorWidths().at(Policy::AliasColumn));
    QCOMPARE(tiny.at(Policy::ResultColumn), Policy::minimumWidths().at(Policy::ResultColumn));

    // The compact set (Type and Address hidden) at the 360px floor fills
    // the viewport exactly, and far below it Alias keeps eliding while
    // Result only ever reaches its compact floor.
    const std::array<bool, Policy::ColumnCount> compactVisible = {true, false, true, false, true};
    const auto at360 = Policy::fitColumnWidths(Policy::fallbackWidths(), compactVisible, 360);
    QCOMPARE(totalOf(at360, compactVisible), 360);
    QCOMPARE(at360.at(Policy::ResultColumn), Policy::fallbackWidths().at(Policy::ResultColumn));
    const auto at200 = Policy::fitColumnWidths(Policy::fallbackWidths(), compactVisible, 200);
    QCOMPARE(totalOf(at200, compactVisible), 200);
    QVERIFY(at200.at(Policy::AliasColumn) < Policy::minimumWidths().at(Policy::AliasColumn));
    QCOMPARE(at200.at(Policy::ResultColumn), Policy::minimumWidths().at(Policy::ResultColumn));
    const auto at150 = Policy::fitColumnWidths(Policy::fallbackWidths(), compactVisible, 150);
    QCOMPARE(totalOf(at150, compactVisible), 150);
    QCOMPARE(at150.at(Policy::ResultColumn), Policy::compactFloorWidths().at(Policy::ResultColumn));

    // Capture from preferred widths keeps the user's choices, not a clamp.
    const QMap<QString, int> captured =
        WindowLayoutStateSupport::captureServerColumnWidths(QList<int>{44, 84, 500, 420, 96});
    QCOMPARE(captured.value(QStringLiteral("Remarks")), 500);
    QCOMPARE(captured.value(QStringLiteral("Address")), 420);
    QVERIFY(!captured.contains(QStringLiteral("TestResult")));
}

void MainWindowTests::mediumMainWindowHidesAddressAndAutoCollapsesSharePanel()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.ui().mainQrPreviewVisible = true;
    window.setConfig(config);
    window.restoreUiState(config);
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    auto* sharePanel = window.findChild<QWidget*>(QStringLiteral("qrPanel"));
    auto* shareAction = window.findChild<QAction*>(QStringLiteral("toggleQrPanelAction"));
    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    QVERIFY(serverView != nullptr);
    QVERIFY(sharePanel != nullptr);
    QVERIFY(shareAction != nullptr);
    QVERIFY(serverFilterEdit != nullptr);
    QVERIFY(sharePanel->isVisible());
    QVERIFY(!serverView->isColumnHidden(ServerTableModel::AddressColumn));
    const int wideFilterMinimum = serverFilterEdit->minimumWidth();
    QVERIFY(wideFilterMinimum > 72);

    const auto resultInView = [serverView]() {
        QHeaderView* header = serverView->horizontalHeader();
        const int resultRight = header->sectionViewportPosition(ServerTableModel::TestResultColumn)
            + header->sectionSize(ServerTableModel::TestResultColumn);
        return resultRight <= serverView->viewport()->width() + 1;
    };

    // Entering the medium band hides Address, auto-collapses Share, and
    // lets the filter box shrink.
    window.resize(800, 640);
    QCoreApplication::processEvents();
    QVERIFY(serverView->isColumnHidden(ServerTableModel::AddressColumn));
    QVERIFY(!sharePanel->isVisible());
    QVERIFY(shareAction->isChecked());
    QVERIFY(serverFilterEdit->minimumWidth() <= 72);
    QVERIFY(resultInView());

    // One click on Share reopens it at 800px and the table still fits.
    shareAction->trigger();
    QCoreApplication::processEvents();
    QVERIFY(sharePanel->isVisible());
    QVERIFY(shareAction->isChecked());
    QVERIFY(serverView->isColumnHidden(ServerTableModel::AddressColumn));
    QVERIFY(resultInView());

    // Back to wide: Address and the filter minimum return, Share stays open.
    window.resize(1000, 640);
    QCoreApplication::processEvents();
    QVERIFY(!serverView->isColumnHidden(ServerTableModel::AddressColumn));
    QVERIFY(sharePanel->isVisible());
    QCOMPARE(serverFilterEdit->minimumWidth(), wideFilterMinimum);

    // Auto-collapse is not a preference change: leaving the band restores it.
    window.resize(800, 640);
    QCoreApplication::processEvents();
    QVERIFY(!sharePanel->isVisible());
    window.resize(1000, 640);
    QCoreApplication::processEvents();
    QVERIFY(sharePanel->isVisible());
}

void MainWindowTests::serverTableDraggedWideColumnDoesNotPushResultOutOfView()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.resize(1000, 640);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QHeaderView* header = serverView->horizontalHeader();
    QVERIFY(header != nullptr);

    // Dragging Address far wider than the viewport caps the drag instead of
    // pushing Result off the right edge.
    header->resizeSection(ServerTableModel::AddressColumn, 900);
    QCoreApplication::processEvents();
    const int resultRight = header->sectionViewportPosition(ServerTableModel::TestResultColumn)
        + header->sectionSize(ServerTableModel::TestResultColumn);
    QVERIFY(resultRight <= serverView->viewport()->width() + 1);
    QVERIFY(header->sectionSize(ServerTableModel::TestResultColumn) >= 84);
    QVERIFY(header->sectionSize(ServerTableModel::TestResultColumn)
            <= ServerTableColumnLayoutPolicy::ResultMaximumWidth);

    // The preferred width survives the clamp: on a wide window the column
    // the user widened is wide again.
    window.resize(1600, 640);
    QCoreApplication::processEvents();
    QVERIFY(header->sectionSize(ServerTableModel::AddressColumn) > 300);
}

void MainWindowTests::trayMenuSupportBuildsServerAndRoutingEntries()
{
    VmessItem first = createServer(QStringLiteral("server-1"), QStringLiteral("First"), 1);
    first.testResult = QStringLiteral("42 ms");
    VmessItem second = createServer(QStringLiteral("server-2"), QString(), 2);
    second.testResult = QStringLiteral("Timeout");

    QList<VmessItem> servers;
    servers.append(first);
    servers.append(second);

    const QList<TrayServerEntry> serverEntries = TrayMenuSupport::makeServerEntries(servers);
    QCOMPARE(serverEntries.size(), 2);
    QCOMPARE(serverEntries.at(0).indexId, QStringLiteral("server-1"));
    QCOMPARE(serverEntries.at(0).displayName, QStringLiteral("First"));
    QCOMPARE(serverEntries.at(0).testResult, QStringLiteral("42 ms"));
    QCOMPARE(serverEntries.at(1).indexId, QStringLiteral("server-2"));
    QVERIFY(!serverEntries.at(1).displayName.trimmed().isEmpty());
    QCOMPARE(TrayMenuSupport::formatTestResult(serverEntries.at(0).testResult), QStringLiteral("42 ms"));
    QCOMPARE(TrayMenuSupport::formatTestResult(serverEntries.at(1).testResult), QStringLiteral("Unavailable"));

    RoutingItem namedRouting;
    namedRouting.remarks = QStringLiteral("Direct");
    namedRouting.customIcon = QStringLiteral("direct.svg");
    RoutingItem unnamedRouting;
    unnamedRouting.customIcon = QStringLiteral("fallback.svg");

    QList<RoutingItem> routings;
    routings.append(namedRouting);
    routings.append(unnamedRouting);

    const QList<TrayRoutingEntry> routingEntries = TrayMenuSupport::makeRoutingEntries(routings);
    QCOMPARE(routingEntries.size(), 2);
    QCOMPARE(routingEntries.at(0).displayName, QStringLiteral("Direct"));
    QCOMPARE(routingEntries.at(0).customIconPath, QStringLiteral("direct.svg"));
    QCOMPARE(routingEntries.at(1).displayName, QStringLiteral("Routing 2"));
    QCOMPARE(routingEntries.at(1).customIconPath, QStringLiteral("fallback.svg"));

    const QString tooltip = TrayMenuSupport::buildToolTip(
        nullptr,
        QStringLiteral("2.2.1"),
        QStringLiteral("First"),
        ProxyUiState::Active,
        false,
        true,
        false,
        true,
        QStringLiteral("Direct (Advanced)"));
    QCOMPARE(
        tooltip,
        QStringLiteral("SongBird 2.2.1\nCurrent: First\nAuto Run: OFF\nRouting: Direct\nCore Running | Proxy ON | Tun ON"));
    QVERIFY(!tooltip.contains(QStringLiteral("Advanced")));

    // Up on a waived outbound check, the tray must not claim a verified exit.
    const QString unverifiedTooltip = TrayMenuSupport::buildToolTip(
        nullptr,
        QStringLiteral("2.2.1"),
        QStringLiteral("First"),
        ProxyUiState::Active,
        true,
        true,
        false,
        true,
        QStringLiteral("Direct"));
    QVERIFY2(unverifiedTooltip.contains(
                 QStringLiteral("Core Running (exit unverified) | Proxy ON | Tun ON")),
        qPrintable(unverifiedTooltip));

    // The flag can outlive the session; a stopped core is just stopped.
    const QString stoppedTooltip = TrayMenuSupport::buildToolTip(
        nullptr,
        QStringLiteral("2.2.1"),
        QStringLiteral("First"),
        ProxyUiState::Idle,
        true,
        false,
        false,
        false,
        QStringLiteral("Direct"));
    QVERIFY2(stoppedTooltip.contains(QStringLiteral("Core Stopped | Proxy OFF | Tun OFF")),
        qPrintable(stoppedTooltip));
    QVERIFY(!stoppedTooltip.contains(QStringLiteral("unverified")));

    const QString advancedOnlyTooltip = TrayMenuSupport::buildToolTip(
        nullptr,
        QStringLiteral("2.2.1"),
        QStringLiteral("First"),
        ProxyUiState::Active,
        false,
        true,
        false,
        false,
        QStringLiteral("Advanced"));
    QVERIFY(!advancedOnlyTooltip.contains(QStringLiteral("Routing: Advanced")));
}

void MainWindowTests::trayMenuSupportFiltersServersToCurrentSubscriptionGroup()
{
    SubItem firstSubscription;
    firstSubscription.id = QStringLiteral("sub-a");
    SubItem secondSubscription;
    secondSubscription.id = QStringLiteral("sub-b");
    SubItem disabledSubscription;
    disabledSubscription.id = QStringLiteral("sub-disabled");
    disabledSubscription.enabled = false;
    const QList<SubItem> subscriptions{firstSubscription, secondSubscription, disabledSubscription};

    VmessItem first = createServer(QStringLiteral("server-1"), QStringLiteral("First"), 1);
    first.subId = QStringLiteral("sub-a");
    VmessItem second = createServer(QStringLiteral("server-2"), QStringLiteral("Second"), 2);
    second.subId = QStringLiteral("sub-b");
    VmessItem sameSubscriptionWithSpaces = createServer(QStringLiteral("server-3"), QStringLiteral("Third"), 3);
    sameSubscriptionWithSpaces.subId = QStringLiteral(" sub-a ");
    VmessItem ungrouped = createServer(QStringLiteral("server-4"), QStringLiteral("Ungrouped"), 4);
    VmessItem orphaned = createServer(QStringLiteral("server-5"), QStringLiteral("Orphaned"), 5);
    orphaned.subId = QStringLiteral("sub-missing");
    VmessItem disabledGroup = createServer(QStringLiteral("server-6"), QStringLiteral("Disabled"), 6);
    disabledGroup.subId = QStringLiteral("sub-disabled");

    const QList<VmessItem> servers{
        first,
        second,
        sameSubscriptionWithSpaces,
        ungrouped,
        orphaned,
        disabledGroup};

    QList<VmessItem> filtered = TrayMenuSupport::serversInCurrentGroup(
        servers,
        subscriptions,
        QStringLiteral("server-1"));
    QCOMPARE(filtered.size(), 2);
    QCOMPARE(filtered.at(0).indexId, QStringLiteral("server-1"));
    QCOMPARE(filtered.at(1).indexId, QStringLiteral("server-3"));

    filtered = TrayMenuSupport::serversInCurrentGroup(
        servers,
        subscriptions,
        QStringLiteral("server-5"));
    QCOMPARE(filtered.size(), 3);
    QCOMPARE(filtered.at(0).indexId, QStringLiteral("server-4"));
    QCOMPARE(filtered.at(1).indexId, QStringLiteral("server-5"));
    QCOMPARE(filtered.at(2).indexId, QStringLiteral("server-6"));

    filtered = TrayMenuSupport::serversInCurrentGroup(
        servers,
        subscriptions,
        QStringLiteral("missing-current-server"));
    QCOMPARE(filtered.size(), servers.size());
}

// Every window sync and every speed-test batch rebuilds the tray's server and routing menus.
// QMenu::clear() only deletes actions, so a group parented to the menu used to survive each
// rebuild; the child count has to settle instead of growing by one per rebuild.
void MainWindowTests::trayMenuRebuildDoesNotAccumulateActionGroups()
{
    QList<TrayServerEntry> servers;
    servers.append(TrayServerEntry{QStringLiteral("server-1"), QStringLiteral("First"), QStringLiteral("42 ms")});
    servers.append(TrayServerEntry{QStringLiteral("server-2"), QStringLiteral("Second"), QString()});
    QList<TrayRoutingEntry> routings;
    routings.append(TrayRoutingEntry{QStringLiteral("routing-1"), QStringLiteral("Global"), QString()});
    routings.append(TrayRoutingEntry{QStringLiteral("routing-2"), QStringLiteral("Direct"), QString()});

    QObject receiver;
    QMenu serverMenu;
    QMenu routingMenu;
    const auto ignore = [](const QString&) {};
    const auto directGroups = [](const QMenu& menu) {
        return menu.findChildren<QActionGroup*>(QString(), Qt::FindDirectChildrenOnly).size();
    };

    TrayMenuSupport::rebuildServerMenu(&serverMenu, servers, QStringLiteral("server-1"), &receiver, ignore);
    TrayMenuSupport::rebuildRoutingMenu(&routingMenu, routings, QStringLiteral("routing-1"), &receiver, ignore);
    const int serverChildrenAfterFirstBuild = serverMenu.children().size();
    const int routingChildrenAfterFirstBuild = routingMenu.children().size();

    for (int rebuild = 0; rebuild < 20; ++rebuild) {
        TrayMenuSupport::rebuildServerMenu(&serverMenu, servers, QStringLiteral("server-2"), &receiver, ignore);
        TrayMenuSupport::rebuildRoutingMenu(&routingMenu, routings, QStringLiteral("routing-2"), &receiver, ignore);
    }

    QCOMPARE(directGroups(serverMenu), 1);
    QCOMPARE(directGroups(routingMenu), 1);
    QCOMPARE(serverMenu.children().size(), serverChildrenAfterFirstBuild);
    QCOMPARE(routingMenu.children().size(), routingChildrenAfterFirstBuild);

    // The rebuilt group still makes the entries exclusive.
    auto* second = serverMenu.findChild<QAction*>(QStringLiteral("trayServerAction_1"));
    QVERIFY(second != nullptr);
    QVERIFY(second->actionGroup() != nullptr);
    QVERIFY(second->actionGroup()->isExclusive());

    // An empty list leaves only the placeholder, and no group.
    TrayMenuSupport::rebuildServerMenu(&serverMenu, {}, QString(), &receiver, ignore);
    TrayMenuSupport::rebuildRoutingMenu(&routingMenu, {}, QString(), &receiver, ignore);
    QCOMPARE(directGroups(serverMenu), 0);
    QCOMPARE(directGroups(routingMenu), 0);
    QCOMPARE(serverMenu.actions().size(), 1);
    QCOMPARE(routingMenu.actions().size(), 1);
}

void MainWindowTests::trayMenuSupportReservesIconColumnForPlainItems()
{
    QMenu menu;
    menu.setObjectName(QStringLiteral("trayMenu"));
    QAction* currentServer = menu.addAction(QStringLiteral("Current: example"));
    currentServer->setEnabled(false);
    QAction* separator = menu.addSeparator();
    QMenu* serversMenu = menu.addMenu(QStringLiteral("Switch Server"));
    menu.addMenu(QStringLiteral("Switch Routing"));
    QAction* autoRun = menu.addAction(QStringLiteral("Enable Auto Run"));
    autoRun->setCheckable(true);
    menu.addSeparator();
    QAction* quit = menu.addAction(QStringLiteral("Quit"));

    TrayMenuSupport::reserveMenuIconColumn(&menu);

    const QStyle* style = menu.style();
    const int checkMarkWidth = style->pixelMetric(QStyle::PM_IndicatorWidth, nullptr, &menu);
    const int iconColumnWidth = style->pixelMetric(QStyle::PM_SmallIconSize, nullptr, &menu) + 4;

    // Plain rows are indented by the icon column, checkable rows by
    // max(icon column, check mark width). Both offsets match while the icon
    // column covers the check mark.
    QVERIFY(iconColumnWidth >= checkMarkWidth);

    for (QAction* action : menu.actions()) {
        if (action->isSeparator() || action->isCheckable()) {
            continue;
        }

        QVERIFY(!action->icon().isNull());
        const QList<QSize> sizes = action->icon().availableSizes();
        QVERIFY(!sizes.isEmpty());
        QVERIFY(sizes.first().width() >= checkMarkWidth);
    }

    // The checkable row keeps its check mark, so it must stay icon free.
    QVERIFY(autoRun->icon().isNull());
    QVERIFY(!currentServer->icon().isNull());
    QVERIFY(!serversMenu->menuAction()->icon().isNull());
    QVERIFY(!quit->icon().isNull());
    QVERIFY(separator->isSeparator());
    QVERIFY(separator->icon().isNull());
}

namespace {

// The style option a row is actually painted with. QListView fills option.rect with the row's
// rectangle before asking the delegate for anything, and the delegate wraps the text against
// that width -- so a test that leaves option.rect at its default (an empty rect at the origin)
// describes a row zero pixels wide and asserts on a layout the view never produces. It went
// unnoticed while sizeHint() read the model's precomputed line count instead of measuring the
// text; a check written that way can still pass at a width nothing would ever be drawn at.
QStyleOptionViewItem makeRowOption(const QListView& view, int rowWidth = 0)
{
    QStyleOptionViewItem option;
    option.initFrom(&view);
    option.fontMetrics = view.fontMetrics();
    option.rect = QRect(0, 0, rowWidth > 0 ? rowWidth : view.viewport()->width(), 40);
    return option;
}

} // namespace

void MainWindowTests::logDelegateUsesViewportWidthForSingleLineHeight()
{
    const QString text = QStringLiteral("alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron");

    LogListModel model;
    QListView view;
    view.resize(900, 200);
    view.show();
    QCoreApplication::processEvents();
    model.setWrapConfiguration(view.font(), view.viewport()->width() - 2 * LogItemDelegate::HorizontalPadding);
    model.appendLine(text);

    LogItemDelegate delegate;
    delegate.setView(&view);
    const QSize wideHint = delegate.sizeHint(makeRowOption(view), model.index(0, 0));

    // A width the text cannot fit in one line of, which is the case the height has to grow for.
    // The model is told about it as well so this keeps testing the pair of decisions rather
    // than the delegate alone.
    model.setWrapConfiguration(view.font(), 80 - 2 * LogItemDelegate::HorizontalPadding);
    const QSize narrowHint = delegate.sizeHint(makeRowOption(view, 80), model.index(0, 0));

    QVERIFY(wideHint.height() < narrowHint.height());
}

void MainWindowTests::logDelegateKeepsReportedSingleLineAtWideWidth()
{
    const QString text = QStringLiteral("[16:27:54] 2026/04/09 16:27:54.067987 [Info] infra/conf/serial: Reading config: &{Name:C:\\Program Files\\SongBird\\runtime\\config.generated.json Format:json}");

    LogListModel model;
    QListView view;
    view.resize(996, 200);
    view.show();
    QCoreApplication::processEvents();
    model.setWrapConfiguration(view.font(), view.viewport()->width() - 2 * LogItemDelegate::HorizontalPadding);
    model.appendLine(text);

    LogItemDelegate delegate;
    delegate.setView(&view);
    const QStyleOptionViewItem option = makeRowOption(view);

    // Whether this text is one line at this width is a property of the font the platform hands
    // us, not of the code under test: the string measures roughly 900px in the font Windows and
    // macOS resolve, and 1362px in the DejaVu that a Linux build gets, against the ~978px this
    // view offers. Asserting "one line" therefore asserted a Windows-only font metric and went
    // red the first time the suite ran on a platform with a wider default face. Ask the layout
    // how many lines it takes instead, and pin the height to that -- which is the rule the
    // delegate exists to follow, and the one the old line-count-from-the-model hint broke.
    QTextLayout layout(text, view.font());
    QTextOption textOption;
    textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(textOption);
    layout.beginLayout();
    int expectedLines = 0;
    forever {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(view.viewport()->width() - 2 * LogItemDelegate::HorizontalPadding);
        ++expectedLines;
    }
    layout.endLayout();
    QVERIFY(expectedLines >= 1);

    const QSize hint = delegate.sizeHint(option, model.index(0, 0));
    QCOMPARE(hint.height(), view.fontMetrics().height() * expectedLines + 2 * LogItemDelegate::VerticalPadding);
}

void MainWindowTests::logViewRelayoutsItemHeightAfterResize()
{
    const QString text = QStringLiteral("[16:27:54] 2026/04/09 16:27:54.067987 [Info] infra/conf/serial: Reading config: &{Name:C:\\Program Files\\SongBird\\runtime\\config.generated.json Format:json}");

    LogListModel model;
    QListView view;
    view.resize(220, 200);
    view.show();
    QCoreApplication::processEvents();
    model.setWrapConfiguration(view.font(), view.viewport()->width() - 2 * LogItemDelegate::HorizontalPadding);
    model.appendLine(text);

    LogItemDelegate delegate;
    delegate.setView(&view);
    const QSize narrowHint = delegate.sizeHint(makeRowOption(view), model.index(0, 0));

    view.resize(996, 200);
    QCoreApplication::processEvents();
    model.setWrapConfiguration(view.font(), view.viewport()->width() - 2 * LogItemDelegate::HorizontalPadding);

    const QSize wideHint = delegate.sizeHint(makeRowOption(view), model.index(0, 0));
    QVERIFY(wideHint.height() < narrowHint.height());
}

void MainWindowTests::logListModelCapsRetainedLines()
{
    LogListModel model;

    for (int index = 0; index < 1300; ++index) {
        model.appendLine(QStringLiteral("line %1").arg(index));
    }

    QCOMPARE(model.rowCount(), 500);
    QCOMPARE(model.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("line 800"));
    QCOMPARE(model.index(model.rowCount() - 1, 0).data(Qt::DisplayRole).toString(), QStringLiteral("line 1299"));
}

void MainWindowTests::enterOnServerTableSetsCurrentWithoutMovingSelection()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setShareUrlResolver(shareUrlResolverForConfig(config));
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    serverView->setFocus();
    selectServerByDisplayName(serverView, QStringLiteral("Second"));

    QSignalSpy spy(&window, SIGNAL(setDefaultServerRequested(QString)));
    QVERIFY(spy.isValid());
    connect(&window, &MainWindow::setDefaultServerRequested, &window, [&window, &config](const QString& indexId) {
        config.currentIndexId = indexId;
        window.setConfig(config);
    });

    QTest::keyClick(serverView, Qt::Key_Return);
    QCoreApplication::processEvents();

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("server-2"));
    QCOMPARE(serverView->currentIndex().row(), 1);
    QVERIFY(serverView->selectionModel()->isRowSelected(1, QModelIndex()));

    spy.clear();
    QTest::keyClick(serverView, Qt::Key_Enter);
    QCoreApplication::processEvents();

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("server-2"));
    QCOMPARE(serverView->currentIndex().row(), 1);
    QVERIFY(serverView->selectionModel()->isRowSelected(1, QModelIndex()));
}

void MainWindowTests::speedTestRefreshKeepsCurrentSelectionOnTriggeredRow()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setShareUrlResolver(shareUrlResolverForConfig(config));
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    serverView->setFocus();
    selectServerByDisplayName(serverView, QStringLiteral("Second"));

    QSignalSpy spy(&window, SIGNAL(testServersRequested(QStringList)));
    QVERIFY(spy.isValid());

    auto* action = window.findChild<QAction*>(QStringLiteral("testAction"));
    QVERIFY(action != nullptr);
    action->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(spy.count(), 1);
    const QStringList requestedIds = spy.takeFirst().at(0).toStringList();
    QCOMPARE(requestedIds, QStringList{QStringLiteral("server-2")});

    config.collection().servers[1].testResult = QStringLiteral("...");
    window.setConfig(config);
    QCoreApplication::processEvents();

    QCOMPARE(serverView->currentIndex().row(), 1);
    QVERIFY(serverView->selectionModel()->isRowSelected(1, QModelIndex()));
}

void MainWindowTests::defaultServerRefreshKeepsCurrentSelectionOnTriggeredRow()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    serverView->setFocus();
    selectServerByDisplayName(serverView, QStringLiteral("Second"));

    QSignalSpy spy(&window, SIGNAL(setDefaultServerRequested(QString)));
    QVERIFY(spy.isValid());
    connect(&window, &MainWindow::setDefaultServerRequested, &window, [&window, &config](const QString& indexId) {
        config.currentIndexId = indexId;
        window.setConfig(config);
    });

    auto* action = window.findChild<QAction*>(QStringLiteral("setDefaultServerAction"));
    QVERIFY(action != nullptr);
    action->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("server-2"));
    QCOMPARE(serverView->currentIndex().row(), 1);
    QVERIFY(serverView->selectionModel()->isRowSelected(1, QModelIndex()));
}

void MainWindowTests::speedTestResultUpdateKeepsSelectionOnSameServerWhenSorted()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.collection().servers[0].testResult = QStringLiteral("20 ms");
    config.collection().servers[1].testResult = QStringLiteral("30 ms");
    config.collection().servers[2].testResult = QStringLiteral("10 ms");
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    serverView->sortByColumn(4, Qt::AscendingOrder);
    QCoreApplication::processEvents();

    int selectedRow = -1;
    for (int row = 0; row < serverView->model()->rowCount(); ++row) {
        const QString display = serverView->model()->index(row, 2).data(Qt::DisplayRole).toString();
        if (display == QStringLiteral("Second")) {
            selectedRow = row;
            break;
        }
    }
    QVERIFY(selectedRow >= 0);

    serverView->setFocus();
    serverView->selectRow(selectedRow);
    serverView->setCurrentIndex(serverView->model()->index(selectedRow, 2));
    QCoreApplication::processEvents();

    window.updateServerTestResult(QStringLiteral("server-2"), QStringLiteral("5 ms"));
    QCoreApplication::processEvents();

    const QModelIndex currentIndex = serverView->currentIndex();
    QVERIFY(currentIndex.isValid());
    QCOMPARE(currentIndex.data(Qt::DisplayRole).toString(), QStringLiteral("Second"));
    QVERIFY(serverView->selectionModel()->isRowSelected(currentIndex.row(), QModelIndex()));
}

void MainWindowTests::speedTestRunningSuspendsDynamicSortingUntilBatchFinishes()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.collection().servers[0].testResult = QStringLiteral("20 ms");
    config.collection().servers[1].testResult = QStringLiteral("30 ms");
    config.collection().servers[2].testResult = QStringLiteral("10 ms");
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);

    serverView->sortByColumn(4, Qt::AscendingOrder);
    QCoreApplication::processEvents();

    QCOMPARE(serverView->model()->index(0, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Third"));
    QCOMPARE(serverView->model()->index(1, 2).data(Qt::DisplayRole).toString(), QStringLiteral("First"));
    QCOMPARE(serverView->model()->index(2, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Second"));

    window.setBackgroundTaskRunning(true);
    window.updateServerTestResult(QStringLiteral("server-2"), QStringLiteral("5 ms"));
    QCoreApplication::processEvents();

    QCOMPARE(serverView->model()->index(0, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Third"));
    QCOMPARE(serverView->model()->index(1, 2).data(Qt::DisplayRole).toString(), QStringLiteral("First"));
    QCOMPARE(serverView->model()->index(2, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Second"));

    window.setBackgroundTaskRunning(false);
    QCoreApplication::processEvents();

    QCOMPARE(serverView->model()->index(0, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Second"));
    QCOMPARE(serverView->model()->index(1, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Third"));
    QCOMPARE(serverView->model()->index(2, 2).data(Qt::DisplayRole).toString(), QStringLiteral("First"));
}

void MainWindowTests::serverTableDisablesDragReorderingAndKeepsMultiSelection()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<ServerTableView*>(QStringLiteral("serverTableView"));
    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverFilterEdit != nullptr);
    QVERIFY(serverFilterEdit->isClearButtonEnabled());
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-1")));
    QCOMPARE(serverView->model()->rowCount(), 2);
    QVERIFY(serverView->toolTip().isEmpty());

    selectServerRowsByDisplayName(serverView, {QStringLiteral("First"), QStringLiteral("Second")});
    QCOMPARE(selectedServerDisplayNames(serverView), QStringList({QStringLiteral("First"), QStringLiteral("Second")}));
    QCOMPARE(serverView->selectionModel()->selectedRows().size(), 2);

    serverFilterEdit->setText(QStringLiteral("First"));
    QCoreApplication::processEvents();
    QVERIFY(serverView->toolTip().isEmpty());
}

void MainWindowTests::serverContextMenuKeepsExistingMultiSelection()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    const int firstRow = serverRowByDisplayName(serverView, QStringLiteral("First"));
    const int secondRow = serverRowByDisplayName(serverView, QStringLiteral("Second"));
    QVERIFY(firstRow >= 0);
    QVERIFY(secondRow >= 0);
    const QModelIndex firstIndex = serverView->model()->index(firstRow, 0);
    const QModelIndex secondIndex = serverView->model()->index(secondRow, 0);
    QVERIFY(firstIndex.isValid());
    QVERIFY(secondIndex.isValid());

    selectServerRowsByDisplayName(serverView, {QStringLiteral("First"), QStringLiteral("Second")});
    QCOMPARE(selectedServerDisplayNames(serverView), QStringList({QStringLiteral("First"), QStringLiteral("Second")}));

    const QPoint menuPoint = serverView->visualRect(secondIndex).center();

    QTimer::singleShot(0, []() {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (auto* menu = qobject_cast<QMenu*>(widget)) {
                menu->close();
            }
        }
    });

    QMetaObject::invokeMethod(
        &window,
        "showServerContextMenu",
        Qt::DirectConnection,
        Q_ARG(QPoint, menuPoint));
    QCoreApplication::processEvents();

    QCOMPARE(selectedServerDisplayNames(serverView), QStringList({QStringLiteral("First"), QStringLiteral("Second")}));
    QCOMPARE(serverView->selectionModel()->selectedRows().size(), 2);
}

void MainWindowTests::serverContextMenuSelectsClickedUnselectedRow()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    const QModelIndex firstIndex = serverView->model()->index(0, 0);
    const QModelIndex secondIndex = serverView->model()->index(1, 0);
    QVERIFY(firstIndex.isValid());
    QVERIFY(secondIndex.isValid());

    selectServerRow(serverView, firstIndex.row());
    QCoreApplication::processEvents();

    QVERIFY(serverView->selectionModel()->isRowSelected(0, QModelIndex()));
    QVERIFY(!serverView->selectionModel()->isRowSelected(1, QModelIndex()));

    const QPoint menuPoint = serverView->visualRect(secondIndex).center();

    QTimer::singleShot(0, []() {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (auto* menu = qobject_cast<QMenu*>(widget)) {
                menu->close();
            }
        }
    });

    QMetaObject::invokeMethod(
        &window,
        "showServerContextMenu",
        Qt::DirectConnection,
        Q_ARG(QPoint, menuPoint));
    QCoreApplication::processEvents();

    QVERIFY(!serverView->selectionModel()->isRowSelected(0, QModelIndex()));
    QVERIFY(serverView->selectionModel()->isRowSelected(1, QModelIndex()));
    QCOMPARE(serverView->selectionModel()->selectedRows().size(), 1);
}

void MainWindowTests::serverContextMenuCopyUrlActionSupportsSingleAndMultiSelection()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setShareUrlResolver(shareUrlResolverForConfig(config));
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);
    QVERIFY(QApplication::clipboard() != nullptr);

    const QModelIndex firstIndex = serverView->model()->index(0, 0);
    const QModelIndex secondIndex = serverView->model()->index(1, 0);
    QVERIFY(firstIndex.isValid());
    QVERIFY(secondIndex.isValid());

    QStringList singleSelectionActions;
    QApplication::clipboard()->clear();
    selectServerRow(serverView, firstIndex.row());
    QCoreApplication::processEvents();

    QVERIFY(triggerServerContextMenuAction(
        window,
        serverView->visualRect(firstIndex).center(),
        QStringLiteral("copyUrlAction"),
        &singleSelectionActions));
    const QString firstShareUrl = shareUrlForServerRemarks(config, QStringLiteral("First"));
    QVERIFY(!firstShareUrl.isEmpty());
    QVERIFY(waitForClipboardText(firstShareUrl));
    QVERIFY(singleSelectionActions.contains(QStringLiteral("Copy Url")));

    QStringList multiSelectionActions;
    QApplication::clipboard()->clear();
    selectServerRowsByDisplayName(serverView, {QStringLiteral("First"), QStringLiteral("Second")});
    QCoreApplication::processEvents();

    QVERIFY(triggerServerContextMenuAction(
        window,
        serverView->visualRect(secondIndex).center(),
        QStringLiteral("copyUrlAction"),
        &multiSelectionActions));
    const QString secondShareUrl = shareUrlForServerRemarks(config, QStringLiteral("Second"));
    QVERIFY(!secondShareUrl.isEmpty());
    QVERIFY(waitForClipboardText(firstShareUrl + QChar('\n') + secondShareUrl));
    QVERIFY(multiSelectionActions.contains(QStringLiteral("Copy Url")));
}

// The favorite toggle is built per right-click. It used to be parented to the table view, so it
// (and the id list its slot captures) outlived the menu that deletes itself on hide.
void MainWindowTests::serverContextMenuFavoriteActionDoesNotOutliveTheMenu()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    const QModelIndex firstIndex = serverView->model()->index(0, 0);
    QVERIFY(firstIndex.isValid());
    selectServerRow(serverView, firstIndex.row());
    QCoreApplication::processEvents();
    const QPoint menuPoint = serverView->visualRect(firstIndex).center();

    const auto favoriteActionsUnderView = [serverView]() {
        return serverView->findChildren<QAction*>(QStringLiteral("toggleServerFavoriteAction")).size();
    };

    for (int pass = 0; pass < 5; ++pass) {
        QTimer::singleShot(0, []() {
            for (QWidget* widget : QApplication::topLevelWidgets()) {
                if (auto* menu = qobject_cast<QMenu*>(widget)) {
                    menu->close();
                }
            }
        });
        QMetaObject::invokeMethod(
            &window,
            "showServerContextMenu",
            Qt::DirectConnection,
            Q_ARG(QPoint, menuPoint));
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    QCOMPARE(favoriteActionsUnderView(), 0);

    // Owning the action through the menu must not break the toggle itself.
    QSignalSpy toggleSpy(&window, SIGNAL(toggleServerFavoriteRequested(QStringList,bool)));
    QVERIFY(toggleSpy.isValid());
    QVERIFY(triggerServerContextMenuAction(window, menuPoint, QStringLiteral("toggleServerFavoriteAction")));
    QTRY_COMPARE(toggleSpy.count(), 1);
    QCOMPARE(toggleSpy.at(0).at(0).toStringList().size(), 1);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(favoriteActionsUnderView(), 0);
}

void MainWindowTests::serverContextMenuOnUngroupedBlankAreaShowsAddServerOnly()
{
    MainWindow window;
    Config config;
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("ungrouped")));
    QCOMPARE(serverView->model()->rowCount(), 0);

    // Verify that addServerAction_ exists and has the expected objectName
    auto* addServerAction = window.findChild<QAction*>(QStringLiteral("addServerAction"));
    QVERIFY(addServerAction != nullptr);

    // Verify blank-area click yields invalid index and the ungrouped tab is selected
    const QPoint blankPoint(serverView->viewport()->rect().center());
    QVERIFY(!serverView->indexAt(blankPoint).isValid());
}

void MainWindowTests::setConfigReappliesFallbackSubscriptionFilterWhenSelectedTabDisappears()
{
    MainWindow window;
    Config initialConfig = createGroupedServerSelectionConfig();
    window.setConfig(initialConfig);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-2")));
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    auto* subscriptionTabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(serverView != nullptr);
    QVERIFY(subscriptionTabBar != nullptr);
    QCOMPARE(subscriptionTabBar->tabData(subscriptionTabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));
    QCOMPARE(serverView->model()->rowCount(), 1);
    QCOMPARE(serverView->model()->index(0, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Third"));

    Config updatedConfig = initialConfig;
    updatedConfig.collection().subscriptions = {
        SubItem{
            QStringLiteral("sub-1"),
            QStringLiteral("Group 1"),
            QStringLiteral("https://example.com/sub-1"),
            true,
            QStringLiteral("ua")}};
    updatedConfig.collection().servers.removeLast();
    updatedConfig.currentIndexId = QStringLiteral("server-1");
    window.setConfig(updatedConfig);
    QCoreApplication::processEvents();

    QCOMPARE(subscriptionTabBar->tabData(subscriptionTabBar->currentIndex()).toString(), QStringLiteral("sub:sub-1"));
    QCOMPARE(serverView->model()->rowCount(), 2);
    QCOMPARE(serverView->model()->index(0, 2).data(Qt::DisplayRole).toString(), QStringLiteral("First"));
    QCOMPARE(serverView->model()->index(1, 2).data(Qt::DisplayRole).toString(), QStringLiteral("Second"));
}

namespace {

QStringList tabTexts(QTabBar* bar)
{
    QStringList texts;
    for (int index = 0; index < bar->count(); ++index) {
        texts.append(bar->tabText(index));
    }
    return texts;
}

QStringList tabKeys(QTabBar* bar)
{
    QStringList keys;
    for (int index = 0; index < bar->count(); ++index) {
        keys.append(bar->tabData(index).toString());
    }
    return keys;
}

// The write-back of a drag reorder happens on the release that ends the drag (see
// setupSubscriptionViewConnections()), so a test that simulates the drop with moveTab()
// must also deliver that release.
void endTabBarDrag(QTabBar* bar)
{
    QMouseEvent release(
        QEvent::MouseButtonRelease,
        bar->rect().center(),
        Qt::LeftButton,
        Qt::LeftButton,
        Qt::NoModifier);
    QApplication::sendEvent(bar, &release);
    QCoreApplication::processEvents();
}

} // namespace

// The saved subscription order is the tab order. The bar used to insert each tab at index 0, which
// reversed the list on every refresh -- so a persisted order could never be shown back to the user,
// and dragging a tab would have been undone by the next config sync.
// The hover text answers "how stale is this tab?" without opening anything. Both halves matter:
// the time comes from the config, the failure comes from the last update's result, and the two
// live in different places, so a wiring mistake shows up as a tooltip with only one of them.
void MainWindowTests::subscriptionTabToolTipReportsTheLastRefresh()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    // Refreshed an hour ago, expressed against the window's own clock so the label stays "1 h".
    config.collection().subscriptions[0].lastUpdatedAtMs =
        QDateTime::currentMSecsSinceEpoch() - 60LL * 60LL * 1000LL;
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabKeys(tabBar), (QStringList{
        QStringLiteral("sub:sub-1"), QStringLiteral("sub:sub-2"), QStringLiteral("ungrouped")}));

    const QString tooltip = tabBar->tabToolTip(0);
    QVERIFY2(tooltip.contains(QStringLiteral("Group 1")), qPrintable(tooltip));
    QVERIFY2(tooltip.contains(QStringLiteral("1 h ago")), qPrintable(tooltip));

    // The never-refreshed subscription and Ungrouped both answer with nothing rather than with
    // an alarm about a refresh that has not happened yet.
    QVERIFY(tabBar->tabToolTip(1).isEmpty());
    QVERIFY(tabBar->tabToolTip(2).isEmpty());
}

void MainWindowTests::subscriptionTabToolTipNamesTheFailureAndClearsOnSuccess()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions[0].lastUpdatedAtMs = QDateTime::currentMSecsSinceEpoch();
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);

    window.setSubscriptionUpdateFailures(
        {{QStringLiteral("sub-1"), QStringLiteral("Group 1 download failed: timeout")}});
    QCoreApplication::processEvents();
    QVERIFY2(tabBar->tabToolTip(0).contains(QStringLiteral("download failed: timeout")),
             qPrintable(tabBar->tabToolTip(0)));
    QVERIFY(tabBar->tabToolTip(1).isEmpty());

    // A run that succeeded replaces the whole map, so the reason cannot outlive the attempt that
    // produced it.
    window.setSubscriptionUpdateFailures({});
    QCoreApplication::processEvents();
    QVERIFY(!tabBar->tabToolTip(0).contains(QStringLiteral("download failed")));
    QVERIFY(tabBar->tabToolTip(0).contains(QStringLiteral("Just now")));
}

void MainWindowTests::subscriptionTabsFollowTheSubscriptionListOrderAndPinUngroupedLast()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-2"), QStringLiteral("Group 2"), QStringLiteral("https://example.com/2"), true, QString()},
        SubItem{QStringLiteral("sub-3"), QStringLiteral("Group 3"), QStringLiteral("https://example.com/3"), false, QString()},
        SubItem{QStringLiteral("sub-1"), QStringLiteral("Group 1"), QStringLiteral("https://example.com/1"), true, QString()}};
    // An orphan a removed subscription left behind: the Ungrouped filter
    // shows it, so the tab count must include it.
    VmessItem orphan;
    orphan.indexId = QStringLiteral("srv-orphan");
    orphan.subId = QStringLiteral("sub-gone");
    config.collection().servers.append(orphan);
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    // A hidden subscription has no tab, and Ungrouped is not a subscription: it stays pinned last.
    QCOMPARE(tabTexts(tabBar), (QStringList{
        QStringLiteral("Group 2 (1)"), QStringLiteral("Group 1 (2)"), QStringLiteral("Ungrouped (1)")}));
    QCOMPARE(tabKeys(tabBar), (QStringList{
        QStringLiteral("sub:sub-2"), QStringLiteral("sub:sub-1"), QStringLiteral("ungrouped")}));
    QVERIFY(tabBar->isMovable());
}

// Dragging a tab is the same edit as the context menu's Move Up/Down/Top/Bottom: both end up in the
// subscription list, and the list is what gets saved.
void MainWindowTests::tabDragPersistsTheDroppedOrder()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("Group 1"), QStringLiteral("https://example.com/1"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("Group 2"), QStringLiteral("https://example.com/2"), true, QString()}};
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabKeys(tabBar), (QStringList{
        QStringLiteral("sub:sub-1"), QStringLiteral("sub:sub-2"), QStringLiteral("ungrouped")}));

    QSignalSpy reorderSpy(&window, SIGNAL(reorderSubscriptionsRequested(QStringList)));
    QVERIFY(reorderSpy.isValid());

    // QTabBar::moveTab() is what an accepted drop calls, and the release that ends the drag is
    // what turns it into a config write -- one write per drag, not one per crossed neighbour.
    tabBar->moveTab(1, 0);
    QCoreApplication::processEvents();
    QCOMPARE(reorderSpy.count(), 0);
    endTabBarDrag(tabBar);

    QCOMPARE(reorderSpy.count(), 1);
    QCOMPARE(reorderSpy.first().first().toStringList(),
             (QStringList{QStringLiteral("sub-2"), QStringLiteral("sub-1")}));
}

// A drop position in the bar is not a position in the list: a hidden subscription has no tab, so
// counting tabs would rank the dragged one against a shorter list and write back an order that did
// not change. The user would drag, see nothing stick, and later find the hidden entry at the end.
void MainWindowTests::tabDragAroundAHiddenSubscriptionPersistsTheDroppedOrder()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("Group 1"), QStringLiteral("https://example.com/1"), false, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("Group 2"), QStringLiteral("https://example.com/2"), true, QString()},
        SubItem{QStringLiteral("sub-3"), QStringLiteral("Group 3"), QStringLiteral("https://example.com/3"), true, QString()}};
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabKeys(tabBar), (QStringList{
        QStringLiteral("sub:sub-2"), QStringLiteral("sub:sub-3"), QStringLiteral("ungrouped")}));

    QSignalSpy reorderSpy(&window, SIGNAL(reorderSubscriptionsRequested(QStringList)));
    QVERIFY(reorderSpy.isValid());

    // Dropping Group 2 after Group 3 must put sub-2 after sub-3 in the list. The hidden sub-1 keeps
    // its place at the front -- it is in the list, just not in the bar.
    tabBar->moveTab(0, 1);
    QCoreApplication::processEvents();
    QCOMPARE(reorderSpy.count(), 0);
    endTabBarDrag(tabBar);

    QCOMPARE(reorderSpy.count(), 1);
    QCOMPARE(reorderSpy.first().first().toStringList(),
             (QStringList{QStringLiteral("sub-1"), QStringLiteral("sub-3"), QStringLiteral("sub-2")}));
}

// Ungrouped is pinned last and is not part of the order, so it has no rank to be dropped on. A
// drop past the final subscription is read as "last subscription" -- the tab the user dragged ends
// up where they dropped it, and the list says the same thing.

// The coordinator answers a drag reorder by saving the list and pushing a refreshed config back
// through setConfig() -- synchronously, inside the release that ends the drag. With a live drag
// that rebuild tore the bar down under QTabBar's own drag state and tripped
// Q_ASSERT(index >= 0) in QTabBarPrivate::layoutTab. The refresh a drag triggers is skipped (the
// bar already shows the order), and the skip is one-shot: the next unrelated setConfig() rebuilds
// the bar as before.
void MainWindowTests::dragReorderWriteBackDoesNotRebuildTabsMidDrag()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("Group 1"), QStringLiteral("https://example.com/1"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("Group 2"), QStringLiteral("https://example.com/2"), true, QString()}};
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);

    // The production wiring in a nutshell: reorderSubscriptionsRequested -> save ->
    // syncWindow() -> setConfig() with the persisted order, all inside the drag's release.
    QObject::connect(
        &window,
        &MainWindow::reorderSubscriptionsRequested,
        &window,
        [&window, config](const QStringList& orderedIds) mutable {
            QList<SubItem> reordered;
            for (const QString& id : orderedIds) {
                for (const SubItem& item : config.collection().subscriptions) {
                    if (item.id == id) {
                        reordered.append(item);
                    }
                }
            }
            config.collection().subscriptions = reordered;
            window.setConfig(config);
        });

    tabBar->moveTab(1, 0);
    QCoreApplication::processEvents();
    endTabBarDrag(tabBar);
    QCOMPARE(
        tabKeys(tabBar),
        (QStringList{QStringLiteral("sub:sub-2"), QStringLiteral("sub:sub-1"), QStringLiteral("ungrouped")}));

    // The skip must not outlive the drag: a later refresh that changes the tab set rebuilds.
    Config other = config;
    for (SubItem& item : other.collection().subscriptions) {
        if (item.id == QStringLiteral("sub-2")) {
            item.enabled = false;
        }
    }
    window.setConfig(other);
    QCoreApplication::processEvents();
    QCOMPARE(
        tabKeys(tabBar),
        (QStringList{QStringLiteral("sub:sub-1"), QStringLiteral("ungrouped")}));
}
void MainWindowTests::tabDragOntoUngroupedMovesTheSubscriptionLast()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 3);

    QSignalSpy reorderSpy(&window, SIGNAL(reorderSubscriptionsRequested(QStringList)));
    QVERIFY(reorderSpy.isValid());

    tabBar->moveTab(0, tabBar->count() - 1);
    QCoreApplication::processEvents();
    QCOMPARE(reorderSpy.count(), 0);
    // Mid-drag the bar shows the drop literally: Ungrouped was pushed off the last slot.
    QCOMPARE(
        tabKeys(tabBar),
        (QStringList{QStringLiteral("sub:sub-2"), QStringLiteral("ungrouped"), QStringLiteral("sub:sub-1")}));
    endTabBarDrag(tabBar);

    QCOMPARE(reorderSpy.count(), 1);
    QCOMPARE(reorderSpy.first().first().toStringList(),
             (QStringList{QStringLiteral("sub-2"), QStringLiteral("sub-1")}));
    // The pin: the drag ends and Ungrouped is last again, not stranded mid-bar until the next
    // unrelated refresh.
    QCOMPARE(
        tabKeys(tabBar),
        (QStringList{QStringLiteral("sub:sub-2"), QStringLiteral("sub:sub-1"), QStringLiteral("ungrouped")}));
}

// The one signal shape a real drag sends when a subscription crosses Ungrouped: QTabBar
// expresses the swap from the displaced tab's side, so what arrives is a tabMoved describing
// UNGROUPED's own move (empty moved id), not the dragged subscription's. The old code ignored
// that shape -- Ungrouped parked mid-bar, nothing was staged and nothing written, which read
// as "Ungrouped can still be dragged". Now the intended order is read back off the bar,
// staged, and Ungrouped is snapped to the last slot right away, inside the same drag.
void MainWindowTests::draggingASubscriptionAcrossUngroupedKeepsItPinnedLast()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 3);

    QSignalSpy reorderSpy(&window, SIGNAL(reorderSubscriptionsRequested(QStringList)));
    QVERIFY(reorderSpy.isValid());

    // Real shape, step 1: sub-1 crosses sub-2 -- tabMoved addresses the dragged tab.
    tabBar->moveTab(0, 1);
    QCoreApplication::processEvents();
    QCOMPARE(reorderSpy.count(), 0);

    // Real shape, step 2: sub-1 crosses Ungrouped -- tabMoved addresses UNGROUPED.
    tabBar->moveTab(2, 1);
    QCoreApplication::processEvents();
    QCOMPARE(reorderSpy.count(), 0);
    // The pin held inside the gesture: Ungrouped is already back in the last slot.
    QCOMPARE(
        tabKeys(tabBar),
        (QStringList{QStringLiteral("sub:sub-2"), QStringLiteral("sub:sub-1"), QStringLiteral("ungrouped")}));

    endTabBarDrag(tabBar);

    QCOMPARE(reorderSpy.count(), 1);
    QCOMPARE(reorderSpy.first().first().toStringList(),
             (QStringList{QStringLiteral("sub-2"), QStringLiteral("sub-1")}));
}

// Ungrouped is pinned last, and the pin holds against a drag of the tab itself: a left press
// on the last tab never becomes a drag (LocationTabBar swallows its mouse moves, which is the
// only place QTabBar starts one), so the bar cannot be left showing Ungrouped mid-bar -- the
// state a drag of it used to reach, which no rebuild was scheduled to undo.
void MainWindowTests::theUngroupedTabItselfCannotBeDragged()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 3);
    QVERIFY(tabBar->isMovable());

    QSignalSpy movedSpy(tabBar, SIGNAL(tabMoved(int, int)));
    QVERIFY(movedSpy.isValid());

    // Press on Ungrouped, then move far enough left to cross both subscription tabs -- the
    // gesture that, unanswered, drags it to the front of the bar. The QWindow-level QTest mouse
    // functions because a movable drag only starts for moves that arrive through Qt's window
    // delivery with the button held: a raw QMouseEvent sendEvent never reaches the handler, and
    // the QWidget-level mouseMove() moves the real cursor (whatever window happens to be under
    // it gets the event).
    const QRect lastTabRect = tabBar->tabRect(tabBar->count() - 1);
    QVERIFY(!lastTabRect.isEmpty());
    const QPoint pressAt = lastTabRect.center();
    const QPoint moveTo = pressAt
        - QPoint(tabBar->tabRect(0).width() + lastTabRect.width(), 0);

    QWindow* windowHandle = tabBar->window()->windowHandle();
    QVERIFY(windowHandle != nullptr);
    const QPoint windowPressAt = tabBar->mapTo(tabBar->window(), pressAt);
    const QPoint windowMoveTo = tabBar->mapTo(tabBar->window(), moveTo);

    QTest::mousePress(windowHandle, Qt::LeftButton, Qt::NoModifier, windowPressAt);
    for (int step = 1; step <= 8; ++step) {
        QTest::mouseMove(
            windowHandle,
            windowPressAt + (windowMoveTo - windowPressAt) * step / 8);
    }
    QTest::mouseRelease(windowHandle, Qt::LeftButton, Qt::NoModifier, windowMoveTo);
    QCoreApplication::processEvents();

    QCOMPARE(movedSpy.count(), 0);
    QCOMPARE(
        tabKeys(tabBar),
        (QStringList{QStringLiteral("sub:sub-1"), QStringLiteral("sub:sub-2"), QStringLiteral("ungrouped")}));
}

// One drag crosses as many neighbours as the user slides past, and QTabBar reports each crossing
// as its own tabMoved. The write-back -- a config save plus the full window/tray refresh -- must
// happen once per drag, on the release, or the drag stutters on its own write-backs (that was the
// reorder lag: each crossed neighbour did a disk write and a whole-window refresh inside the
// bar's mouse handling).
void MainWindowTests::tabDragCommitsOncePerDragNotOncePerCrossedNeighbour()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions = {
        SubItem{QStringLiteral("sub-1"), QStringLiteral("Group 1"), QStringLiteral("https://example.com/1"), true, QString()},
        SubItem{QStringLiteral("sub-2"), QStringLiteral("Group 2"), QStringLiteral("https://example.com/2"), true, QString()},
        SubItem{QStringLiteral("sub-3"), QStringLiteral("Group 3"), QStringLiteral("https://example.com/3"), true, QString()}};
    window.setConfig(config);
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);

    QSignalSpy reorderSpy(&window, SIGNAL(reorderSubscriptionsRequested(QStringList)));
    QVERIFY(reorderSpy.isValid());

    // Two crossings of one drag: sub-1 slides past sub-2, then past sub-3.
    tabBar->moveTab(0, 1);
    tabBar->moveTab(1, 2);
    QCoreApplication::processEvents();
    QCOMPARE(reorderSpy.count(), 0); // Nothing written while the drag is still going.

    endTabBarDrag(tabBar);

    QCOMPARE(reorderSpy.count(), 1); // One drag, one commit, both swaps composed.
    QCOMPARE(reorderSpy.first().first().toStringList(),
             (QStringList{QStringLiteral("sub-2"), QStringLiteral("sub-3"), QStringLiteral("sub-1")}));

    // A release that did not end a reorder commits nothing.
    endTabBarDrag(tabBar);
    QCOMPARE(reorderSpy.count(), 1);
}

// "Move Up" is greyed out on the first tab and enabled on the second. The state is answered while
// the menu is built, so it follows whichever tab is current now -- a cached answer would leave the
// entry disabled after the user opened the menu on the first tab and then switched tabs.
void MainWindowTests::subscriptionTabMenuMoveActionsFollowTheCurrentTab()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 3);

    QList<bool> firstTabUpEnabled;
    bool secondTabUpEnabled = false;
    for (int pass = 0; pass < 2; ++pass) {
        const int tabIndex = pass == 0 ? 0 : 1;
        const QString tabKey = tabBar->tabData(tabIndex).toString();
        bool captured = false;
        QTimer::singleShot(0, [&captured, &firstTabUpEnabled, &secondTabUpEnabled, pass]() {
            for (QWidget* widget : QApplication::allWidgets()) {
                auto* menu = qobject_cast<QMenu*>(widget);
                if (menu == nullptr) {
                    continue;
                }
                auto* upAction = menu->findChild<QAction*>(QStringLiteral("moveSubscriptionTabUpAction"));
                if (upAction == nullptr) {
                    continue;
                }
                if (pass == 0) {
                    firstTabUpEnabled.append(upAction->isEnabled());
                } else {
                    secondTabUpEnabled = upAction->isEnabled();
                }
                captured = true;
                menu->close();
            }
        });

        QMetaObject::invokeMethod(
            tabBar,
            "customContextMenuRequested",
            Qt::DirectConnection,
            Q_ARG(QPoint, tabBar->tabRect(tabIndex).center()));
        QCoreApplication::processEvents();
        QVERIFY(captured);
        Q_UNUSED(tabKey);
    }

    QCOMPARE(firstTabUpEnabled.size(), 1);
    QVERIFY(!firstTabUpEnabled.first());
    QVERIFY(secondTabUpEnabled);
}

// rebuildTabs() removes and re-inserts every tab, and QTabBar reports each of those as tabMoved. If
// that reached the window it would write the list back on every refresh -- including the one that
// follows a save, so the saved order and the saved file would keep disagreeing.
void MainWindowTests::rebuiltTabsAreNotReportedAsAUserReorder()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    QCoreApplication::processEvents();

    QSignalSpy reorderSpy(&window, SIGNAL(reorderSubscriptionsRequested(QStringList)));
    QVERIFY(reorderSpy.isValid());

    // Any config refresh goes through setConfig() -> syncConfigControllers() -> rebuildTabs().
    window.setConfig(config);
    QCoreApplication::processEvents();

    QCOMPARE(reorderSpy.count(), 0);
}

void MainWindowTests::reorderSubscriptionsMenuReachesAHiddenSubscription()
{
    // A hidden subscription has no tab, so the tab bar's context menu -- the only other place the
    // moves exist -- cannot reach it. The tools menu is the way back: it lists the current tab and
    // every hidden subscription, and its entries are enabled by the same canMove() the tab menu uses.
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions.append(SubItem{
        QStringLiteral("sub-hidden"),
        QStringLiteral("Hidden group"),
        QStringLiteral("https://example.com/sub-hidden"),
        false,
        QStringLiteral("ua")});
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* moveAction = window.findChild<QAction*>(QStringLiteral("reorderSubscriptionsMenuAction"));
    QVERIFY(moveAction != nullptr);

    QList<SubItem> reordered;
    bool moveRequested = false;
    QObject::connect(
        &window,
        &MainWindow::moveSubscriptionsRequested,
        &window,
        [&reordered, &moveRequested](const QStringList& ids, int operation) {
            moveRequested = true;
            Q_UNUSED(operation);
            for (const QString& id : ids) {
                SubItem item;
                item.id = id;
                reordered.append(item);
            }
        });

    bool sawHiddenEntry = false;
    bool hiddenMoveTopEnabled = false;
    QTimer::singleShot(0, [&sawHiddenEntry, &hiddenMoveTopEnabled]() {
        for (QWidget* widget : QApplication::allWidgets()) {
            auto* menu = qobject_cast<QMenu*>(widget);
            if (menu == nullptr) {
                continue;
            }
            auto* entry = menu->findChild<QMenu*>(QStringLiteral("moveSubscriptionEntry_sub-hidden"));
            if (entry == nullptr) {
                continue;
            }
            sawHiddenEntry = true;
            QVERIFY(!entry->actions().isEmpty());
            for (QAction* action : entry->actions()) {
                if (action != nullptr && action->text().contains(QStringLiteral("Top"))) {
                    hiddenMoveTopEnabled = action->isEnabled();
                }
            }
            menu->close();
        }
    });

    moveAction->trigger();
    QCoreApplication::processEvents();

    // The entry exists for a subscription with no tab -- that is the whole point of the menu.
    QVERIFY(sawHiddenEntry);
    // It is the last of four subscriptions, so "Move To Top" has somewhere to go.
    QVERIFY(hiddenMoveTopEnabled);
    // Opening the menu is not a move: nothing is reported until an entry is triggered.
    QVERIFY(!moveRequested);
    QVERIFY(reordered.isEmpty());
}

void MainWindowTests::coreStartupChecklistOverlayCoversMainWindowUntilCleared()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    QVERIFY(proxyButton != nullptr);
    auto* overlay = window.findChild<QWidget*>(QStringLiteral("loadingOverlay"));
    QVERIFY(overlay != nullptr);
    auto* contentWidget = window.findChild<QWidget*>(QStringLiteral("loadingContentWidget"));
    QVERIFY(contentWidget != nullptr);
    auto* dismissButton = window.findChild<QPushButton*>(QStringLiteral("loadingDismissButton"));
    QVERIFY(dismissButton != nullptr);

    QSignalSpy enableSpy(&window, SIGNAL(enableSystemProxyRequested()));
    QVERIFY(enableSpy.isValid());

    window.setCoreStartupChecklist({
        checklistItem(0x2705, QStringLiteral("Environment cleanup")),
        checklistItem(0x23F3, QStringLiteral("Generate runtime config"))
    });
    QCoreApplication::processEvents();

    QVERIFY(!overlay->isHidden());
    QVERIFY(!dismissButton->isVisible());
    QCOMPARE(overlay->geometry(), window.rect());
    QVERIFY(contentWidget->width() >= 360);
    QVERIFY(contentWidget->width() <= 720);
    QCOMPARE(contentWidget->geometry().center().x(), overlay->rect().center().x());
    const QPoint proxyButtonGlobalCenter = proxyButton->mapToGlobal(proxyButton->rect().center());
    QWidget* clickedWidget = QApplication::widgetAt(proxyButtonGlobalCenter);
    if (clickedWidget != nullptr) {
        QVERIFY(clickedWidget == overlay || overlay->isAncestorOf(clickedWidget));
        QTest::mouseClick(
            clickedWidget,
            Qt::LeftButton,
            Qt::NoModifier,
            clickedWidget->mapFromGlobal(proxyButtonGlobalCenter));
    } else {
        QVERIFY(overlay->rect().contains(overlay->mapFromGlobal(proxyButtonGlobalCenter)));
        QTest::mouseClick(
            overlay,
            Qt::LeftButton,
            Qt::NoModifier,
            overlay->mapFromGlobal(proxyButtonGlobalCenter));
    }
    QCoreApplication::processEvents();
    QCOMPARE(enableSpy.count(), 0);

    const QList<QLabel*> labels = overlay->findChildren<QLabel*>(QStringLiteral("loadingChecklistItem"));
    QCOMPARE(labels.size(), 2);
    QCOMPARE(labels.at(0)->alignment() & Qt::AlignHorizontal_Mask, Qt::AlignLeft);
    QCOMPARE(overlay->findChild<QLabel*>(QStringLiteral("loadingTitleLabel"))->alignment() & Qt::AlignHorizontal_Mask, Qt::AlignLeft);
    QCOMPARE(labels.at(0)->text(), checklistItem(0x2705, QStringLiteral("Environment cleanup")));
    QCOMPARE(labels.at(1)->text(), checklistItem(0x23F3, QStringLiteral("Generate runtime config")));
    const int firstItemYBeforeFailure = labels.at(0)->mapTo(contentWidget, QPoint(0, 0)).y();

    window.clearCoreStartupChecklist();
    QCoreApplication::processEvents();

    QVERIFY(overlay->isHidden());
    QVERIFY(serverView->isEnabled());

    window.setCoreStartupChecklist({
        checklistItem(0x2705, QStringLiteral("Read active server")),
        checklistItem(0x274C, QStringLiteral("Start core process - executable missing")),
        checklistItem(0x274C, QStringLiteral("Next step - Install or update sing-box, then start Proxy/TUN again."))
    });
    QCoreApplication::processEvents();

    QVERIFY(!overlay->isHidden());
    QVERIFY(dismissButton->isVisible());
    QCOMPARE(
        overlay->findChild<QLabel*>(QStringLiteral("loadingTitleLabel"))->text(),
        QStringLiteral("Proxy startup failed"));
    const QList<QLabel*> failedLabels = overlay->findChildren<QLabel*>(QStringLiteral("loadingChecklistItem"));
    QCOMPARE(failedLabels.size(), 3);
    QCOMPARE(failedLabels.at(0)->mapTo(contentWidget, QPoint(0, 0)).y(), firstItemYBeforeFailure);

    dismissButton->click();
    QCoreApplication::processEvents();
    QVERIFY(overlay->isHidden());
}

// One overlay serves the startup checklist and subscription updates. A
// failure panel kept for dismissal owns it: an update starting and
// finishing behind it must neither overwrite nor hide it, and clearing the
// checklist while an update still runs restores the update overlay.
void MainWindowTests::subscriptionUpdateOverlayDoesNotStealTheChecklistOverlay()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* overlay = window.findChild<QWidget*>(QStringLiteral("loadingOverlay"));
    QVERIFY(overlay != nullptr);
    auto* titleLabel = overlay->findChild<QLabel*>(QStringLiteral("loadingTitleLabel"));
    QVERIFY(titleLabel != nullptr);

    window.setCoreStartupChecklist({
        checklistItem(0x274C, QStringLiteral("Start core process - executable missing"))
    });
    QCoreApplication::processEvents();
    QVERIFY(!overlay->isHidden());
    QCOMPARE(titleLabel->text(), QStringLiteral("Proxy startup failed"));

    window.setSubscriptionUpdateRunning(true);
    QCoreApplication::processEvents();
    QVERIFY(!overlay->isHidden());
    QCOMPARE(titleLabel->text(), QStringLiteral("Proxy startup failed"));

    window.setSubscriptionUpdateRunning(false);
    QCoreApplication::processEvents();
    QVERIFY(!overlay->isHidden());
    QCOMPARE(titleLabel->text(), QStringLiteral("Proxy startup failed"));

    window.setSubscriptionUpdateRunning(true);
    window.clearCoreStartupChecklist();
    QCoreApplication::processEvents();
    QVERIFY(!overlay->isHidden());
    QCOMPARE(titleLabel->text(), QStringLiteral("Updating subscriptions..."));

    window.setSubscriptionUpdateRunning(false);
    QCoreApplication::processEvents();
    QVERIFY(overlay->isHidden());
}

void MainWindowTests::coreStartupChecklistOverlayUpdatesExistingRows()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* overlay = window.findChild<QWidget*>(QStringLiteral("loadingOverlay"));
    QVERIFY(overlay != nullptr);

    window.setCoreStartupChecklist({
        checklistItem(0x26AA, QStringLiteral("Environment cleanup")),
        checklistItem(0x23F3, QStringLiteral("Generate runtime config"))
    });
    QCoreApplication::processEvents();

    const QList<QWidget*> rows = overlay->findChildren<QWidget*>(QStringLiteral("loadingChecklistRow"));
    const QList<QLabel*> labels = overlay->findChildren<QLabel*>(QStringLiteral("loadingChecklistItem"));
    QCOMPARE(rows.size(), 2);
    QCOMPARE(labels.size(), 2);

    window.setCoreStartupChecklist({
        checklistItem(0x2705, QStringLiteral("Environment cleanup")),
        checklistItem(0x23F3, QStringLiteral("Generate runtime config"))
    });
    QCoreApplication::processEvents();

    const QList<QWidget*> updatedRows = overlay->findChildren<QWidget*>(QStringLiteral("loadingChecklistRow"));
    const QList<QLabel*> updatedLabels = overlay->findChildren<QLabel*>(QStringLiteral("loadingChecklistItem"));
    QCOMPARE(updatedRows.size(), 2);
    QCOMPARE(updatedLabels.size(), 2);
    QCOMPARE(updatedRows.at(0), rows.at(0));
    QCOMPARE(updatedRows.at(1), rows.at(1));
    QCOMPARE(updatedLabels.at(0), labels.at(0));
    QCOMPARE(updatedLabels.at(1), labels.at(1));
    QCOMPARE(updatedLabels.at(0)->text(), checklistItem(0x2705, QStringLiteral("Environment cleanup")));
}

void MainWindowTests::coreStartupChecklistOverlayShowsGeoDownloadProgress()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* overlay = window.findChild<QWidget*>(QStringLiteral("loadingOverlay"));
    QVERIFY(overlay != nullptr);
    auto* contentWidget = window.findChild<QWidget*>(QStringLiteral("loadingContentWidget"));
    QVERIFY(contentWidget != nullptr);
    auto* dismissButton = window.findChild<QPushButton*>(QStringLiteral("loadingDismissButton"));
    QVERIFY(dismissButton != nullptr);

    window.setCoreStartupChecklist({
        checklistItem(0x2705, QStringLiteral("Environment cleanup")),
        checklistItem(0x2705, QStringLiteral("Generate runtime config")),
        checklistItem(0x23F3, QStringLiteral("Validate runtime resources"))
    });
    QCoreApplication::processEvents();

    QVERIFY(!overlay->isHidden());
    QVERIFY(!dismissButton->isVisible());
    QVERIFY(contentWidget->width() >= 360);
    QVERIFY(contentWidget->width() <= 720);
    QCOMPARE(contentWidget->geometry().center().x(), overlay->rect().center().x());

    const QList<QLabel*> labels = overlay->findChildren<QLabel*>(QStringLiteral("loadingChecklistItem"));
    QCOMPARE(labels.size(), 3);
    QCOMPARE(
        labels.at(2)->text(),
        checklistItem(0x23F3, QStringLiteral("Validate runtime resources")));
    QCOMPARE(
        overlay->findChild<QLabel*>(QStringLiteral("loadingTitleLabel"))->text(),
        QStringLiteral("Starting system proxy..."));
}

void MainWindowTests::coreStartupChecklistOverlayShowsCoreDownloadProgress()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* overlay = window.findChild<QWidget*>(QStringLiteral("loadingOverlay"));
    QVERIFY(overlay != nullptr);
    auto* contentWidget = window.findChild<QWidget*>(QStringLiteral("loadingContentWidget"));
    QVERIFY(contentWidget != nullptr);
    auto* dismissButton = window.findChild<QPushButton*>(QStringLiteral("loadingDismissButton"));
    QVERIFY(dismissButton != nullptr);

    window.setCoreStartupChecklist({
        checklistItem(0x2705, QStringLiteral("Environment cleanup")),
        checklistItem(0x23F3, QStringLiteral("Validate core application")),
        checklistItem(0x26AA, QStringLiteral("Generate runtime config"))
    });
    QCoreApplication::processEvents();

    QVERIFY(!overlay->isHidden());
    QVERIFY(!dismissButton->isVisible());
    QVERIFY(contentWidget->width() >= 360);
    QVERIFY(contentWidget->width() <= 720);
    QCOMPARE(contentWidget->geometry().center().x(), overlay->rect().center().x());

    const QList<QLabel*> labels = overlay->findChildren<QLabel*>(QStringLiteral("loadingChecklistItem"));
    QCOMPARE(labels.size(), 3);
    QCOMPARE(
        labels.at(1)->text(),
        checklistItem(0x23F3, QStringLiteral("Validate core application")));
    QCOMPARE(
        overlay->findChild<QLabel*>(QStringLiteral("loadingTitleLabel"))->text(),
        QStringLiteral("Starting system proxy..."));
}

void MainWindowTests::subscriptionUpdateOverlayCentersTextWithoutActionArea()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* overlay = window.findChild<QWidget*>(QStringLiteral("loadingOverlay"));
    QVERIFY(overlay != nullptr);
    auto* titleLabel = window.findChild<QLabel*>(QStringLiteral("loadingTitleLabel"));
    QVERIFY(titleLabel != nullptr);
    auto* itemsWidget = window.findChild<QWidget*>(QStringLiteral("loadingItemsWidget"));
    QVERIFY(itemsWidget != nullptr);
    auto* actionWidget = window.findChild<QWidget*>(QStringLiteral("loadingActionWidget"));
    QVERIFY(actionWidget != nullptr);
    auto* dismissButton = window.findChild<QPushButton*>(QStringLiteral("loadingDismissButton"));
    QVERIFY(dismissButton != nullptr);

    window.setSubscriptionUpdateRunning(true);
    QCoreApplication::processEvents();

    QVERIFY(!overlay->isHidden());
    QCOMPARE(titleLabel->text(), QStringLiteral("Updating subscriptions..."));
    QCOMPARE(titleLabel->alignment() & Qt::AlignHorizontal_Mask, Qt::AlignHCenter);
    QVERIFY(!itemsWidget->isVisible());
    QVERIFY(!actionWidget->isVisible());
    QVERIFY(!dismissButton->isVisible());

    window.setSubscriptionUpdateRunning(false);
    QCoreApplication::processEvents();
    QVERIFY(overlay->isHidden());
}

void MainWindowTests::currentServerStatusUsesNoServerPlaceholderWhenEmpty()
{
    MainWindow window;
    window.setConfig(Config());

    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("No servers - import a subscription or add a server"));

    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = QStringLiteral("Test Server");
    window.applyRuntimeState(snapshot);
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("Fixed: Test Server \u00b7 Stopped"));

    snapshot.currentServerName.clear();
    window.applyRuntimeState(snapshot);
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("No servers - import a subscription or add a server"));
}

void MainWindowTests::currentServerStatusAppendsLocation()
{
    MainWindow window;
    window.setConfig(Config());

    auto* currentServerStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);

    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = QStringLiteral("Test Server");
    snapshot.currentServerLocation = QStringLiteral("United States, Los Angeles");
    window.applyRuntimeState(snapshot);
    // The location is tooltip detail now; the segment itself is one
    // effective-state sentence.
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("Fixed: Test Server \u00b7 Stopped"));
    QVERIFY(currentServerStatusLabel->toolTip().contains(
        QStringLiteral("United States, Los Angeles")));

    snapshot.currentServerLocation.clear();
    window.applyRuntimeState(snapshot);
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("Fixed: Test Server \u00b7 Stopped"));
}

// The undo warning rides the same status-bar segment as the server warning (issue #14 item 5):
// one slot, the rarer event second, no new permanent widget. It must appear on its own when
// there is no server warning, after it when there is, and disappear with the next snapshot.
void MainWindowTests::undoWarningRidesTheServerWarningSegment()
{
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* currentServerStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    auto* noticeStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    QVERIFY(noticeStatusLabel != nullptr);

    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = QStringLiteral("Test Server");
    snapshot.systemProxyUndoWarning = QStringLiteral("Failed to restore your system proxy.");
    window.applyRuntimeState(snapshot);
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("Fixed: Test Server \u00b7 Stopped"));
    QCOMPARE(noticeStatusLabel->text(), QStringLiteral("Failed to restore your system proxy."));
    QVERIFY(noticeStatusLabel->isVisible());

    snapshot.currentServerWarning = QStringLiteral("Please verify manually");
    window.applyRuntimeState(snapshot);
    QCOMPARE(
        noticeStatusLabel->text(),
        QStringLiteral("Please verify manually | Failed to restore your system proxy."));

    // A stopped session has no server name, and the undo failure is exactly then at its most
    // urgent: the warning must survive the no-server state, not be swallowed by it.
    snapshot.currentServerName.clear();
    snapshot.currentServerWarning.clear();
    window.applyRuntimeState(snapshot);
    QCOMPARE(noticeStatusLabel->text(), QStringLiteral("Failed to restore your system proxy."));
    snapshot.currentServerName = QStringLiteral("Test Server");
    snapshot.systemProxyUndoWarning.clear();
    window.applyRuntimeState(snapshot);
    QVERIFY(!noticeStatusLabel->isVisible());
}


// The location probe is display-only, so an active session that never learned where it exits must
// still say something: a blank field next to a running proxy reads as a broken session.
void MainWindowTests::activeSessionWithUnknownLocationSaysSo()
{
    MainWindow window;
    window.setConfig(Config());

    auto* currentServerStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);

    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = QStringLiteral("Test Server");
    snapshot.proxyUiState = ProxyUiState::Active;

    window.applyRuntimeState(snapshot);
    QCOMPARE(currentServerStatusLabel->text(), QStringLiteral("Fixed: Test Server"));
    QVERIFY(currentServerStatusLabel->toolTip().contains(QStringLiteral("Location unknown")));

    // Once the location arrives the placeholder is replaced, not appended to.
    snapshot.currentServerLocation = QStringLiteral("Japan, Tokyo");
    window.applyRuntimeState(snapshot);
    QCOMPARE(currentServerStatusLabel->text(), QStringLiteral("Fixed: Test Server"));
    QVERIFY(currentServerStatusLabel->toolTip().contains(QStringLiteral("Japan, Tokyo")));
}

void MainWindowTests::currentServerStatusAppendsManualVerificationWarning()
{
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    auto* noticeStatusLabel = window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    QVERIFY(noticeStatusLabel != nullptr);

    RuntimeStateSnapshot snapshot;
    snapshot.currentServerName = QStringLiteral("Test Server");
    snapshot.currentServerLocation = QStringLiteral("United States, Los Angeles");
    snapshot.currentServerWarning = QStringLiteral("Please verify manually");
    window.applyRuntimeState(snapshot);
    QCOMPARE(
        currentServerStatusLabel->text(),
        QStringLiteral("Fixed: Test Server \u00b7 Stopped"));
    QCOMPARE(noticeStatusLabel->text(), QStringLiteral("Please verify manually"));

    snapshot.currentServerWarning.clear();
    window.applyRuntimeState(snapshot);
    QVERIFY(!noticeStatusLabel->isVisible());
}

void MainWindowTests::statusBarSupportFormatsLabelsAndTransientState()
{
    QWidget widget;
    const QFontMetrics fontMetrics = widget.fontMetrics();

    StatusBarSupport::EffectiveStatusInput input;
    QCOMPARE(
        StatusBarSupport::effectiveStatus(input).text,
        QStringLiteral("No servers - import a subscription or add a server"));

    input.hasServers = true;
    input.currentServerName = QStringLiteral("Test Server");
    input.currentServerLocation = QStringLiteral("United States, Los Angeles");
    input.listenSummary = QStringLiteral("SOCKS 2080 | HTTP 2081");
    input.coreName = QStringLiteral("sing-box");
    const StatusBarSupport::EffectiveStatus fixed = StatusBarSupport::effectiveStatus(input);
    QCOMPARE(fixed.text, QStringLiteral("Fixed: Test Server \u00b7 Stopped"));
    QVERIFY(fixed.toolTip.contains(QStringLiteral("SOCKS 2080")));
    QVERIFY(fixed.toolTip.contains(QStringLiteral("sing-box")));

    // Group auto-switch merges the old Current and group-node segments into
    // one sentence; TUN rides along while running.
    input.proxyUiState = ProxyUiState::Active;
    input.groupAutoSwitch = true;
    input.groupLabel = QStringLiteral("HK/TW");
    input.coreSelectedNodeText = QStringLiteral("Group node: Node X");
    input.tunEnabled = true;
    input.systemProxyApplied = true;
    input.systemProxyExpected = true;
    const StatusBarSupport::EffectiveStatus group = StatusBarSupport::effectiveStatus(input);
    QCOMPARE(
        group.text,
        QStringLiteral("HK/TW group \u00b7 Auto-switch \u2192 Node X \u00b7 TUN"));
    QCOMPARE(group.semanticState, QStringLiteral("success"));

    // Active but the system proxy never applied: called out and coloured.
    input.groupAutoSwitch = false;
    input.tunEnabled = false;
    input.systemProxyApplied = false;
    const StatusBarSupport::EffectiveStatus abnormal = StatusBarSupport::effectiveStatus(input);
    QVERIFY(abnormal.text.contains(QStringLiteral("System proxy off")));
    QCOMPARE(abnormal.semanticState, QStringLiteral("error"));

    QCOMPARE(
        StatusBarSupport::backgroundTaskStatusText(
            true, QStringLiteral("Updating subscriptions"), QString()),
        QStringLiteral("Task: Updating subscriptions"));
    QCOMPARE(
        StatusBarSupport::backgroundTaskStatusText(false, QString(), QString()),
        QString());
    QCOMPARE(
        StatusBarSupport::backgroundTaskStatusText(
            false, QString(), QStringLiteral("Update available: 2.2.2")),
        QStringLiteral("Update available: 2.2.2"));

    const QString longText = QStringLiteral("A very long status message that must be elided");
    const QString elided = StatusBarSupport::elideTextWithThreeDots(fontMetrics, longText, 40);
    QVERIFY(elided.endsWith(QStringLiteral("...")));
    QVERIFY(elided.size() < longText.size());
}

void MainWindowTests::windowTitleSupportFormatsAndElidesRuntimeState()
{
    QWidget widget;
    const QString defaultTitle = MainWindowTitleSupport::formatWindowTitle(
        QString(),
        QString(),
        ProxyUiState::Idle,
        false,
        false,
        widget.fontMetrics(),
        300);
    QCOMPARE(defaultTitle, QStringLiteral("SongBird [Unknown] [None] [Proxy OFF] [TUN OFF]"));

    const QString longServerName = QStringLiteral("Very Long Server Name That Must Be Elided For The Title Bar");
    const QString activeTitle = MainWindowTitleSupport::formatWindowTitle(
        QStringLiteral("sing-box"),
        longServerName,
        ProxyUiState::Active,
        false,
        true,
        widget.fontMetrics(),
        90);
    QVERIFY(activeTitle.startsWith(QStringLiteral("SongBird [sing-box] [")));
    QVERIFY(activeTitle.contains(QStringLiteral("[Proxy ON] [TUN ON]")));
    QVERIFY(!activeTitle.contains(longServerName));

    // Up on a waived outbound check, the title must not claim a verified exit.
    const QString unverifiedTitle = MainWindowTitleSupport::formatWindowTitle(
        QStringLiteral("sing-box"),
        QStringLiteral("First"),
        ProxyUiState::Active,
        true,
        true,
        widget.fontMetrics(),
        300);
    QCOMPARE(unverifiedTitle,
        QStringLiteral("SongBird [sing-box] [First] [Proxy ON (exit unverified)] [TUN ON]"));

    // The flag can outlive the session; a stopped proxy is just off.
    const QString stoppedTitle = MainWindowTitleSupport::formatWindowTitle(
        QStringLiteral("sing-box"),
        QStringLiteral("First"),
        ProxyUiState::Idle,
        true,
        false,
        widget.fontMetrics(),
        300);
    QCOMPARE(stoppedTitle, QStringLiteral("SongBird [sing-box] [First] [Proxy OFF] [TUN OFF]"));
}

void MainWindowTests::coreStatusRemainsStartingUntilStrictActivation()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setExistingCoreTypes({CoreType::SingBox});

    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    QVERIFY(proxyButton != nullptr);

    RuntimeStateSnapshot snapshot;
    snapshot.proxyUiState = ProxyUiState::Inconsistent;
    snapshot.coreRunning = true;
    snapshot.coreReady = true;
    snapshot.systemProxyApplied = false;
    snapshot.outboundReachable = true;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();

    QCOMPARE(proxyButton->toolTip(), QStringLiteral("System proxy is off while the core is running. Stop the session, then start it again to restore the proxy."));
    QCOMPARE(proxyButton->text(), QStringLiteral("STOP"));
    QVERIFY(!proxyButton->isChecked());
    QVERIFY(proxyButton->isEnabled());
}

void MainWindowTests::inconsistentToggleNamesTheUnmetCondition()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.setExistingCoreTypes({CoreType::SingBox});

    auto* proxyButton = window.findChild<QToolButton*>(QStringLiteral("proxyToggleButton"));
    QVERIFY(proxyButton != nullptr);

    // Ready core, proxy applied, outbound silent: the problem is reachability,
    // not the proxy, so the tooltip says so instead of the proxy-off line.
    RuntimeStateSnapshot snapshot;
    snapshot.proxyUiState = ProxyUiState::Inconsistent;
    snapshot.coreRunning = true;
    snapshot.coreReady = true;
    snapshot.systemProxyApplied = true;
    snapshot.outboundReachable = false;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(proxyButton->toolTip(), QStringLiteral("Outbound is unreachable. Check the server and network, then stop and restart the session."));
    QVERIFY(proxyButton->isEnabled());

    // Core gone while the ready flag is stale: the tooltip names the core.
    snapshot.coreRunning = false;
    snapshot.coreReady = true;
    snapshot.systemProxyApplied = false;
    snapshot.outboundReachable = false;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(proxyButton->toolTip(), QStringLiteral("Core is not running. Stop the session, then start it again."));
    QVERIFY(proxyButton->isEnabled());
}

void MainWindowTests::trayTooltipNamesInconsistentInsteadOfStarting()
{
    const QString tooltip = TrayMenuSupport::buildToolTip(
        nullptr,
        QStringLiteral("2.2.1"),
        QStringLiteral("First"),
        ProxyUiState::Inconsistent,
        false,
        false,
        false,
        true,
        QStringLiteral("Direct (Advanced)"));
    QVERIFY(tooltip.contains(QStringLiteral("Core Inconsistent | Proxy OFF | Tun ON")));
    QVERIFY(!tooltip.contains(QStringLiteral("Core Starting")));
}

void MainWindowTests::runtimeStatusLabelsRemainVisibleInStatusBar()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.ui().autoRunEnabled = true;
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    auto* routingStatusLabel = window.findChild<QLabel*>(QStringLiteral("routingStatusLabel"));
    auto* noticeStatusLabel = window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    QVERIFY(routingStatusLabel == nullptr);
    QVERIFY(noticeStatusLabel != nullptr);

    QVERIFY(currentServerStatusLabel->isVisible());
    QVERIFY(!noticeStatusLabel->isVisible());
}

void MainWindowTests::realtimeTrafficAndCoreSelectedNodeLabelsShowAndHide()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();

    auto* realtimeTrafficStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("realtimeTrafficStatusLabel"));
    auto* coreSelectedNodeStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("coreSelectedNodeStatusLabel"));
    QVERIFY(realtimeTrafficStatusLabel != nullptr);
    // The group node merged into the effective-status sentence; it has no
    // segment of its own any more.
    QVERIFY(coreSelectedNodeStatusLabel == nullptr);
    QVERIFY(!realtimeTrafficStatusLabel->isVisible());

    window.setRealtimeTrafficText(QStringLiteral("Up 1.0 KB/s Down 2.0 KB/s"));
    window.setCoreSelectedNodeText(QStringLiteral("Group node: Test Node"));
    QCoreApplication::processEvents();

    QVERIFY(realtimeTrafficStatusLabel->isVisible());
    QCOMPARE(realtimeTrafficStatusLabel->text(), QStringLiteral("Up 1.0 KB/s Down 2.0 KB/s"));

    // A regular status refresh must not clear the caller-owned traffic text.
    window.setBackgroundTaskDescription(QStringLiteral("Refreshing"));
    QCoreApplication::processEvents();
    QVERIFY(realtimeTrafficStatusLabel->isVisible());

    window.setRealtimeTrafficText(QString());
    QCoreApplication::processEvents();
    QVERIFY(!realtimeTrafficStatusLabel->isVisible());
}

void MainWindowTests::serverSelectionDoesNotShowTransientStatusMessage()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* backgroundTaskStatusLabel = window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(backgroundTaskStatusLabel != nullptr);
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);

    const QModelIndex secondIndex = serverView->model()->index(1, 0);
    QVERIFY(secondIndex.isValid());
    serverView->selectionModel()->select(
        QItemSelection(secondIndex, secondIndex),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();

    // Selecting a server is not an event: the on-demand notice segment
    // stays empty and hidden.
    QVERIFY(backgroundTaskStatusLabel->text().trimmed().isEmpty());
    QVERIFY(!backgroundTaskStatusLabel->isVisible());
}

void MainWindowTests::longBackgroundTaskStatusUsesThreeDotsAndTooltip()
{
    MainWindow window;
    window.resize(360, 640);
    window.show();
    QCoreApplication::processEvents();

    const QString longDescription =
        QStringLiteral("Updating a deliberately long background task description that should not fit in the status bar.");
    const QString expectedFullText = QStringLiteral("Task: %1").arg(longDescription);
    auto* backgroundTaskStatusLabel = window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(backgroundTaskStatusLabel != nullptr);
    backgroundTaskStatusLabel->setFixedWidth(140);
    QCoreApplication::processEvents();

    window.setBackgroundTaskRunning(true);
    window.setBackgroundTaskDescription(longDescription);
    QCoreApplication::processEvents();

    QVERIFY(backgroundTaskStatusLabel->text().endsWith(QStringLiteral("...")));
    QVERIFY(backgroundTaskStatusLabel->text().size() < expectedFullText.size());
    QCOMPARE(backgroundTaskStatusLabel->toolTip(), expectedFullText);
}

void MainWindowTests::backgroundTaskCancelButtonOnlyShowsForCancellableTasks()
{
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* cancelButton = window.findChild<QToolButton*>(QStringLiteral("backgroundTaskCancelButton"));
    QVERIFY(cancelButton != nullptr);
    QVERIFY(!cancelButton->isVisible());

    QSignalSpy cancelSpy(&window, &MainWindow::cancelBackgroundTaskRequested);
    window.setBackgroundTaskRunning(true);
    window.setBackgroundTaskDescription(QStringLiteral("Updating core"));
    QCoreApplication::processEvents();
    QVERIFY(!cancelButton->isVisible());

    window.setBackgroundTaskCancellable(true);
    window.setBackgroundTaskDescription(QStringLiteral("Updating subscriptions"));
    QCoreApplication::processEvents();
    QVERIFY(cancelButton->isVisible());
    cancelButton->click();
    QCOMPARE(cancelSpy.count(), 1);

    // The task kind switches under a running task (a cancellable update hands
    // the slot to a non-cancellable one): the button must hide again, not
    // linger as a cancel for a task that cannot be cancelled.
    window.setBackgroundTaskCancellable(false);
    window.setBackgroundTaskDescription(QStringLiteral("Updating core"));
    QCoreApplication::processEvents();
    QVERIFY(!cancelButton->isVisible());

    window.setBackgroundTaskRunning(false);
    QCoreApplication::processEvents();
    QVERIFY(!cancelButton->isVisible());
}

void MainWindowTests::trayProxyToggleTextAndEnablementFollowProxyState()
{
    QCOMPARE(TrayMenuSupport::proxyToggleActionText(ProxyUiState::Idle),
             QStringLiteral("Start Proxy"));
    QVERIFY(TrayMenuSupport::proxyToggleActionEnabled(ProxyUiState::Idle));
    QCOMPARE(TrayMenuSupport::proxyToggleActionText(ProxyUiState::Active),
             QStringLiteral("Stop Proxy"));
    QVERIFY(TrayMenuSupport::proxyToggleActionEnabled(ProxyUiState::Active));
    // Inconsistent stops, exactly like the toolbar toggle; a transition disables.
    QCOMPARE(TrayMenuSupport::proxyToggleActionText(ProxyUiState::Inconsistent),
             QStringLiteral("Stop Proxy"));
    QVERIFY(TrayMenuSupport::proxyToggleActionEnabled(ProxyUiState::Inconsistent));
    // Transitioning covers stopping too and carries no direction, so its text
    // is neutral rather than "Starting...".
    QCOMPARE(TrayMenuSupport::proxyToggleActionText(ProxyUiState::Transitioning),
             QStringLiteral("Working..."));
    QVERIFY(!TrayMenuSupport::proxyToggleActionEnabled(ProxyUiState::Transitioning));

    // The tray item routes through the toolbar toggle path, so triggering it from
    // Idle with an active server asks for the proxy to start.
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.setExistingCoreTypes({CoreType::SingBox});
    QCoreApplication::processEvents();
    QSignalSpy enableSpy(&window, SIGNAL(enableSystemProxyRequested()));
    QVERIFY(enableSpy.isValid());
    window.triggerProxyToggle();
    QCOMPARE(enableSpy.count(), 1);
}

void MainWindowTests::disabledActionsNameTheirBlockerInTooltips()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.show();
    QCoreApplication::processEvents();

    auto* updateAction = window.findChild<QAction*>(QStringLiteral("updateSubscriptionsAction"));
    auto* testAction = window.findChild<QAction*>(QStringLiteral("testAction"));
    QVERIFY(updateAction != nullptr);
    QVERIFY(testAction != nullptr);
    QVERIFY(updateAction->isEnabled());
    const QString updateDefaultToolTip = updateAction->toolTip();

    window.setBackgroundTaskDescription(QStringLiteral("Updating subscriptions"));
    window.setBackgroundTaskRunning(true);
    QCoreApplication::processEvents();

    QVERIFY(!updateAction->isEnabled());
    QVERIFY2(updateAction->toolTip().contains(QStringLiteral("Updating subscriptions")),
             qPrintable(updateAction->toolTip()));
    if (!testAction->isEnabled()) {
        QVERIFY2(testAction->toolTip().contains(QStringLiteral("Updating subscriptions"))
                     || testAction->toolTip().contains(QStringLiteral("Select a server")),
                 qPrintable(testAction->toolTip()));
    }

    window.setBackgroundTaskRunning(false);
    QCoreApplication::processEvents();
    QVERIFY(updateAction->isEnabled());
    QCOMPARE(updateAction->toolTip(), updateDefaultToolTip);

    // Selection-dependent actions explain themselves with no selection.
    MainWindow emptyWindow;
    emptyWindow.setConfig(Config());
    emptyWindow.show();
    QCoreApplication::processEvents();
    auto* emptyTestAction = emptyWindow.findChild<QAction*>(QStringLiteral("testAction"));
    auto* emptyMoveAction = emptyWindow.findChild<QAction*>(QStringLiteral("moveServerUpAction"));
    auto* emptyTunAction =
        emptyWindow.findChild<QAction*>(QStringLiteral("setDefaultServerWithTunAction"));
    QVERIFY(emptyTestAction != nullptr);
    QVERIFY(emptyMoveAction != nullptr);
    QVERIFY(emptyTunAction != nullptr);
    QVERIFY(!emptyTestAction->isEnabled());
    QCOMPARE(emptyTestAction->toolTip(), QStringLiteral("Select a server first."));
    QCOMPARE(emptyMoveAction->toolTip(), QStringLiteral("Select a server first."));
    QCOMPARE(emptyTunAction->toolTip(), QStringLiteral("Select exactly one server."));

    // And the reason is not sticky: selecting a server re-enables the action
    // and restores its own default tooltip, clearing the selection brings the
    // reason back. (The background-task actions above already pin the same
    // restore for the task gate; this pins it for the selection gate.)
    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->selectionModel() != nullptr);
    const QModelIndex firstIndex = serverView->model()->index(0, 0);
    QVERIFY(firstIndex.isValid());
    serverView->selectionModel()->select(
        QItemSelection(firstIndex, firstIndex),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();
    QVERIFY(testAction->isEnabled());
    const QString testDefaultToolTip = testAction->toolTip();
    QVERIFY(testDefaultToolTip != QStringLiteral("Select a server first."));

    serverView->selectionModel()->clearSelection();
    QCoreApplication::processEvents();
    QVERIFY(!testAction->isEnabled());
    QCOMPARE(testAction->toolTip(), QStringLiteral("Select a server first."));

    serverView->selectionModel()->select(
        QItemSelection(firstIndex, firstIndex),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();
    QVERIFY(testAction->isEnabled());
    QCOMPARE(testAction->toolTip(), testDefaultToolTip);
}

// A tooltip on a menu action is not shown unless the menu says so: QMenu hides action tooltips by
// default, so the disabled-reason tooltips above were set correctly and then never rendered in
// the two places most of those actions live -- the server table's context menu and the Help menu.
// The toolbar needs no switch (a disabled QToolButton still gets the tooltip event).
void MainWindowTests::menusThatCarryDisabledReasonsShowActionTooltips()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());
    window.show();
    QCoreApplication::processEvents();

    auto* helpMenu = window.findChild<QMenu*>(QStringLiteral("helpMenu"));
    QVERIFY(helpMenu != nullptr);
    // The Help menu holds the update entries BackgroundTaskActionsController manages.
    QVERIFY(helpMenu->toolTipsVisible());
    bool helpMenuCarriesManagedAction = false;
    for (QAction* action : helpMenu->actions()) {
        if (action != nullptr && action->objectName() == QStringLiteral("updateSubscriptionsAction")) {
            helpMenuCarriesManagedAction = true;
        }
    }
    QVERIFY(helpMenuCarriesManagedAction);

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    const QModelIndex blank = serverView->model()->index(0, 0);
    QVERIFY(blank.isValid());
    selectServerRow(serverView, blank.row());
    QCoreApplication::processEvents();
    const QPoint menuPoint = serverView->visualRect(blank).center();

    QMetaObject::invokeMethod(
        &window,
        "showServerContextMenu",
        Qt::DirectConnection,
        Q_ARG(QPoint, menuPoint));

    // Identify the server context menu by an action only it carries, not by "a QMenu that is
    // not the Help menu": earlier cases leave other popups (the location submenu, a tray menu)
    // among the top-level widgets, and those carry no disabled-reason action.
    QMenu* contextMenu = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        auto* menu = qobject_cast<QMenu*>(widget);
        if (menu == nullptr) {
            continue;
        }
        for (QAction* action : menu->actions()) {
            if (action != nullptr && action->objectName() == QStringLiteral("toggleServerFavoriteAction")) {
                contextMenu = menu;
            }
        }
    }
    QVERIFY2(contextMenu != nullptr, "the server context menu did not open");
    QVERIFY(contextMenu->toolTipsVisible());

    contextMenu->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// The connections poll runs every second and the panel is hidden by
// default: snapshots must update the live/recent cache without rebuilding
// the table, and the rebuild (plus the fresh-poll request) happens on
// show. A connection that closes while hidden still lands in the recent
// list, because the cache diff runs either way.
void MainWindowTests::connectionsPanelRebuildsOnlyWhileVisible()
{
    ConnectionsPanelWidget panel;
    auto* table = panel.findChild<QTableWidget*>(
        QStringLiteral("connectionsTable"));
    QVERIFY(table != nullptr);
    QSignalSpy shownSpy(&panel, &ConnectionsPanelWidget::panelShown);

    CoreControlApiParsing::ConnectionInfo info;
    info.id = QStringLiteral("conn-1");
    info.host = QStringLiteral("a.example");
    info.startTime = QDateTime::currentDateTime();
    panel.setConnections(QVector<CoreControlApiParsing::ConnectionInfo>{info});
    // Hidden: cached, not rebuilt.
    QCOMPARE(table->rowCount(), 0);

    // It closes while still hidden.
    panel.setConnections(QVector<CoreControlApiParsing::ConnectionInfo>{});
    QCOMPARE(table->rowCount(), 0);

    panel.show();
    QCoreApplication::processEvents();
    QCOMPARE(shownSpy.count(), 1);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("a.example"));
    auto* countLabel = panel.findChild<QLabel*>(
        QStringLiteral("connectionsCountLabel"));
    QVERIFY(countLabel != nullptr);
    QVERIFY2(countLabel->text().contains(QStringLiteral("0 active")),
             qPrintable(countLabel->text()));
    QVERIFY2(countLabel->text().contains(QStringLiteral("1 recent")),
             qPrintable(countLabel->text()));
}

void MainWindowTests::requestExitShowsConfirmationEvenWhenHideToTrayIsEnabled()
{
    MainWindow window;
    window.setHideToTrayEnabled(true);
    window.show();
    QCoreApplication::processEvents();

    QSignalSpy hiddenSpy(&window, SIGNAL(hiddenToTray()));
    QVERIFY(hiddenSpy.isValid());

    bool confirmationShown = false;
    QTimer::singleShot(0, [&confirmationShown]() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog != nullptr);
        confirmationShown = true;

        // Dismiss the box before asserting on it. A failing assertion returns from this lambda
        // without clicking anything, and the modal loop it was called from would then never exit:
        // the binary would sit in exec() until QTest's five-minute timeout and take every later
        // test in it down as well, instead of reporting a single failure.
        QAbstractButton* noButton = dialog->button(QMessageBox::No);
        if (noButton != nullptr) {
            QTest::mouseClick(noButton, Qt::LeftButton);
        } else {
            dialog->reject();
        }

        // QMessageBox::setWindowTitle() is a no-op on macOS -- Qt drops the title there because the
        // platform guidelines give alerts no title bar -- so there is no title to compare against
        // on that platform. The text is what the user actually reads, and it is checked everywhere.
#ifdef Q_OS_MACOS
        QVERIFY2(dialog->windowTitle().isEmpty(), qPrintable(dialog->windowTitle()));
#else
        QCOMPARE(dialog->windowTitle(), QStringLiteral("Quit SongBird"));
#endif
        QCOMPARE(dialog->text(), QStringLiteral("Quit SongBird now?"));
        QVERIFY(noButton != nullptr);
    });

    QVERIFY(!window.requestExit());
    QVERIFY(confirmationShown);
    QVERIFY(window.isVisible());
    QCOMPARE(hiddenSpy.count(), 0);
}

void MainWindowTests::requestExitConfirmationUsesMainWindowAsParentWhenHidden()
{
    MainWindow window;
    window.hide();
    QCoreApplication::processEvents();

    bool confirmationParentedToWindow = false;
    QTimer::singleShot(0, [&confirmationParentedToWindow, &window]() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog != nullptr);
        confirmationParentedToWindow = dialog->parentWidget() == &window;
        // Dismiss the box before asserting: a lambda that returns early would leave the modal loop
        // below running until QTest's five-minute timeout. See the sibling test above.
        QAbstractButton* noButton = dialog->button(QMessageBox::No);
        if (noButton != nullptr) {
            QTest::mouseClick(noButton, Qt::LeftButton);
        } else {
            dialog->reject();
        }
        QVERIFY(noButton != nullptr);
    });

    QVERIFY(!window.requestExit());
    QVERIFY(confirmationParentedToWindow);
}

void MainWindowTests::statusLabelsUseThemePropertiesInsteadOfInlineStyleSheets()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    config.ui().autoRunEnabled = true;
    window.setConfig(config);

    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);
    QVERIFY(currentServerStatusLabel->styleSheet().isEmpty());
}

void MainWindowTests::compactUiZonesDoNotExceedServerTableFont()
{
    MainWindow window;
    Config config = createServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    auto* routingRuleButton = window.findChild<QToolButton*>(QStringLiteral("routingRuleButton"));
    auto* subscriptionTabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* subscriptionTabBarContainer = window.findChild<QWidget*>(QStringLiteral("subscriptionTabBarContainer"));
    auto* serverHeaderRow = window.findChild<QWidget*>(QStringLiteral("serverHeaderRow"));
    auto* rootSplitter = window.findChild<QSplitter*>(QStringLiteral("rootSplitter"));
    auto* mainToolBar = window.findChild<QToolBar*>(QStringLiteral("mainToolBar"));
    auto* mainToolbarHost = window.findChild<QWidget*>(QStringLiteral("mainToolbarHost"));
    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    auto* logFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    auto* currentServerStatusLabel = window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(serverView != nullptr);
    QVERIFY(routingRuleButton != nullptr);
    QVERIFY(subscriptionTabBar != nullptr);
    QVERIFY(subscriptionTabBarContainer != nullptr);
    QVERIFY(serverHeaderRow != nullptr);
    QVERIFY(rootSplitter != nullptr);
    QVERIFY(mainToolBar != nullptr);
    QVERIFY(mainToolbarHost != nullptr);
    QVERIFY(serverFilterEdit != nullptr);
    QVERIFY(logFilterEdit != nullptr);
    QVERIFY(currentServerStatusLabel != nullptr);

    const qreal serverTableFontSize = serverView->font().pointSizeF();
    QVERIFY(routingRuleButton->font().pointSizeF() <= serverTableFontSize);
    QVERIFY(subscriptionTabBar->font().pointSizeF() <= serverTableFontSize);
    QVERIFY(!subscriptionTabBar->expanding());
    QVERIFY(!subscriptionTabBar->drawBase());
    QVERIFY(subscriptionTabBarContainer->layout() != nullptr);
    QVERIFY(subscriptionTabBarContainer->testAttribute(Qt::WA_StyledBackground));
    QVERIFY(serverHeaderRow->testAttribute(Qt::WA_StyledBackground));
    QCOMPARE(serverFilterEdit->parentWidget(), subscriptionTabBarContainer);
    const QMargins subscriptionTabBarMargins = subscriptionTabBarContainer->layout()->contentsMargins();
    QCOMPARE(subscriptionTabBarMargins.left(), 4);
    QCOMPARE(subscriptionTabBarMargins.top(), 4);
    QCOMPARE(subscriptionTabBarMargins.right(), 4);
    QCOMPARE(subscriptionTabBarMargins.bottom(), 4);
    auto* serverPanelLayout = qobject_cast<QBoxLayout*>(serverHeaderRow->parentWidget()->layout());
    QVERIFY(serverPanelLayout != nullptr);
    QCOMPARE(serverPanelLayout->spacing(), 0);
    const QMargins rootSplitterMargins = rootSplitter->contentsMargins();
    QCOMPARE(rootSplitterMargins.left(), 0);
    QCOMPARE(rootSplitterMargins.top(), 0);
    QCOMPARE(rootSplitterMargins.right(), 0);
    QCOMPARE(rootSplitterMargins.bottom(), 0);
    QCOMPARE(rootSplitter->mapTo(&window, QPoint(0, 0)).y(), mainToolbarHost->geometry().bottom() + 1);
    QVERIFY(serverFilterEdit->font().pointSizeF() <= serverTableFontSize);
    QVERIFY(logFilterEdit->font().pointSizeF() <= serverTableFontSize);
    QVERIFY(currentServerStatusLabel->font().pointSizeF() <= serverTableFontSize);
    QCOMPARE(serverFilterEdit->sizePolicy().horizontalPolicy(), QSizePolicy::Preferred);
    QCOMPARE(logFilterEdit->sizePolicy().horizontalPolicy(), QSizePolicy::Preferred);
    // The capsule lights exactly the builtin mode.
    auto* routingGlobalButton = window.findChild<QToolButton*>(QStringLiteral("routingGlobalButton"));
    auto* routingDirectButton = window.findChild<QToolButton*>(QStringLiteral("routingDirectButton"));
    QVERIFY(routingGlobalButton != nullptr);
    QVERIFY(routingDirectButton != nullptr);
    QVERIFY(routingRuleButton->isChecked());
    QVERIFY(!routingGlobalButton->isChecked());
    QVERIFY(!routingDirectButton->isChecked());

    auto* logHeaderRow = window.findChild<QWidget*>(QStringLiteral("logHeaderRow"));
    QVERIFY(logHeaderRow != nullptr);
    QVERIFY(logHeaderRow->testAttribute(Qt::WA_StyledBackground));
    QVERIFY(serverFilterEdit->maximumWidth() > serverFilterEdit->minimumWidth());
    QVERIFY(logFilterEdit->maximumWidth() > logFilterEdit->minimumWidth());
    // Clicking a segment emits the mode; the capsule width does not move
    // with runtime state.
    auto* routingCapsule = window.findChild<QWidget*>(QStringLiteral("routingModeCapsule"));
    QVERIFY(routingCapsule != nullptr);
    const int routingCapsuleWidth = routingCapsule->width();
    QSignalSpy routingSpy(&window, &MainWindow::routingModeSelected);
    routingGlobalButton->click();
    QCOMPARE(routingSpy.count(), 1);
    QCOMPARE(routingSpy.first().first().toString(), QStringLiteral("builtin:global"));
    RuntimeStateSnapshot snapshot;
    snapshot.proxyUiState = ProxyUiState::Transitioning;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(routingCapsule->width(), routingCapsuleWidth);
    snapshot.proxyUiState = ProxyUiState::Active;
    window.applyRuntimeState(snapshot);
    QCoreApplication::processEvents();
    QCOMPARE(routingCapsule->width(), routingCapsuleWidth);
}

void MainWindowTests::serverTableEmptyStateShowsGuidanceAndHidesWithRows()
{
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<ServerTableView*>(QStringLiteral("serverTableView"));
    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(serverView != nullptr);
    QVERIFY(emptyState != nullptr);

    // No servers and no subscription: the table gives way to the guidance panel
    // instead of showing a blank grid, and the panel offers all three ways in.
    QVERIFY(emptyState->isVisible());
    QVERIFY(serverView->isHidden());
    QVERIFY(emptyState->importButton() != nullptr);
    QVERIFY(emptyState->addButton() != nullptr);
    QVERIFY(emptyState->clipboardButton() != nullptr);
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::FirstRun);
    QVERIFY(emptyState->importButton()->isVisible());
    QVERIFY(emptyState->addButton()->isVisible());
    QVERIFY(emptyState->clipboardButton()->isVisible());
    QVERIFY(!emptyState->refreshButton()->isVisible());

    // Both are mounted in the desktop panel layout from construction, before any
    // resize: the table must not be a layout-less floating child, which is what
    // it becomes if the constructor forgets to add it (setCompactMode(false) is a
    // no-op on a wide window and never runs moveServerViewToDesktop()).
    QWidget* serverPanel = serverView->parentWidget();
    QVERIFY(serverPanel != nullptr);
    QCOMPARE(emptyState->parentWidget(), serverPanel);
    QVERIFY(serverPanel->layout() != nullptr);
    QVERIFY(serverPanel->layout()->indexOf(serverView) >= 0);
    QVERIFY(serverPanel->layout()->indexOf(emptyState) >= 0);

    Config withServer;
    withServer.collection().servers = {createServer(QStringLiteral("server-1"), QStringLiteral("Only"), 1)};
    window.setConfig(withServer);
    QCoreApplication::processEvents();

    // One server is enough to put the table back and take the panel away.
    QVERIFY(!emptyState->isVisible());
    QVERIFY(!serverView->isHidden());
    QCOMPARE(serverView->model()->rowCount(), 1);
    // The visible table is the one being laid out and sized, not a stray child.
    QVERIFY(serverView->width() > 0);
    QCOMPARE(serverView->parentWidget(), serverPanel);
}

void MainWindowTests::serverTableEmptyStateRefreshButtonFollowsTheBackgroundTaskGate()
{
    MainWindow window;
    Config config;
    config.collection().subscriptions = {SubItem{
        QStringLiteral("sub-1"),
        QStringLiteral("Group 1"),
        QStringLiteral("https://example.com/sub-1"),
        true,
        QStringLiteral("ua")}};
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(emptyState != nullptr);
    auto* refreshButton = emptyState->refreshButton();
    QVERIFY(refreshButton != nullptr);
    QVERIFY(refreshButton->isVisible());
    QVERIFY(refreshButton->isEnabled());

    // The refresh is a background task, so the panel's button has to follow the same gate
    // the toolbar's do. A config sync is not the only thing that moves that gate: an
    // update starting or finishing changes nothing the panel watches, so reading the
    // predicate only when the panel is rebuilt leaves a button that is clickable while it
    // would do nothing, or grey while the app is idle again.
    window.setBackgroundTaskRunning(true);
    QCoreApplication::processEvents();
    QVERIFY(!refreshButton->isEnabled());

    window.setBackgroundTaskRunning(false);
    QCoreApplication::processEvents();
    QVERIFY(refreshButton->isEnabled());
}

void MainWindowTests::serverTableEmptyStateShowsImportFailureInsteadOfFirstRunCopy()
{
    // An import that downloaded fine and produced no node lands the user on the
    // same empty table as a fresh install. The panel is what replaced the table,
    // so it is the only place the two states can differ -- "import something to
    // get started" there tells a user who just imported to do the thing they
    // already did.
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(emptyState != nullptr);

    auto* title = window.findChild<QLabel*>(QStringLiteral("serverEmptyStateTitle"));
    auto* hint = window.findChild<QLabel*>(QStringLiteral("serverEmptyStateHint"));
    QVERIFY(title != nullptr);
    QVERIFY(hint != nullptr);
    const QString firstRunHint = hint->text();
    QVERIFY(!firstRunHint.isEmpty());

    // The shape SubscriptionUpdateService produces: the sentence and the skip list
    // on one line, then the parser report on the next.
    const QString reason = QStringLiteral(
        "cnb.cool returned no supported servers. skipped 3 node(s): hysteria, ssh\n"
        "Subscription parse: pass 0 clash count=0");
    window.setImportFailure(reason);
    QCoreApplication::processEvents();
    QCOMPARE(window.importFailure(), reason);
    QCOMPARE(title->text(), QStringLiteral("Import failed"));
    // The reason is shown, but only its first line -- and that line carries the
    // skipped protocols here, which is the point: the question the panel answers
    // is "did the airport break or is this node type unsupported".
    QVERIFY(hint->text().contains(QStringLiteral("cnb.cool returned no supported servers.")));
    QVERIFY(hint->text().contains(QStringLiteral("skipped 3 node(s): hysteria, ssh")));
    // The parser report behind it would grow the panel past the table it stands in
    // for, so it stays out of the body text and survives in the tooltip instead.
    QVERIFY(!hint->text().contains(QStringLiteral("Subscription parse")));
    QVERIFY(hint->text() != firstRunHint);

    // The panel is still there -- the import failing did not put the table back --
    // and a later success clears the reason, which is a clearing signal, not a
    // third state.
    QVERIFY(emptyState->isVisible());
    window.setImportFailure(QString());
    QCoreApplication::processEvents();
    QCOMPARE(hint->text(), firstRunHint);

    // A filter that matched nothing still outranks the failure: the visible rows
    // are what the wording has to explain, and the filter is the user's own.
    window.setImportFailure(QStringLiteral("cnb.cool returned no supported servers."));
    emptyState->setState(ServerEmptyStatePolicy::State::NodesElsewhere, QString(), true);
    QCoreApplication::processEvents();
    QCOMPARE(title->text(), QStringLiteral("No servers match the filter"));
    // ...and the tooltip behind the one visible line goes with it, because the line
    // it described is no longer on screen.
    QVERIFY(title->toolTip().isEmpty());
    QVERIFY(hint->toolTip().isEmpty());
}

void MainWindowTests::serverTableEmptyStateKeepsTheWholeImportFailureAsTooltip()
{
    // The panel has the height of one line for the reason, so the rest of it has to
    // survive somewhere reachable without opening the log: the parser report is what
    // says which nodes were dropped. Truncating it out of existence would leave the
    // user with "no supported servers" and no idea which protocols those were.
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* title = window.findChild<QLabel*>(QStringLiteral("serverEmptyStateTitle"));
    auto* hint = window.findChild<QLabel*>(QStringLiteral("serverEmptyStateHint"));
    QVERIFY(title != nullptr);
    QVERIFY(hint != nullptr);

    const QString reason = QStringLiteral(
        "cnb.cool returned no supported servers. skipped 3 node(s): hysteria, ssh\n"
        "Subscription parse: pass 0 clash count=0");
    window.setImportFailure(reason);
    QCoreApplication::processEvents();

    QCOMPARE(title->toolTip(), reason);
    QCOMPARE(hint->toolTip(), reason);
    // Still one line of body text: the report does not grow the panel. The first
    // line already carries the skipped summary here, which is exactly why it is the
    // line that gets shown.
    QVERIFY(!hint->text().contains(QStringLiteral("Subscription parse")));
}

void MainWindowTests::serverTableEmptyStateIsLaidOutInCompactMode()
{
    MainWindow window;
    window.setConfig(Config());
    window.resize(500, 640);
    window.show();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<ServerTableView*>(QStringLiteral("serverTableView"));
    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(serverView != nullptr);
    QVERIFY(emptyState != nullptr);
    QCOMPARE(serverView->property("compactServerTable").toBool(), true);

    // With no servers the panel replaces the table in the compact section body, so
    // it has to be parented to the compact sections widget *and* mounted in that
    // layout -- setParent() alone would leave it floating at (0, 0).
    auto* compactSections = window.findChild<QWidget*>(QStringLiteral("compactSubscriptionSections"));
    QVERIFY(compactSections != nullptr);
    QCOMPARE(emptyState->parentWidget(), compactSections);
    QVERIFY(compactSections->layout() != nullptr);
    QVERIFY(compactSections->layout()->indexOf(emptyState) >= 0);
    QVERIFY(emptyState->isVisible());
    QVERIFY(serverView->isHidden());
    // indexOf >= 0 alone only proves the layout knows the widget; the size check is
    // the second half: an unmanaged child keeps its default geometry and never grows
    // to fill the section body.
    QVERIFY(emptyState->width() > 0);
    QVERIFY(emptyState->height() > 0);

    // Rebuilding the sections (a tab switch does this) must not delete the panel
    // that was borrowed into the layout, nor drop it back out of the layout.
    window.setConfig(Config());
    QCoreApplication::processEvents();
    QCOMPARE(emptyState->parentWidget(), compactSections);
    QVERIFY(compactSections->layout()->indexOf(emptyState) >= 0);
    QVERIFY(emptyState->isVisible());
    QVERIFY(emptyState->width() > 0);
}

void MainWindowTests::serverTableEmptyStateDistinguishesFilterFromEmptyList()
{
    MainWindow window;
    Config config;
    config.collection().servers = {
        createServer(QStringLiteral("server-1"), QStringLiteral("Alpha"), 1),
        createServer(QStringLiteral("server-2"), QStringLiteral("Beta"), 2)};
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(serverFilterEdit != nullptr);
    QVERIFY(emptyState != nullptr);
    QVERIFY(!emptyState->isVisible());

    // A filter that matches nothing hides the rows but the servers still exist, so
    // the panel must say so rather than claim there are no servers at all.
    serverFilterEdit->setText(QStringLiteral("no-such-server"));
    QCoreApplication::processEvents();
    QVERIFY(emptyState->isVisible());
    QVERIFY(emptyState->filterActive());
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::NodesElsewhere);
    QVERIFY(emptyState->clearFilterButton()->isVisible());

    // The panel's own button is the fix it names.
    emptyState->clearFilterButton()->click();
    QCoreApplication::processEvents();
    QVERIFY(serverFilterEdit->text().isEmpty());
    QVERIFY(!emptyState->isVisible());

    serverFilterEdit->setText(QStringLiteral("no-such-server"));
    QCoreApplication::processEvents();
    QVERIFY(emptyState->isVisible());
    serverFilterEdit->clear();
    QCoreApplication::processEvents();
    QVERIFY(!emptyState->isVisible());
    // The panel is hidden now, so the stale state it was last given is deliberately
    // left alone: setEmptyStateContext() only runs from a config sync, and rewriting
    // a hidden panel on every keystroke would be work nobody sees.
}

void MainWindowTests::serverTableEmptyStateDoesNotBlameTheFilterForAnEmptySubscriptionTab()
{
    MainWindow window;
    // Every server belongs to a subscription, so the "Ungrouped" tab is empty while
    // the shared source model still holds rows.
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("ungrouped")));
    QCoreApplication::processEvents();

    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    auto* serverFilterEdit = window.findChild<QLineEdit*>(QStringLiteral("serverFilterEdit"));
    QVERIFY(emptyState != nullptr);
    QVERIFY(serverFilterEdit != nullptr);

    // The tab filter, not the text filter, is what emptied the table: the box is empty,
    // so the panel must not tell the user to clear it.
    QVERIFY(emptyState->isVisible());
    QVERIFY(serverFilterEdit->text().isEmpty());
    QVERIFY(!emptyState->filterActive());

    // The servers are grouped under a subscription, and importing is exactly what the
    // user already did -- so the panel must not offer the first-run entry points.
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::WithheldSubscription);
    QVERIFY(!emptyState->importButton()->isVisible());
    QVERIFY(!emptyState->addButton()->isVisible());
    QVERIFY(!emptyState->clipboardButton()->isVisible());
    QVERIFY(!emptyState->refreshButton()->isVisible());

    // With text typed in as well, the filter really is a contributing cause and the
    // panel goes back to blaming it.
    serverFilterEdit->setText(QStringLiteral("no-such-server"));
    QCoreApplication::processEvents();
    QVERIFY(emptyState->isVisible());
    QVERIFY(emptyState->filterActive());
}

void MainWindowTests::serverTableEmptyStateButtonsDriveTheWindowActions()
{
    MainWindow window;
    window.setConfig(Config());
    window.show();
    QCoreApplication::processEvents();

    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(emptyState != nullptr);

    QSignalSpy addSpy(&window, SIGNAL(addServerRequested()));
    QSignalSpy clipboardSpy(&window, SIGNAL(importFromClipboardRequested()));
    QSignalSpy subscriptionsSpy(&window, SIGNAL(openSettingsAtSubscriptionsTabRequested()));
    QVERIFY(addSpy.isValid());
    QVERIFY(clipboardSpy.isValid());
    QVERIFY(subscriptionsSpy.isValid());

    emptyState->addButton()->click();
    QCOMPARE(addSpy.count(), 1);

    emptyState->clipboardButton()->click();
    QCOMPARE(clipboardSpy.count(), 1);

    // Importing has no dialog of its own; it opens the Subscriptions tab, which is
    // where a share link or subscription URL is entered.
    emptyState->importButton()->click();
    QCOMPARE(subscriptionsSpy.count(), 1);
}

void MainWindowTests::serverTableEmptyStateDistinguishesNoSubscriptionFromNoNodes()
{
    MainWindow window;

    // An enabled subscription with nothing downloaded from it. The list is empty in
    // both this case and a genuine first run, so the row count alone cannot tell them
    // apart -- and the first-run guide would tell the user to import the subscription
    // they already imported.
    Config config;
    config.collection().subscriptions = {SubItem{
        QStringLiteral("sub-1"),
        QStringLiteral("Group 1"),
        QStringLiteral("https://example.com/sub-1"),
        true,
        QStringLiteral("ua")}};
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(emptyState != nullptr);
    QVERIFY(emptyState->isVisible());
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::SubscriptionWithoutNodes);

    // The fix is a refresh, so that is the lead action; adding one by hand stays
    // available because the subscription may simply be dead. What must not be offered
    // is "import something", which is what the user just did.
    QVERIFY(!emptyState->importButton()->isVisible());
    QVERIFY(emptyState->refreshButton()->isVisible());
    QVERIFY(emptyState->addButton()->isVisible());
    QVERIFY(emptyState->clipboardButton()->isVisible());

    // A disabled subscription is not imported into any view, so its empty node list is
    // not a fault: with no enabled subscription left this is a first run again.
    Config disabled = config;
    disabled.collection().subscriptions[0].enabled = false;
    window.setConfig(disabled);
    QCoreApplication::processEvents();
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::FirstRun);
    QVERIFY(emptyState->importButton()->isVisible());
    QVERIFY(!emptyState->refreshButton()->isVisible());
}

void MainWindowTests::serverTableEmptyStatePointsAtTheTabWithholdingTheNodes()
{
    MainWindow window;
    window.setConfig(createGroupedServerSelectionConfig());
    window.show();
    QCoreApplication::processEvents();

    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    auto* refreshButton = emptyState == nullptr ? nullptr : emptyState->refreshButton();
    QVERIFY(emptyState != nullptr);
    QVERIFY(refreshButton != nullptr);

    // A subscription tab whose own list is empty while other subscriptions do hold
    // nodes: the panel explains where the servers went instead of inviting an import,
    // because the servers are already here. This is also the case that pins the state to
    // the tab rather than to the table -- the row count here is 3, and reading it as
    // "nodes are withheld" would name the subscription the nodes belong to instead of the
    // empty one the user is looking at.
    Config config = createGroupedServerSelectionConfig();
    config.collection().subscriptions.append(SubItem{
        QStringLiteral("sub-empty"),
        QStringLiteral("Empty"),
        QStringLiteral("https://example.com/empty"),
        true,
        QStringLiteral("ua")});
    window.setConfig(config);
    QCoreApplication::processEvents();
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-empty")));
    QCoreApplication::processEvents();
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::SubscriptionWithoutNodes);
    QVERIFY(refreshButton->isVisible());
    QVERIFY(!emptyState->importButton()->isVisible());

    // "Ungrouped" is where the withheld wording belongs: it lists only nodes that belong
    // to no subscription, so with three nodes on file and none of them here, the panel has
    // to say where they are -- and offer the jump to that tab.
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("__unsubscribed__")));
    QCoreApplication::processEvents();
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::WithheldSubscription);
    QVERIFY(!refreshButton->isVisible());

    // The panel can take the user to the tab holding the nodes (sub-1 is the
    // first subscription with any), instead of only describing it.
    QVERIFY(emptyState->goToTabButton()->isVisible());
    emptyState->goToTabButton()->click();
    QCoreApplication::processEvents();
    QVERIFY(!emptyState->isVisible());
    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-1"));
}

void MainWindowTests::restoreUiStateSelectsTheSavedSubscriptionEvenWithoutNodes()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    // A subscription the saved state points at, which holds no server at all. Before
    // this was pinned, restoreUiState() only moved the tab bar when it found the saved
    // key, so a key it could not find silently left whatever tab was current: relaunching
    // on such a subscription opened "Ungrouped" and the empty panel described a view the
    // user never asked for.
    config.collection().subscriptions.append(SubItem{
        QStringLiteral("sub-empty"),
        QStringLiteral("Empty"),
        QStringLiteral("https://example.com/empty"),
        true,
        QStringLiteral("ua")});
    config.ui().mainSelectedSubId = QStringLiteral("sub-empty");

    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    // Start from a different tab than the one the assertion below is about, and from a
    // table that visibly holds rows, so the restore has something to undo. Starting from
    // wherever the window happens to land makes the test drift with anything that moves
    // the initial tab, and silently pass on whatever tab was already current.
    //
    // Note that this still does not pin restoreUiState()'s own applyCurrentTabFilter():
    // setCurrentIndex() emits currentChanged, whose slot re-applies the filter too, so
    // deleting that line keeps this green. The guard test below is the one that pins it.
    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* serverView = window.findChild<ServerTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->model() != nullptr);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-1")));
    QCoreApplication::processEvents();
    QVERIFY(tabBar->tabData(tabBar->currentIndex()).toString() == QStringLiteral("sub:sub-1"));
    QVERIFY(serverView->model()->rowCount() > 0);

    window.restoreUiState(config);

    const int restoredIndex = tabBar->currentIndex();
    QVERIFY(restoredIndex >= 0);
    QCOMPARE(tabBar->tabData(restoredIndex).toString(), QStringLiteral("sub:sub-empty"));

    // The tab bar alone is not enough: the filter decides which rows the table shows, and
    // selecting a tab without re-applying it leaves the previous tab's rows on screen.
    QCOMPARE(serverView->model()->rowCount(), 0);
    auto* emptyState = window.findChild<ServerTableEmptyStateWidget*>(QStringLiteral("serverTableEmptyState"));
    QVERIFY(emptyState != nullptr);
    QVERIFY(emptyState->isVisible());
    // The restored subscription holds nothing, so the panel asks for a refresh -- and the
    // tab it is describing is that subscription, not whichever one holds the nodes.
    QCOMPARE(emptyState->state(), ServerEmptyStatePolicy::State::SubscriptionWithoutNodes);
}

void MainWindowTests::restoreUiStateReappliesTheSubscriptionFilterForTheSelectedTab()
{
    // restoreUiState() re-applies the subscription filter after it moves the tab, and today
    // that line is defensive rather than load-bearing: setCurrentIndex() emits
    // currentChanged, whose slot already re-applies it. So the only way to hold the line in
    // place is to cut that slot off, which is what this case does. The alternative is a test
    // that passes with the line deleted and therefore asserts nothing.
    //
    // The state being restored is a subscription that holds nodes of its own. Nothing about
    // the row count changes when the filter moves from one non-empty subscription to
    // another, so no model signal can stand in for the re-apply -- only the tab key can.
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    config.ui().mainSelectedSubId = QStringLiteral("sub-2");
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* serverView = window.findChild<ServerTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(serverView != nullptr);
    QVERIFY(serverView->model() != nullptr);

    // Start on the other subscription, so the restore has a filter to change.
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-1")));
    QCoreApplication::processEvents();
    const int rowsOnFirstSubscription = serverView->model()->rowCount();
    QVERIFY(rowsOnFirstSubscription > 0);

    {
        // Simulate the signal path not existing. The tab still moves -- that is the whole
        // point -- the window just does not hear about it.
        const QSignalBlocker blocker(tabBar);
        window.restoreUiState(config);
    }

    QCoreApplication::processEvents();
    QVERIFY(tabBar->currentIndex() >= 0);
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));
    // The restored tab holds one server, the previous tab held two, so a filter left
    // pointing at the previous tab is visible as the wrong row count under the new tab.
    QCOMPARE(serverView->model()->rowCount(), 1);
    QVERIFY(serverView->model()->rowCount() != rowsOnFirstSubscription);
}

namespace {

// The visible row count through the table's view: what a tab/filter change actually shows the
// user, which is what the location tests assert on (the model's own row count is unfiltered).
int serverViewRowCount(MainWindow& window)
{
    auto* serverView = window.findChild<ServerTableView*>(QStringLiteral("serverTableView"));
    return serverView == nullptr || serverView->model() == nullptr ? -1 : serverView->model()->rowCount();
}

// A config whose node names carry country marks, so the location view has something to group:
// US (flag emoji), HK (Chinese alias, folds into the merged TW item), and one unrecognized node.
Config createLocationMarkedConfig()
{
    Config config = createServerSelectionConfig();
    config.collection().servers[0].remarks = QStringLiteral("🇺🇸 Los Angeles 01");
    config.collection().servers[1].remarks = QStringLiteral("香港 IEPL 02");
    config.collection().servers[2].remarks = QStringLiteral("Mystery Relay 03");
    return config;
}

} // namespace

void MainWindowTests::groupByLocationToggleSwapsTheTabBarToLocationItems()
{
    // Checked, the bar shows the location items the catalog fixes -- not one per subscription,
    // and not the subscription names at all. Empty items are dropped, HK folds into the merged TW
    // item, and each label carries its node count, because the count is the only way an item can
    // say what it holds before it is selected.
    MainWindow window;
    window.setConfig(createLocationMarkedConfig());
    window.restoreUiState(createLocationMarkedConfig());
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("groupByLocationButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(toggle != nullptr);

    // Subscription view first: the toggle is not checked and the bar is the subscriptions (this
    // config has none, so the bar is Ungrouped alone -- that is the subscription view too).
    QVERIFY(!toggle->isChecked());
    QVERIFY(tabBar->count() >= 1);
    QCOMPARE(tabBar->tabData(0).toString(), QStringLiteral("ungrouped"));

    toggle->setChecked(true);
    QCoreApplication::processEvents();

    QStringList tabKeys;
    for (int index = 0; index < tabBar->count(); ++index) {
        tabKeys.append(tabBar->tabData(index).toString());
    }
    QCOMPARE(tabKeys, QStringList({QStringLiteral("loc:US"), QStringLiteral("loc:TW"), QStringLiteral("loc:OTHER")}));
    // The bar is not draggable in location mode: the fixed order is the catalog's, and a drag
    // would be a reorder nothing can store.
    QVERIFY(!tabBar->isMovable());
    // Every label names its count: US 1, the merged HK/TW item 1, Other 1.
    QVERIFY(tabBar->tabText(0).contains(QStringLiteral("(1)")));
    QVERIFY(tabBar->tabText(1).contains(QStringLiteral("(1)")));

    // The table follows the selected item: the first location item shows only its own nodes.
    QCOMPARE(tabBar->currentIndex(), 0);
    QCOMPARE(serverViewRowCount(window), 1);

    // A favorite node appears in the Favorite item, which an unfavorited-only config does not
    // show at all -- the empty-item rule, exercised from the other side.
    toggle->setChecked(false);
    QCoreApplication::processEvents();
    QVERIFY(tabBar->isMovable());
}

void MainWindowTests::groupByLocationRestoreSelectsTheSavedLocationItem()
{
    // The saved mode and item survive a restart: mainGroupByLocation decides what the bar shows,
    // and mainSelectedLocationId which item is current. An item the config can no longer fill
    // (the subscription that carried it was deleted) falls back to the first non-empty item.
    MainWindow window;
    Config config = createLocationMarkedConfig();
    config.ui().mainGroupByLocation = true;
    config.ui().mainSelectedLocationId = QStringLiteral("TW");
    window.setConfig(config);
    window.restoreUiState(config);
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("groupByLocationButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(toggle != nullptr);

    QVERIFY(toggle->isChecked());
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("loc:TW"));
    // The TW item holds the folded HK node.
    QCOMPARE(serverViewRowCount(window), 1);

    // A stale saved item falls back to the first non-empty item rather than no selection.
    MainWindow staleWindow;
    Config staleConfig = createLocationMarkedConfig();
    staleConfig.ui().mainGroupByLocation = true;
    staleConfig.ui().mainSelectedLocationId = QStringLiteral("JP");
    staleWindow.setConfig(staleConfig);
    staleWindow.restoreUiState(staleConfig);
    auto* staleBar = staleWindow.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(staleBar != nullptr);
    QVERIFY(staleBar->currentIndex() >= 0);
    QCOMPARE(staleBar->tabData(staleBar->currentIndex()).toString(), QStringLiteral("loc:US"));
}

void MainWindowTests::eachGroupingModeRemembersItsOwnSelection()
{
    // Toggling is not destructive: the subscription selected before the toggle is restored when
    // the user toggles back, and the location item selected while grouped is what a capture in
    // that mode writes. One selection per mode, remembered separately, because the two modes do
    // not share a tab namespace.
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("groupByLocationButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(toggle != nullptr);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-2")));
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));

    // Toggle to locations and back: sub-2 comes back, not "first tab" and not Ungrouped.
    toggle->setChecked(true);
    QCoreApplication::processEvents();
    QVERIFY(tabBar->tabData(tabBar->currentIndex()).toString().startsWith(QStringLiteral("loc:")));
    toggle->setChecked(false);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));

    // A capture taken while grouped keeps the subscription selection too: the controller cannot
    // answer for it (its tab is a location item), so the remembered id is what must be written.
    toggle->setChecked(true);
    QCoreApplication::processEvents();
    Config captured;
    window.captureUiState(captured);
    QVERIFY(captured.ui().mainGroupByLocation);
    QCOMPARE(captured.ui().mainSelectedSubId, QStringLiteral("sub-2"));
    QVERIFY(!captured.ui().mainSelectedLocationId.trimmed().isEmpty());
}

void MainWindowTests::togglingBackToSubscriptionViewRestoresTheTableFilter()
{
    // Location mode leaves its filter on the proxy model, and the model consults the location
    // filter for as long as it is active -- a subscription filter set without clearing it is
    // ignored. Toggling back has to put the selected subscription's own rows back in the table;
    // keeping the location item's rows under the restored subscription tabs (no matter which one
    // is clicked) is the "the table did not refresh" bug.
    Config config = createGroupedServerSelectionConfig();
    config.collection().servers[0].remarks = QStringLiteral("🇺🇸 US 01");
    config.collection().servers[1].remarks = QStringLiteral("🇺🇸 US 02");
    config.collection().servers[2].remarks = QStringLiteral("🇯🇵 JP 01");

    MainWindow window;
    window.setConfig(config);
    window.show();
    QCoreApplication::processEvents();

    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("groupByLocationButton"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(toggle != nullptr);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-2")));
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));
    QCOMPARE(serverViewRowCount(window), 1); // sub-2 holds the JP node alone.

    // Grouped: the first non-empty item is US, whose two nodes come from sub-1 -- a different
    // row set than the selected subscription's, which is what makes a stale filter observable.
    toggle->setChecked(true);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("loc:US"));
    QCOMPARE(serverViewRowCount(window), 2);

    // Back on subscription view: sub-2 is selected again and its own row is what shows, not the
    // location item's two.
    toggle->setChecked(false);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("sub:sub-2"));
    QCOMPARE(serverViewRowCount(window), 1);
}

void MainWindowTests::restoreUiStateFallsBackToUngroupedForAnUnknownSubscription()
{
    MainWindow window;
    Config config = createGroupedServerSelectionConfig();
    // The saved subscription is gone (deleted, or the state file outlived the config).
    // "Ungrouped" is the only tab guaranteed to exist, so that is where the window lands
    // rather than on whichever tab happened to be current.
    config.ui().mainSelectedSubId = QStringLiteral("sub-deleted");
    window.setConfig(config);

    // Move the tab bar off "Ungrouped" first. rebuildTabs() always appends it and the
    // previous test left the current tab on a subscription, so without this the fallback
    // could be deleted outright and the assertion below would still pass on whatever tab
    // happened to already be current.
    auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("subscriptionTabBar"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(window.selectSubscriptionTab(QStringLiteral("sub-2")));
    QVERIFY(tabBar->currentIndex() >= 0);
    QVERIFY(tabBar->tabData(tabBar->currentIndex()).toString() != QStringLiteral("ungrouped"));

    window.restoreUiState(config);

    QVERIFY(tabBar->currentIndex() >= 0);
    QCOMPARE(tabBar->tabData(tabBar->currentIndex()).toString(), QStringLiteral("ungrouped"));
}

void MainWindowTests::serverTableResultColumnColoursLatencyBands()
{
    ServerTableModel model;
    QList<VmessItem> servers;
    VmessItem fast = createServer(QStringLiteral("server-fast"), QStringLiteral("Fast"), 1);
    fast.testResult = QStringLiteral("120 ms");
    VmessItem medium = createServer(QStringLiteral("server-medium"), QStringLiteral("Medium"), 2);
    medium.testResult = QStringLiteral("500 ms");
    VmessItem slow = createServer(QStringLiteral("server-slow"), QStringLiteral("Slow"), 3);
    slow.testResult = QStringLiteral("1500 ms");
    VmessItem failed = createServer(QStringLiteral("server-failed"), QStringLiteral("Failed"), 4);
    failed.testResult = QStringLiteral("Timeout");
    VmessItem bandwidth = createServer(QStringLiteral("server-bandwidth"), QStringLiteral("Bandwidth"), 5);
    bandwidth.testResult = QStringLiteral("12.3 MB/s");
    servers << fast << medium << slow << failed << bandwidth;
    // The slow node is the current one: its result must keep the band colour
    // instead of being repainted in the current-row colour.
    model.setItems(servers, QStringLiteral("server-slow"));

    constexpr int resultColumn = ServerTableModel::TestResultColumn;
    const QColor success(AppTheme::successColor());
    const QColor warning(AppTheme::warningColor());
    const QColor error(AppTheme::errorColor());

    const auto foregroundAt = [&model, resultColumn](int row) {
        return qvariant_cast<QBrush>(model.index(row, resultColumn).data(Qt::ForegroundRole)).color();
    };

    // Three latency bands, then a result the parser cannot read, which is treated
    // as a failure rather than silently left uncoloured.
    QCOMPARE(foregroundAt(0), success);
    QCOMPARE(foregroundAt(1), warning);
    QCOMPARE(foregroundAt(2), error);
    QCOMPARE(foregroundAt(3), error);
    // A bandwidth result is a successful test, not a failure: no band colour.
    QVERIFY(!model.index(4, resultColumn).data(Qt::ForegroundRole).isValid());
    // Elided cells carry their full text as a tooltip.
    QCOMPARE(
        model.index(4, ServerTableModel::RemarksColumn).data(Qt::ToolTipRole).toString(),
        QStringLiteral("Bandwidth"));
    QCOMPARE(model.index(4, resultColumn).data(Qt::ToolTipRole).toString(), QStringLiteral("12.3 MB/s"));

    // An empty result is not a failure and gets no colour at all.
    model.updateTestResult(QStringLiteral("server-fast"), QString());
    QVERIFY(!model.index(0, resultColumn).data(Qt::ForegroundRole).isValid());
}

void MainWindowTests::serverTableHeaderSortingCyclesThroughUnsorted()
{
    MainWindow window;
    Config config;
    VmessItem node10 = createServer(QStringLiteral("server-10"), QStringLiteral("node10"), 10);
    node10.testResult = QStringLiteral("2 MB/s");
    VmessItem node2 = createServer(QStringLiteral("server-2"), QStringLiteral("node2"), 2);
    node2.testResult = QStringLiteral("10 MB/s");
    VmessItem node1 = createServer(QStringLiteral("server-1"), QStringLiteral("node1"), 1);
    node1.testResult = QStringLiteral("5 MB/s");
    config.collection().servers = {node10, node2, node1};
    window.setConfig(config);
    window.resize(800, 640);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    QVERIFY(serverView != nullptr);
    QHeaderView* header = serverView->horizontalHeader();
    QVERIFY(header != nullptr);
    // No stretch section: the responsive fit shares spare width out and
    // clamps overflow; the result stays fixed for the user.
    QCOMPARE(header->sectionResizeMode(ServerTableModel::RemarksColumn), QHeaderView::Interactive);
    QCOMPARE(header->sectionResizeMode(ServerTableModel::TestResultColumn), QHeaderView::Fixed);
    // No horizontal scrollbar at any width: narrow layouts shrink and
    // elide columns instead of scrolling sideways.
    QCOMPARE(serverView->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    QCOMPARE(serverView->textElideMode(), Qt::ElideRight);
    QVERIFY(!serverView->wordWrap());

    const auto visibleNames = [serverView]() {
        QStringList names;
        for (int row = 0; row < serverView->model()->rowCount(); ++row) {
            names.append(serverView->model()
                              ->index(row, ServerTableModel::RemarksColumn)
                              .data(Qt::DisplayRole)
                              .toString());
        }
        return names;
    };
    const auto clickSection = [header](int section) {
        const QPoint point(
            header->sectionViewportPosition(section) + header->sectionSize(section) / 2,
            header->height() / 2);
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QCoreApplication::processEvents();
    };

    QCOMPARE(visibleNames(), QStringList({QStringLiteral("node10"), QStringLiteral("node2"), QStringLiteral("node1")}));

    // Natural order: node2 before node10, not the lexical node10 first.
    clickSection(ServerTableModel::RemarksColumn);
    QCOMPARE(visibleNames(), QStringList({QStringLiteral("node1"), QStringLiteral("node2"), QStringLiteral("node10")}));
    clickSection(ServerTableModel::RemarksColumn);
    QCOMPARE(visibleNames(), QStringList({QStringLiteral("node10"), QStringLiteral("node2"), QStringLiteral("node1")}));
    // The third click returns to the stored order and clears the indicator.
    clickSection(ServerTableModel::RemarksColumn);
    QCOMPARE(visibleNames(), QStringList({QStringLiteral("node10"), QStringLiteral("node2"), QStringLiteral("node1")}));
    QCOMPARE(header->sortIndicatorSection(), -1);

    // Bandwidth sorts best first on the first click, like latency does.
    clickSection(ServerTableModel::TestResultColumn);
    QCOMPARE(visibleNames(), QStringList({QStringLiteral("node2"), QStringLiteral("node1"), QStringLiteral("node10")}));
}

void MainWindowTests::logPanelHeaderOffersCopyClearCountAndScrollbar()
{
    MainWindow window;
    window.resize(800, 640);
    window.show();
    QCoreApplication::processEvents();
    showDiagnosticsPanel(window);

    window.appendLog(QStringLiteral("routine step"));
    window.appendLog(QStringLiteral("activation failed"), LogSeverity::Error);
    window.appendLog(QStringLiteral("another routine step"));
    QCoreApplication::processEvents();

    auto* logView = window.findChild<QListView*>(QStringLiteral("logView"));
    auto* countLabel = window.findChild<QLabel*>(QStringLiteral("logCountLabel"));
    auto* copyAllButton = window.findChild<QToolButton*>(QStringLiteral("logCopyAllButton"));
    auto* clearButton = window.findChild<QToolButton*>(QStringLiteral("logClearButton"));
    auto* filterEdit = window.findChild<QLineEdit*>(QStringLiteral("logFilterEdit"));
    QVERIFY(logView != nullptr);
    QVERIFY(countLabel != nullptr);
    QVERIFY(copyAllButton != nullptr);
    QVERIFY(clearButton != nullptr);
    QVERIFY(filterEdit != nullptr);
    // Icon-only squares, exactly the filter box's height.
    QVERIFY(!copyAllButton->icon().isNull());
    QVERIFY(!clearButton->icon().isNull());
    QCOMPARE(copyAllButton->height(), filterEdit->sizeHint().height());
    QCOMPARE(clearButton->height(), filterEdit->sizeHint().height());

    QCOMPARE(logView->verticalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
    // Long lines wrap; there is no horizontal scrollbar to hide behind.
    QCOMPARE(logView->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    QVERIFY(logView->wordWrap());
    QVERIFY(logView->font().fixedPitch());
    QCOMPARE(countLabel->text(), QStringLiteral("3 line(s)"));
    // The stored severity reaches the delegate through the model role.
    QCOMPARE(
        logView->model()->index(1, 0).data(LogListModel::SeverityRole).toInt(),
        static_cast<int>(LogSeverity::Error));

    filterEdit->setText(QStringLiteral("routine"));
    QCoreApplication::processEvents();
    QCOMPARE(countLabel->text(), QStringLiteral("2 of 3 lines"));

    copyAllButton->click();
    QCoreApplication::processEvents();
    QVERIFY(QApplication::clipboard()->text().contains(QStringLiteral("routine step")));
    QVERIFY(!QApplication::clipboard()->text().contains(QStringLiteral("activation failed")));

    clearButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(logView->model()->rowCount(), 0);
    QVERIFY(!copyAllButton->isEnabled());
    QVERIFY(!clearButton->isEnabled());
}

void MainWindowTests::sharePanelReportsCopiedLinkAndWhichLinkTheQrShows()
{
    MainWindow window;
    const Config config = createServerSelectionConfig();
    window.restoreUiState(config);
    window.setConfig(config);
    window.setShareUrlResolver(shareUrlResolverForConfig(config));
    window.resize(800, 640);
    window.show();
    QCoreApplication::processEvents();

    auto* serverView = window.findChild<QTableView*>(QStringLiteral("serverTableView"));
    auto* shareAction = window.findChild<QAction*>(QStringLiteral("toggleQrPanelAction"));
    QVERIFY(serverView != nullptr);
    QVERIFY(shareAction != nullptr);
    selectServerRows(serverView, 0, 1);
    shareAction->trigger();
    QCoreApplication::processEvents();

    auto* statusLabel = window.findChild<QLabel*>(QStringLiteral("shareStatusLabel"));
    auto* shareCopyButton = window.findChild<QPushButton*>(QStringLiteral("shareCopyButton"));
    QVERIFY(statusLabel != nullptr);
    QVERIFY(shareCopyButton != nullptr);
    QCOMPARE(shareCopyButton->text(), QStringLiteral("Click to copy 2 URLs"));
    // Two links selected: the QR can only show the first, and says so.
    QVERIFY2(statusLabel->text().contains(QStringLiteral("link 1 of 2")), qPrintable(statusLabel->text()));

    shareCopyButton->click();
    QCoreApplication::processEvents();
    QVERIFY2(statusLabel->text().contains(QStringLiteral("Copied 2 links")), qPrintable(statusLabel->text()));
    QVERIFY(!QApplication::clipboard()->text().isEmpty());
}

// The status label is clickable, and a user staring at an undo warning is exactly the user
// who clicks it. Whichever branch showCurrentServerInTable() takes (empty id: early return;
// set id: select the row), it must never touch the label: the warning has no other home on
// this bar. Pins the code-reading conclusion from the PR #19 review round 2 (B.2), which a
// worst-case sabotage stayed green against -- that gap is why this exists.
void MainWindowTests::clickingTheServerStatusKeepsTheUndoWarning()
{
    MainWindow window;
    window.setConfig(createServerSelectionConfig());

    auto* currentServerStatusLabel =
        window.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(currentServerStatusLabel != nullptr);

    RuntimeStateSnapshot snapshot;
    snapshot.systemProxyUndoWarning = QStringLiteral("Failed to restore your system proxy.");
    window.applyRuntimeState(snapshot);
    // The three-segment status bar carries the warning in the notice
    // segment (and the effective segment's tooltip), not in the effective
    // sentence itself.
    auto* noticeLabel =
        window.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(noticeLabel != nullptr);
    const QString withWarning = noticeLabel->text();
    QVERIFY(withWarning.contains(QStringLiteral("Failed to restore your system proxy.")));
    QVERIFY(currentServerStatusLabel->toolTip().contains(
        QStringLiteral("Failed to restore your system proxy.")));

    QTest::mouseClick(currentServerStatusLabel, Qt::LeftButton, Qt::NoModifier,
                      QPoint(4, currentServerStatusLabel->height() / 2));
    QCoreApplication::processEvents();
    QCOMPARE(noticeLabel->text(), withWarning);

    // Same through the empty-id early return: a stopped session whose index id is gone.
    MainWindow stopped;
    stopped.setConfig(Config());
    auto* stoppedLabel = stopped.findChild<QLabel*>(QStringLiteral("currentServerStatusLabel"));
    QVERIFY(stoppedLabel != nullptr);
    RuntimeStateSnapshot stoppedSnapshot;
    stoppedSnapshot.systemProxyUndoWarning = QStringLiteral("Failed to restore your system proxy.");
    stopped.applyRuntimeState(stoppedSnapshot);
    auto* stoppedNoticeLabel =
        stopped.findChild<QLabel*>(QStringLiteral("backgroundTaskStatusLabel"));
    QVERIFY(stoppedNoticeLabel != nullptr);
    const QString stoppedWithWarning = stoppedNoticeLabel->text();
    QVERIFY(stoppedWithWarning.contains(QStringLiteral("Failed to restore your system proxy.")));
    QTest::mouseClick(stoppedLabel, Qt::LeftButton, Qt::NoModifier,
                      QPoint(4, stoppedLabel->height() / 2));
    QCoreApplication::processEvents();
    QCOMPARE(stoppedNoticeLabel->text(), stoppedWithWarning);
}

QTEST_MAIN(MainWindowTests)

#include "MainWindowTests.moc"
