#include "ui/mainwindow/WindowLayoutStateController.h"

#include <QHeaderView>
#include <QMainWindow>
#include <QSplitter>
#include <QTimer>

#include "ui/mainwindow/ServerTableView.h"
#include "ui/mainwindow/ServerWorkspaceWidget.h"
#include "ui/mainwindow/SharePanelWidget.h"
#include "ui/mainwindow/WindowLayoutStateSupport.h"

namespace Layout = WindowLayoutStateSupport;

WindowLayoutStateController::WindowLayoutStateController(
    QMainWindow* window,
    ServerWorkspaceWidget* serverWorkspace,
    ServerTableView* serverView,
    SharePanelWidget* sharePanel)
    : QObject(window)
    , window_(window)
    , serverWorkspace_(serverWorkspace)
    , serverView_(serverView)
    , sharePanel_(sharePanel)
{
    if (sharePanel_ != nullptr) {
        sharePanel_->setPreviewVisible(qrPreviewVisible_);
    }

    if (serverView_ != nullptr && serverView_->horizontalHeader() != nullptr) {
        // The workspace's responsive fit resizes sections with the window
        // and the share panel; that is layout, not a manual adjustment, so
        // it must not mark the column widths as user-chosen (which would
        // then be captured and restored over the defaults forever). The
        // fit flags itself with a property while it runs; a real drag of
        // any column, Alias included, counts as manual.
        connect(serverView_->horizontalHeader(), &QHeaderView::sectionResized, this, [this](int, int, int) {
            if (!applyingServerColumnWidths_
                && (serverWorkspace_ == nullptr
                    || (!serverWorkspace_->compactMode()
                        && !serverWorkspace_->property("applyingResponsiveColumnWidths").toBool()))) {
                serverColumnsManuallyAdjusted_ = true;
            }
        });
    }
}

QList<int> WindowLayoutStateController::defaultServerColumnWidths()
{
    return Layout::defaultServerColumnWidths();
}

bool WindowLayoutStateController::qrPreviewVisible() const
{
    return qrPreviewVisible_;
}

void WindowLayoutStateController::restoreFromConfig(const Config& config)
{
    if (window_ == nullptr) {
        return;
    }

    const QPoint savedPosition(config.ui().mainLocationX, config.ui().mainLocationY);
    const QSize requestedSize(
        qMax(window_->minimumWidth(), config.ui().mainSizeWidth > 0 ? config.ui().mainSizeWidth : window_->width()),
        qMax(window_->minimumHeight(), config.ui().mainSizeHeight > 0 ? config.ui().mainSizeHeight : window_->height()));
    const QSize restoredSize = Layout::clampWindowSize(savedPosition, requestedSize);

    if (config.ui().mainLocationX != 0 || config.ui().mainLocationY != 0) {
        // setGeometry, not move()+resize(): captureToConfig() stores
        // geometry(), the client rect excluding the frame, while move()
        // positions the frame. Feeding a client position to move() shifted
        // the window by the frame thickness on every restart. setGeometry
        // uses the same client-rect convention as the capture.
        window_->setGeometry(QRect(
            Layout::clampWindowPosition(savedPosition, restoredSize), restoredSize));
    } else if (restoredSize.width() > 0 && restoredSize.height() > 0) {
        window_->resize(restoredSize);
    }
    if (config.ui().mainMaximized) {
        // After the normal bounds above: setWindowState before show() makes
        // the first paint maximized, and the geometry just restored is what
        // un-maximizing returns to.
        window_->setWindowState(window_->windowState() | Qt::WindowMaximized);
    }

    pendingColumnWidths_ = Layout::hasManualServerColumnWidths(config.ui().mainColumnWidths)
        ? config.ui().mainColumnWidths
        : QMap<QString, int>();
    serverLogSplitPercent_ = Layout::clampSplitPercent(config.ui().mainServerLogSplitPercent, Layout::DefaultServerLogSplitPercent);
    serverQrSplitPercent_ = Layout::clampSplitPercent(config.ui().mainServerQrSplitPercent, Layout::DefaultServerQrSplitPercent);
    qrPreviewVisible_ = config.ui().mainQrPreviewVisible;
    if (sharePanel_ != nullptr) {
        sharePanel_->setPreviewVisible(qrPreviewVisible_);
    }

    uiStateRestorePending_ = true;
}

void WindowLayoutStateController::captureToConfig(Config& config) const
{
    if (window_ == nullptr) {
        return;
    }

    // Client rect excluding the frame; restoreFromConfig() feeds it back
    // through setGeometry(), which uses the same convention.
    QRect bounds = window_->geometry();
    const QRect normalBounds = window_->normalGeometry();
    if ((window_->isMaximized() || window_->isMinimized()) && normalBounds.isValid()) {
        bounds = normalBounds;
    }

    config.ui().mainMaximized = window_->isMaximized();
    config.ui().mainLocationX = bounds.x();
    config.ui().mainLocationY = bounds.y();
    config.ui().mainSizeWidth = bounds.width();
    config.ui().mainSizeHeight = bounds.height();
    if (serverColumnsManuallyAdjusted_ && (serverWorkspace_ == nullptr || !serverWorkspace_->compactMode())) {
        config.ui().mainColumnWidths = captureServerColumnWidths();
    } else if (!Layout::hasManualServerColumnWidths(config.ui().mainColumnWidths)) {
        config.ui().mainColumnWidths.clear();
    }
    config.ui().mainServerLogSplitPercent = captureSplitPercent(
        serverWorkspace_ == nullptr ? nullptr : serverWorkspace_->rootSplitter(),
        serverLogSplitPercent_);
    config.ui().mainServerQrSplitPercent = captureSplitPercent(
        serverWorkspace_ == nullptr ? nullptr : serverWorkspace_->topSplitter(),
        serverQrSplitPercent_);
}

