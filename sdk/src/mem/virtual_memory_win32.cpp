#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <new>
#include <stdio.h>
#include <windows.h>
#include <psapi.h>

#include "virtual_memory.h"

namespace pce {
namespace platform {

void* Reserve(size_t size) { return VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS); }
bool Commit(void* address, size_t size) { return VirtualAlloc(address, size, MEM_COMMIT, PAGE_READWRITE) != nullptr; }
void Decommit(void* address, size_t size) { VirtualFree(address, size, MEM_DECOMMIT); }
void Release(void* address, size_t /*size*/) { VirtualFree(address, 0, MEM_RELEASE); }

}  // namespace platform
}  // namespace pce


namespace pce {
namespace gfx {

[[noreturn]] void ThrowNoMemory(size_t bytes);
void ThrowNoMemory(size_t bytes) {
    MEMORYSTATUSEX all = {sizeof(all)};
    GlobalMemoryStatusEx(&all);
    PROCESS_MEMORY_COUNTERS own = {sizeof(own)};
    K32GetProcessMemoryInfo(GetCurrentProcess(), &own, sizeof(own));
    fprintf(stderr, "[memory] none for %llu bytes: the program has %llu MB, %llu of the computer's %llu MB can still be had\n",
            static_cast<unsigned long long>(bytes), static_cast<unsigned long long>(own.PagefileUsage >> 20),
            static_cast<unsigned long long>(all.ullAvailPageFile >> 20), static_cast<unsigned long long>(all.ullTotalPageFile >> 20));
    throw std::bad_alloc();
}

}  // namespace gfx
}  // namespace pce

#endif
