#pragma once

#include <QString>

// Move of the per-user log data between data directories: out of the
// doubled legacy location (AppData/Roaming/SongBird/SongBird) and the
// single-level roaming one (AppData/Roaming/SongBird) into the local one
// (AppData/Local/SongBird). See AppPaths::localDataDirectory().
//
// Only the two things that ever lived there move: the logs/ directory's files and
// shutdown-hang.log. Anything else found in the legacy directory is left exactly
// where it is -- this migration does not get to decide what unknown files mean.
//
// The rules are chosen so a failure can never lose data:
//  - a file is moved only when its target name is free; on a name conflict the
//    legacy file is kept under a ".legacy-<date>" name instead of overwriting;
//  - a file that cannot be moved stays in place and is retried on the next start;
//  - directories are removed only when empty, never recursively.
// That makes the migration idempotent: running it on every startup is a no-op once
// the legacy directory is gone, and downgrading then upgrading again re-migrates
// whatever the old version wrote without clobbering the new location's files.
//
// Both directories are parameters rather than read from AppPaths here, so tests
// point it at temporary directories instead of the real application data directory.
namespace AppDataMigration {

struct Result {
    int movedFiles = 0;
    // Files kept under a ".legacy-<date>" name because the target already existed.
    int keptConflicts = 0;
    bool legacyDirectoryRemoved = false;
};

Result migrateLegacyAppData(const QString& legacyDirectory, const QString& currentDirectory);

} // namespace AppDataMigration