void WindowLayoutStateController::handleShowEvent()
{
    if (window_ == nullptr) {
        return;
    }

    applyFrameAdjustedWindowMetrics();
    if (uiStateRestorePending_) {
        uiStateRestorePending_ = false;
        initialServerColumnLayoutPending_ = false;
        QTimer::singleShot(0, this, [this]() {
            applyDeferredUiState();
        });
        return;
    }

    if (!initialServerColumnLayoutPending_) {
        return;
    }

    initialServerColumnLayoutPending_ = false;
}

void WindowLayoutStateController::handleQrPreviewToggled(bool checked)
{
    if (qrPreviewVisible_ && !checked) {
        serverQrSplitPercent_ = captureSplitPercent(
            serverWorkspace_ == nullptr ? nullptr : serverWorkspace_->topSplitter(),
            serverQrSplitPercent_);
    }

    qrPreviewVisible_ = checked;
    if (sharePanel_ != nullptr) {
        sharePanel_->setPreviewVisible(qrPreviewVisible_);
    }

    if (qrPreviewVisible_) {
        QTimer::singleShot(0, this, [this]() {
            applySplitPercent(
                serverWorkspace_ == nullptr ? nullptr : serverWorkspace_->topSplitter(),
                serverQrSplitPercent_);
        });
    }
}

void WindowLayoutStateController::handleTopSplitterMoved()
{
    if (serverWorkspace_ == nullptr) {
        return;
    }

    serverQrSplitPercent_ = captureSplitPercent(serverWorkspace_->topSplitter(), serverQrSplitPercent_);
}

void WindowLayoutStateController::handleRootSplitterMoved()
{
    if (serverWorkspace_ == nullptr) {
        return;
    }

    serverLogSplitPercent_ = captureSplitPercent(serverWorkspace_->rootSplitter(), serverLogSplitPercent_);
}

void WindowLayoutStateController::applyDeferredUiState()
{
    restoreServerColumnWidths(pendingColumnWidths_);
    pendingColumnWidths_.clear();

    if (sharePanel_ != nullptr && qrPreviewVisible_) {
        sharePanel_->setPreviewVisible(true);
    }
    applySplitPercent(
        serverWorkspace_ == nullptr ? nullptr : serverWorkspace_->topSplitter(),
        serverQrSplitPercent_);
    if (sharePanel_ != nullptr) {
        sharePanel_->setPreviewVisible(qrPreviewVisible_);
    }

    applySplitPercent(
        serverWorkspace_ == nullptr ? nullptr : serverWorkspace_->rootSplitter(),
        serverLogSplitPercent_);
}

void WindowLayoutStateController::applyFrameAdjustedWindowMetrics()
{
    if (window_ == nullptr || frameAdjustedWindowMetricsApplied_) {
        return;
    }

    const QSize clientSize = window_->size();
    const QSize frameSize = window_->frameGeometry().size();
    if (!clientSize.isValid() || !frameSize.isValid()) {
        return;
    }

    const QSize frameDelta(
        qMax(0, frameSize.width() - clientSize.width()),
        qMax(0, frameSize.height() - clientSize.height()));
    const QSize targetClientSize(
        qMax(1, Layout::DefaultMainWindowWidth - frameDelta.width()),
        qMax(1, Layout::DefaultMainWindowHeight - frameDelta.height()));

    frameAdjustedWindowMetricsApplied_ = true;

    if (clientSize == QSize(Layout::DefaultMainWindowWidth, Layout::DefaultMainWindowHeight)) {
        window_->resize(targetClientSize);
    }
}

void WindowLayoutStateController::restoreServerColumnWidths(const QMap<QString, int>& widths)
{
    if (serverView_ == nullptr || serverView_->horizontalHeader() == nullptr) {
        return;
    }

    QHeaderView* header = serverView_->horizontalHeader();
    applyingServerColumnWidths_ = true;
    Layout::restoreServerColumnWidths(header, widths);
    applyingServerColumnWidths_ = false;
}

QMap<QString, int> WindowLayoutStateController::captureServerColumnWidths() const
{
    if (serverWorkspace_ != nullptr) {
        // Preferred widths, not the fitted display widths: closing the
        // window narrow (or with the share panel open) must not persist
        // the responsive clamp over the widths the user chose.
        return Layout::captureServerColumnWidths(
            serverWorkspace_->preferredServerColumnWidths());
    }
    if (serverView_ == nullptr || serverView_->horizontalHeader() == nullptr) {
        return {};
    }

    return Layout::captureServerColumnWidths(serverView_->horizontalHeader());
}

int WindowLayoutStateController::captureSplitPercent(QSplitter* splitter, int fallback) const
{
    if (splitter == nullptr) {
        return Layout::clampSplitPercent(fallback, fallback);
    }

    if (serverWorkspace_ != nullptr
        && splitter == serverWorkspace_->topSplitter()
        && (sharePanel_ == nullptr || !sharePanel_->isVisible())) {
        return Layout::clampSplitPercent(serverQrSplitPercent_, fallback);
    }

    return Layout::captureSplitPercent(splitter, fallback);
}

void WindowLayoutStateController::applySplitPercent(QSplitter* splitter, int percent)
{
    Layout::applySplitPercent(
        splitter,
        percent,
        serverWorkspace_ != nullptr && splitter == serverWorkspace_->rootSplitter()
            ? Layout::DefaultServerLogSplitPercent
            : Layout::DefaultServerQrSplitPercent);
}
