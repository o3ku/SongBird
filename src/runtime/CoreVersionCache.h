#pragma once

#include <functional>

#include <QString>

// The version a core executable reports, remembered per binary.
//
// Asking a core for its version means starting it (`xray version`), which ran synchronously on
// the GUI thread on every Xray start and on every speed-test run. The answer depends only on
// the binary, so it is cached under the binary's identity: absolute path, last-modified time
// and size. A core update replaces the file and therefore changes the key; nothing has to
// invalidate the cache by hand. Only a non-empty answer is cached, so a probe that failed once
// is retried next time instead of being remembered as "no version".
//
// Process-wide and thread-safe: the speed-test runners call it from worker threads.
namespace CoreVersionCache {

// The cached version for `program`, or the result of `probe()` (cached when non-empty). An
// empty or missing program is never cached and returns `probe()` as-is.
QString versionFor(const QString& program, const std::function<QString()>& probe);

// Test seam: forget every cached version.
void clear();

} // namespace CoreVersionCache
