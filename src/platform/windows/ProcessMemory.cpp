#include "platform/ProcessMemory.h"

#include <windows.h>

namespace {

// HeapOptimizeResources and its information block are only declared by winnt.h when
// NTDDI_VERSION targets Windows 8.1 (with the spring 2014 update) or later, which depends on
// whatever _WIN32_WINNT the including translation unit ended up with. The values are part of
// the documented ABI, so they are spelled out here instead of depending on that.
constexpr HEAP_INFORMATION_CLASS kHeapOptimizeResources = static_cast<HEAP_INFORMATION_CLASS>(3);
constexpr DWORD kHeapOptimizeResourcesCurrentVersion = 1;

struct HeapOptimizeResourcesInformation {
    DWORD Version;
    DWORD Flags;
};

} // namespace

namespace ProcessMemory {

bool releaseFreeHeapMemory()
{
    // A null heap handle applies the request to every heap of the process (the CRT heap Qt
    // allocates from included). Older systems reject the information class with
    // ERROR_INVALID_PARAMETER, which is harmless.
    HeapOptimizeResourcesInformation information{kHeapOptimizeResourcesCurrentVersion, 0};
    return HeapSetInformation(nullptr, kHeapOptimizeResources, &information, sizeof(information)) != FALSE;
}

bool trimWorkingSet()
{
    // (SIZE_T)-1 for both limits is the documented "remove as many pages as possible" request.
    return SetProcessWorkingSetSize(
               GetCurrentProcess(),
               static_cast<SIZE_T>(-1),
               static_cast<SIZE_T>(-1))
        != FALSE;
}

} // namespace ProcessMemory
