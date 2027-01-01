#include "ui/mainwindow/StatusBarController.h"

#include <QEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QObject>
#include <QSizePolicy>
#include <QCoreApplication>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include "ui/theme/AppTheme.h"

namespace {

// The notice segment must not starve the effective sentence at ~800px: it
// elides past this width and keeps the full text in its tooltip. At the
// 360px compact floor the cap tightens so the effective segment keeps
// roughly half the bar; both segments elide with full tooltips.
constexpr int NoticeMaximumWidth = 300;
constexpr int CompactNoticeMaximumWidth = 160;
constexpr int TransientMessageTimeoutMs = 5000;

void applySemanticState(QLabel* label, const QString& state)
{
    if (label == nullptr || label->property("semanticState").toString() == state) {
        return;
    }
    label->setProperty("semanticState", state);
    AppTheme::refreshStyle(label);
}

QString elidedToLabel(QLabel* label, const QString& fullText, bool ownerVisible)
{
    const int availableWidth = label->contentsRect().width();
    if (!ownerVisible || availableWidth <= 0) {
        return fullText;
    }
    return StatusBarSupport::elideTextWithThreeDots(
        label->fontMetrics(), fullText, availableWidth);
}

} // namespace

StatusBarController::StatusBarController(
    QWidget* owner,
    QStatusBar* statusBar,
    std::function<void()> currentServerRequested,
    std::function<void()> updateDownloadRequested,
    std::function<void()> logRequested,
    std::function<void()> logToggleRequested,
    std::function<void()> backgroundTaskCancelRequested)
    : owner_(owner)
    , currentServerRequested_(std::move(currentServerRequested))
    , updateDownloadRequested_(std::move(updateDownloadRequested))
    , logRequested_(std::move(logRequested))
    , logToggleRequested_(std::move(logToggleRequested))
    , backgroundTaskCancelRequested_(std::move(backgroundTaskCancelRequested))
{
    effectiveStatusLabel_ = new QLabel(owner);
    realtimeTrafficStatusLabel_ = new QLabel(owner);
    noticeStatusLabel_ = new QLabel(owner);
    backgroundTaskCancelButton_ = new QToolButton(owner);
    logToggleButton_ = new QToolButton(owner);

    // Object names keep the pre-refactor spellings where a segment survived
    // (effective = the old current-server segment, notice = the old
    // background-task segment) so probes and tests keep addressing them.
    effectiveStatusLabel_->setObjectName(QStringLiteral("currentServerStatusLabel"));
    realtimeTrafficStatusLabel_->setObjectName(QStringLiteral("realtimeTrafficStatusLabel"));
    noticeStatusLabel_->setObjectName(QStringLiteral("backgroundTaskStatusLabel"));
    backgroundTaskCancelButton_->setObjectName(QStringLiteral("backgroundTaskCancelButton"));
    backgroundTaskCancelButton_->setText(QCoreApplication::translate("MainWindow", "Cancel"));
    backgroundTaskCancelButton_->setToolTip(
        QCoreApplication::translate("MainWindow", "Cancel the current task"));
    backgroundTaskCancelButton_->setVisible(false);
    logToggleButton_->setObjectName(QStringLiteral("statusBarLogToggleButton"));
    logToggleButton_->setText(QCoreApplication::translate("MainWindow", "Information"));
    logToggleButton_->setToolTip(
        QCoreApplication::translate("MainWindow", "Show or hide the information panel"));
    logToggleButton_->setCheckable(true);
    logToggleButton_->setAutoRaise(true);
    QObject::connect(
        logToggleButton_,
        &QToolButton::clicked,
        logToggleButton_,
        [logToggleRequested = logToggleRequested_]() {
            if (logToggleRequested) {
                logToggleRequested();
            }
        });

    QObject::connect(
        backgroundTaskCancelButton_,
        &QToolButton::clicked,
        backgroundTaskCancelButton_,
        [cancelRequested = backgroundTaskCancelRequested_]() {
            if (cancelRequested) {
                cancelRequested();
            }
        });

    AppTheme::applyCompactFont({
        statusBar,
        effectiveStatusLabel_,
        realtimeTrafficStatusLabel_,
        noticeStatusLabel_,
        backgroundTaskCancelButton_,
        logToggleButton_});

    effectiveStatusLabel_->setCursor(Qt::PointingHandCursor);
    effectiveStatusLabel_->setMinimumWidth(0);
    effectiveStatusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    effectiveStatusLabel_->installEventFilter(owner);

    noticeStatusLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    noticeStatusLabel_->setMinimumWidth(0);
    noticeStatusLabel_->setMaximumWidth(NoticeMaximumWidth);
    noticeStatusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    noticeStatusLabel_->installEventFilter(owner);

    statusBar->addPermanentWidget(effectiveStatusLabel_, 1);
    statusBar->addPermanentWidget(realtimeTrafficStatusLabel_);
    statusBar->addPermanentWidget(noticeStatusLabel_);
    // Not a fourth segment: the cancel affordance rides on the notice
    // segment and only appears while a cancellable task runs (compact
    // included -- that is when cancelling matters, and the notice cap
    // already tightened to leave room).
    statusBar->addPermanentWidget(backgroundTaskCancelButton_);
    statusBar->addPermanentWidget(logToggleButton_);

    transientTimer_ = new QTimer(owner);
    transientTimer_->setSingleShot(true);
    QObject::connect(transientTimer_, &QTimer::timeout, owner, [this]() {
        transientText_.clear();
        updateLabels();
    });

    updateLabels();
}

