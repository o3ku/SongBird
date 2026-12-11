#include "app/ProcessMemoryTrimCoordinator.h"

#include <algorithm>
#include <utility>

#include <QEvent>
#include <QTimer>
#include <QWidget>

ProcessMemoryTrimCoordinator::ProcessMemoryTrimCoordinator(Operations operations, QObject* parent)
    : ProcessMemoryTrimCoordinator(std::move(operations), Timing{}, parent)
{
}

ProcessMemoryTrimCoordinator::ProcessMemoryTrimCoordinator(Operations operations, Timing timing, QObject* parent)
    : QObject(parent)
    , operations_(std::move(operations))
    , timing_(timing)
    , heapReleaseTimer_(new QTimer(this))
    , hiddenTrimTimer_(new QTimer(this))
{
    heapReleaseTimer_->setSingleShot(true);
    connect(heapReleaseTimer_, &QTimer::timeout, this, &ProcessMemoryTrimCoordinator::releaseHeapNow);
    hiddenTrimTimer_->setSingleShot(true);
    hiddenTrimTimer_->setInterval(timing_.hiddenTrimDelayMs);
    connect(hiddenTrimTimer_, &QTimer::timeout, this, &ProcessMemoryTrimCoordinator::trimHiddenWindow);
}

void ProcessMemoryTrimCoordinator::watchWindow(QWidget* window)
{
    if (window_ != nullptr) {
        window_->removeEventFilter(this);
    }
    window_ = window;
    if (window_ != nullptr) {
        window_->installEventFilter(this);
    }
}

void ProcessMemoryTrimCoordinator::noteBackgroundTaskRunning(bool running)
{
    // runningChanged is re-emitted on every progress update, so only the edge counts.
    const bool finished = backgroundTaskRunning_ && !running;
    backgroundTaskRunning_ = running;
    if (finished) {
        requestHeapRelease();
    }
}

void ProcessMemoryTrimCoordinator::requestHeapRelease()
{
    if (heapReleaseTimer_->isActive()) {
        return;
    }

    int delayMs = timing_.heapReleaseDelayMs;
    if (sinceLastHeapRelease_.isValid()) {
        const qint64 remaining = timing_.heapReleaseMinimumIntervalMs - sinceLastHeapRelease_.elapsed();
        delayMs = std::max<qint64>(delayMs, remaining);
    }
    heapReleaseTimer_->start(std::max(0, delayMs));
}

void ProcessMemoryTrimCoordinator::noteWindowHidden()
{
    if (windowHidden_) {
        return;
    }
    windowHidden_ = true;

    // The pixmap cache only feeds widgets that are not being painted now; it refills on the
    // next show. Dropping it first means the heap release below can return its pages.
    if (operations_.clearPixmapCache) {
        operations_.clearPixmapCache();
    }
    requestHeapRelease();
    hiddenTrimTimer_->start();
}

void ProcessMemoryTrimCoordinator::noteWindowShown()
{
    windowHidden_ = false;
    hiddenTrimTimer_->stop();
}

bool ProcessMemoryTrimCoordinator::isHiddenTrimPending() const
{
    return hiddenTrimTimer_->isActive();
}

bool ProcessMemoryTrimCoordinator::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == window_ && window_ != nullptr) {
        if (event->type() == QEvent::Hide && !window_->isVisible()) {
            noteWindowHidden();
        } else if (event->type() == QEvent::Show) {
            noteWindowShown();
        }
    }
    return QObject::eventFilter(watched, event);
}

void ProcessMemoryTrimCoordinator::releaseHeapNow()
{
    sinceLastHeapRelease_.start();
    if (operations_.releaseFreeHeapMemory) {
        operations_.releaseFreeHeapMemory();
    }
}

void ProcessMemoryTrimCoordinator::trimHiddenWindow()
{
    if (!windowHidden_ || (window_ != nullptr && window_->isVisible())) {
        return;
    }
    // Release first so the pages the trim pushes out are the ones still in use, not free ones
    // the heap would otherwise keep committed. Bypasses the debounce: this runs once per hide.
    if (heapReleaseTimer_->isActive()) {
        heapReleaseTimer_->stop();
        releaseHeapNow();
    }
    if (operations_.trimWorkingSet) {
        operations_.trimWorkingSet();
    }
}
