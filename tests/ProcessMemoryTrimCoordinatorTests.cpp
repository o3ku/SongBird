#include <QtTest>

#include <QWidget>

#include "app/ProcessMemoryTrimCoordinator.h"
#include "platform/ProcessMemory.h"

namespace {

struct Counters {
    int heapReleases = 0;
    int workingSetTrims = 0;
    int pixmapCacheClears = 0;
};

ProcessMemoryTrimCoordinator::Operations countingOperations(Counters& counters)
{
    return ProcessMemoryTrimCoordinator::Operations{
        [&counters]() { ++counters.heapReleases; },
        [&counters]() { ++counters.workingSetTrims; },
        [&counters]() { ++counters.pixmapCacheClears; }};
}

// Short enough to keep the suite fast, with gaps wide enough that a loaded CI box cannot fire
// two of them in the wrong order.
ProcessMemoryTrimCoordinator::Timing fastTiming()
{
    ProcessMemoryTrimCoordinator::Timing timing;
    timing.heapReleaseDelayMs = 20;
    timing.heapReleaseMinimumIntervalMs = 400;
    timing.hiddenTrimDelayMs = 150;
    return timing;
}

} // namespace

class ProcessMemoryTrimCoordinatorTests : public QObject {
    Q_OBJECT

private slots:
    void finishedBackgroundTaskReleasesTheHeapOnce();
    void progressUpdatesWhileRunningDoNotReleaseTheHeap();
    void releasesInsideTheMinimumIntervalAreDeferredNotDropped();
    void hidingTheWindowClearsThePixmapCacheAndTrimsOnceAfterTheDelay();
    void showingTheWindowAgainCancelsThePendingTrim();
    void minimizedWindowIsNotTreatedAsHidden();
    void productionDefaultsAreDebouncedAndNotPeriodic();
    void nullPlatformCallsAreSafeNoOps();
};

void ProcessMemoryTrimCoordinatorTests::finishedBackgroundTaskReleasesTheHeapOnce()
{
    Counters counters;
    ProcessMemoryTrimCoordinator coordinator(countingOperations(counters), fastTiming());

    coordinator.noteBackgroundTaskRunning(true);
    coordinator.noteBackgroundTaskRunning(false);
    // A burst of finishes inside the debounce window collapses into one release.
    coordinator.noteBackgroundTaskRunning(true);
    coordinator.noteBackgroundTaskRunning(false);

    QTRY_COMPARE(counters.heapReleases, 1);
    QTest::qWait(100);
    QCOMPARE(counters.heapReleases, 1);
    QCOMPARE(counters.workingSetTrims, 0);
    QCOMPARE(counters.pixmapCacheClears, 0);
}

void ProcessMemoryTrimCoordinatorTests::progressUpdatesWhileRunningDoNotReleaseTheHeap()
{
    Counters counters;
    ProcessMemoryTrimCoordinator coordinator(countingOperations(counters), fastTiming());

    // BackgroundTaskCoordinator re-emits runningChanged(true) on every progress step, and
    // emits runningChanged(false) at startup with nothing running; neither is a finish.
    coordinator.noteBackgroundTaskRunning(false);
    coordinator.noteBackgroundTaskRunning(true);
    coordinator.noteBackgroundTaskRunning(true);
    coordinator.noteBackgroundTaskRunning(true);
    QTest::qWait(100);
    QCOMPARE(counters.heapReleases, 0);

    coordinator.noteBackgroundTaskRunning(false);
    QTRY_COMPARE(counters.heapReleases, 1);
}

void ProcessMemoryTrimCoordinatorTests::releasesInsideTheMinimumIntervalAreDeferredNotDropped()
{
    Counters counters;
    const ProcessMemoryTrimCoordinator::Timing timing = fastTiming();
    ProcessMemoryTrimCoordinator coordinator(countingOperations(counters), timing);

    coordinator.requestHeapRelease();
    QTRY_COMPARE(counters.heapReleases, 1);

    QElapsedTimer sinceSecondRequest;
    sinceSecondRequest.start();
    coordinator.requestHeapRelease();
    QTest::qWait(100);
    QCOMPARE(counters.heapReleases, 1);
    QTRY_COMPARE_WITH_TIMEOUT(counters.heapReleases, 2, 3000);
    // It waited for the interval, not just the debounce delay.
    QVERIFY(sinceSecondRequest.elapsed() >= timing.heapReleaseMinimumIntervalMs - 150);
}

