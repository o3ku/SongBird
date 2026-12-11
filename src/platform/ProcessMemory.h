#pragma once

// Hands memory the process no longer uses back to the operating system. Implemented once per
// platform (platform/windows, platform/null for Linux and macOS) and registered in
// src/CMakeLists.txt next to the other platform services. Both calls are cheap enough for the
// UI thread, but they are meant for quiet moments -- after a large background job, or after
// the window went to the tray -- and are debounced by ProcessMemoryTrimCoordinator, never
// called on a timer of their own.
namespace ProcessMemory {

// Decommits the free pages the process heaps are still holding after an allocation peak
// (Windows: HeapSetInformation(HeapOptimizeResources) on every heap, Windows 8.1 and later).
// Committed memory really goes down; nothing that is in use moves. Returns false when the
// platform has nothing to do or refused the request.
bool releaseFreeHeapMemory();

// Removes as many pages as possible from the working set (Windows:
// SetProcessWorkingSetSize(-1, -1)). Only resident memory shrinks, committed memory does not,
// and the pages fault back in when they are touched again -- so this is for a window that has
// just been hidden, once, not something to repeat. Returns false when the platform has
// nothing to do or refused the request.
bool trimWorkingSet();

} // namespace ProcessMemory
