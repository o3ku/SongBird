#include "platform/ProcessMemory.h"

// Linux and macOS: the allocators there return large free blocks on their own and there is
// no user-visible working-set figure to trim, so both requests are no-ops.
namespace ProcessMemory {

bool releaseFreeHeapMemory()
{
    return false;
}

bool trimWorkingSet()
{
    return false;
}

} // namespace ProcessMemory