void ProcessMemoryTrimCoordinatorTests::hidingTheWindowClearsThePixmapCacheAndTrimsOnceAfterTheDelay()
{
    Counters counters;
    ProcessMemoryTrimCoordinator coordinator(countingOperations(counters), fastTiming());
    QWidget window;
    coordinator.watchWindow(&window);
    window.show();
    QCoreApplication::processEvents();

    window.hide();
    QCOMPARE(counters.pixmapCacheClears, 1);
    QVERIFY(coordinator.isHiddenTrimPending());
    QCOMPARE(counters.workingSetTrims, 0);

    QTRY_COMPARE(counters.workingSetTrims, 1);
    // The heap is released before (or at) the trim, so the trim never pushes out free pages.
    QVERIFY(counters.heapReleases >= 1);

    // Staying hidden does not trim again: the trim is once per hide, never periodic.
    QTest::qWait(400);
    QCOMPARE(counters.workingSetTrims, 1);
    QCOMPARE(counters.pixmapCacheClears, 1);
    QVERIFY(!coordinator.isHiddenTrimPending());

    // A second round trip through the tray trims once more.
    window.show();
    QCoreApplication::processEvents();
    window.hide();
    QTRY_COMPARE(counters.workingSetTrims, 2);
    QCOMPARE(counters.pixmapCacheClears, 2);
}

void ProcessMemoryTrimCoordinatorTests::showingTheWindowAgainCancelsThePendingTrim()
{
    Counters counters;
    ProcessMemoryTrimCoordinator coordinator(countingOperations(counters), fastTiming());
    QWidget window;
    coordinator.watchWindow(&window);
    window.show();
    QCoreApplication::processEvents();

    window.hide();
    QVERIFY(coordinator.isHiddenTrimPending());
    window.show();
    QCoreApplication::processEvents();
    QVERIFY(!coordinator.isHiddenTrimPending());

    QTest::qWait(400);
    QCOMPARE(counters.workingSetTrims, 0);
}

void ProcessMemoryTrimCoordinatorTests::minimizedWindowIsNotTreatedAsHidden()
{
    Counters counters;
    ProcessMemoryTrimCoordinator coordinator(countingOperations(counters), fastTiming());
    QWidget window;
    coordinator.watchWindow(&window);
    window.show();
    QCoreApplication::processEvents();

    // What a platform sends when the window is minimized: a spontaneous hide while the widget
    // stays visible. Windows trims a minimized window by itself.
    QHideEvent hideEvent;
    QCoreApplication::sendEvent(&window, &hideEvent);
    QVERIFY(window.isVisible());
    QVERIFY(!coordinator.isHiddenTrimPending());
    QCOMPARE(counters.pixmapCacheClears, 0);
}

void ProcessMemoryTrimCoordinatorTests::productionDefaultsAreDebouncedAndNotPeriodic()
{
    const ProcessMemoryTrimCoordinator::Timing defaults;
    QVERIFY(defaults.heapReleaseDelayMs > 0);
    QVERIFY(defaults.heapReleaseMinimumIntervalMs >= 60 * 1000);
    QCOMPARE(defaults.hiddenTrimDelayMs, 15 * 1000);
}

void ProcessMemoryTrimCoordinatorTests::nullPlatformCallsAreSafeNoOps()
{
#if defined(Q_OS_WIN)
    QSKIP("The Windows implementation is real; this pins the no-op stand-in.");
#else
    QVERIFY(!ProcessMemory::releaseFreeHeapMemory());
    QVERIFY(!ProcessMemory::trimWorkingSet());
#endif
}

QTEST_MAIN(ProcessMemoryTrimCoordinatorTests)
#include "ProcessMemoryTrimCoordinatorTests.moc"