void StatusBarController::setLogPanelState(bool visible, bool hasUnseenError)
{
    if (logToggleButton_ == nullptr) {
        return;
    }
    logToggleButton_->setChecked(visible);
    // The unseen-error mark rides in the text (a red dot after the label)
    // rather than a stylesheet colour on the whole button, so the entry
    // stays readable and the mark is unmissable at status-bar size.
    logToggleButton_->setText(hasUnseenError && !visible
        ? QCoreApplication::translate("MainWindow", "Information") + QStringLiteral(" \u25cf")
        : QCoreApplication::translate("MainWindow", "Information"));
    logToggleButton_->setProperty("hasUnseenError", hasUnseenError && !visible);
    AppTheme::refreshStyle(logToggleButton_);
}

void StatusBarController::refresh(const Input& input)
{
    // The core's pick arrives through its own setter and must survive a
    // regular refresh, exactly like the traffic text.
    const QString coreSelectedNodeText = input_.effective.coreSelectedNodeText;
    input_ = input;
    if (input_.effective.coreSelectedNodeText.isEmpty()) {
        input_.effective.coreSelectedNodeText = coreSelectedNodeText;
    }
    updateLabels();
}

void StatusBarController::setRealtimeTrafficText(const QString& text)
{
    realtimeTrafficText_ = text;
    updateLabels();
}

void StatusBarController::setCoreSelectedNodeText(const QString& text)
{
    input_.effective.coreSelectedNodeText = text;
    updateLabels();
}

void StatusBarController::showTransientMessage(const QString& text, NoticeKind kind)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    transientText_ = trimmed;
    transientKind_ = kind;
    if (transientTimer_ != nullptr) {
        transientTimer_->start(TransientMessageTimeoutMs);
    }
    updateLabels();
}

void StatusBarController::refreshLabels(bool ownerVisible)
{
    Q_UNUSED(ownerVisible)
    updateLabels();
}

void StatusBarController::setCompactMode(bool compact)
{
    if (compactMode_ == compact) {
        return;
    }

    compactMode_ = compact;
    if (noticeStatusLabel_ != nullptr) {
        noticeStatusLabel_->setMaximumWidth(
            compactMode_ ? CompactNoticeMaximumWidth : NoticeMaximumWidth);
    }
    updateLabels();
}

