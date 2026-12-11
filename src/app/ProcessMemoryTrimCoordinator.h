#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QObject>

class QTimer;
class QWidget;

// Decides when the process hands memory back to the system, so the platform calls in
// platform/ProcessMemory.h stay plain one-shot functions.
//
// Two moments matter:
//   * a background job just finished (subscription update or import, speed test, core/geo/app
//     download): the heap is left holding the free pages of that job's allocation peak, so the
//     free pages are released -- debounced, and at most once per minimum interval however many
//     jobs finish in a row;
//   * the window went to the tray: the pixmap cache is dropped and the heap is released at
//     once, and the working set is trimmed a single time once the window has stayed hidden
//     for the trim delay. Showing the window again before then cancels the trim. Nothing here
//     repeats on a timer while the window stays hidden: a periodic trim only buys page faults.
class ProcessMemoryTrimCoordinator final : public QObject
{
    Q_OBJECT

public:
    struct Operations {
        std::function<void()> releaseFreeHeapMemory;
        std::function<void()> trimWorkingSet;
        std::function<void()> clearPixmapCache;
    };

    struct Timing {
        // How long a burst of finished jobs is collected into one release.
        int heapReleaseDelayMs = 2000;
        // The shortest gap between two releases; a request inside it is deferred, not dropped.
        int heapReleaseMinimumIntervalMs = 60 * 1000;
        // How long the window has to stay hidden before the working set is trimmed.
        int hiddenTrimDelayMs = 15 * 1000;
    };

    explicit ProcessMemoryTrimCoordinator(Operations operations, QObject* parent = nullptr);
    ProcessMemoryTrimCoordinator(Operations operations, Timing timing, QObject* parent = nullptr);

    // Follows the window's own show/hide events, which covers every way it reaches the tray
    // (close button, tray menu, start hidden). A minimized window stays visible and is left to
    // the system, which trims minimized windows on its own.
    void watchWindow(QWidget* window);

    // Fed from BackgroundTaskCoordinator::runningChanged; a running -> idle edge requests a
    // heap release.
    void noteBackgroundTaskRunning(bool running);

    void requestHeapRelease();
    void noteWindowHidden();
    void noteWindowShown();

    bool isHiddenTrimPending() const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void releaseHeapNow();
    void trimHiddenWindow();

    Operations operations_;
    Timing timing_;
    QTimer* heapReleaseTimer_ = nullptr;
    QTimer* hiddenTrimTimer_ = nullptr;
    QElapsedTimer sinceLastHeapRelease_;
    QWidget* window_ = nullptr;
    bool backgroundTaskRunning_ = false;
    bool windowHidden_ = false;
};