bool StatusBarController::handleEvent(QObject* watched, QEvent* event)
{
    if (event == nullptr) {
        return false;
    }

    if ((watched == effectiveStatusLabel_ || watched == noticeStatusLabel_)
        && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        updateLabels();
    }

    if (watched == effectiveStatusLabel_
        && event->type() == QEvent::MouseButtonPress
        && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
        if (currentServerRequested_) {
            currentServerRequested_();
        }
        return true;
    }

    if (watched == noticeStatusLabel_
        && event->type() == QEvent::MouseButtonPress
        && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
        if (input_.updateAvailable && !input_.backgroundTaskRunning && transientText_.isEmpty()) {
            if (updateDownloadRequested_) {
                updateDownloadRequested_();
            }
            return true;
        }
        if (noticeOpensLog() && logRequested_) {
            logRequested_();
            return true;
        }
    }

    return false;
}

void StatusBarController::updateLabels()
{
    const bool ownerVisible = owner_ != nullptr && owner_->isVisible();

    if (effectiveStatusLabel_ != nullptr) {
        const StatusBarSupport::EffectiveStatus status =
            StatusBarSupport::effectiveStatus(input_.effective);
        effectiveStatusLabel_->setVisible(true);
        effectiveStatusLabel_->setText(elidedToLabel(effectiveStatusLabel_, status.text, ownerVisible));
        effectiveStatusLabel_->setToolTip(status.toolTip);
        applySemanticState(effectiveStatusLabel_, status.semanticState);
    }

    if (realtimeTrafficStatusLabel_ != nullptr) {
        realtimeTrafficStatusLabel_->setText(realtimeTrafficText_);
        // Traffic is opt-in (the settings switch, or group mode feeding it);
        // an empty feed and the compact layout both hide the segment.
        realtimeTrafficStatusLabel_->setVisible(
            !compactMode_ && !realtimeTrafficText_.trimmed().isEmpty());
    }

    if (noticeStatusLabel_ != nullptr) {
        const QString fullText = noticeText();
        const QString visibleText = elidedToLabel(noticeStatusLabel_, fullText, ownerVisible);
        noticeStatusLabel_->setText(visibleText);
        noticeStatusLabel_->setVisible(!fullText.trimmed().isEmpty());
        applySemanticState(noticeStatusLabel_, noticeSemanticState());
        const bool clickable = noticeOpensLog()
            || (input_.updateAvailable && !input_.backgroundTaskRunning && transientText_.isEmpty());
        noticeStatusLabel_->setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (input_.updateAvailable && !input_.backgroundTaskRunning && transientText_.isEmpty()) {
            noticeStatusLabel_->setToolTip(QObject::tr("Click to download the available update."));
        } else if (noticeOpensLog()) {
            noticeStatusLabel_->setToolTip(
                (visibleText == fullText ? QString() : fullText + QLatin1Char('\n'))
                + QObject::tr("Click to view the log."));
        } else {
            noticeStatusLabel_->setToolTip(visibleText == fullText ? QString() : fullText);
        }
    }
    if (backgroundTaskCancelButton_ != nullptr) {
        backgroundTaskCancelButton_->setVisible(
            input_.backgroundTaskRunning && input_.backgroundTaskCancellable);
    }
}

QString StatusBarController::noticeText() const
{
    if (!transientText_.isEmpty()) {
        return transientText_;
    }
    if (!input_.warningText.trimmed().isEmpty()) {
        return input_.warningText.trimmed();
    }
    return StatusBarSupport::backgroundTaskStatusText(
        input_.backgroundTaskRunning,
        input_.backgroundTaskDescription,
        input_.updateAvailableText);
}

QString StatusBarController::noticeSemanticState() const
{
    if (!transientText_.isEmpty()) {
        switch (transientKind_) {
        case NoticeKind::Success:
            return QStringLiteral("success");
        case NoticeKind::Warning:
            return QStringLiteral("warning");
        case NoticeKind::Error:
            return QStringLiteral("error");
        case NoticeKind::Info:
            return QStringLiteral("neutral");
        }
    }
    if (!input_.warningText.trimmed().isEmpty()) {
        return QStringLiteral("warning");
    }
    return QStringLiteral("neutral");
}

bool StatusBarController::noticeOpensLog() const
{
    if (!transientText_.isEmpty()) {
        return transientKind_ == NoticeKind::Warning || transientKind_ == NoticeKind::Error;
    }
    return !input_.warningText.trimmed().isEmpty();
}
