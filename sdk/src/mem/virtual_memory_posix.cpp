// macOS, iOS, Android and Linux. Not yet built or tested on any of them.
#ifndef _WIN32

#include <new>
#include <stdio.h>
#include <sys/mman.h>

#include "virtual_memory.h"

namespace pce {
namespace platform {

void* Reserve(size_t size) {
    void* address = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return address == MAP_FAILED ? nullptr : address;
}
#ifdef __APPLE__
// There MADV_DONTNEED leaves the pages counted as the program's, and a phone ends a program that has too many: only
// this pair gives them back and takes them again.
bool Commit(void* address, size_t size) {
    if (mprotect(address, size, PROT_READ | PROT_WRITE) != 0) {
        return false;
    }
    madvise(address, size, MADV_FREE_REUSE);
    return true;
}
void Decommit(void* address, size_t size) { madvise(address, size, MADV_FREE_REUSABLE); }
#else
bool Commit(void* address, size_t size) { return mprotect(address, size, PROT_READ | PROT_WRITE) == 0; }
void Decommit(void* address, size_t size) { madvise(address, size, MADV_DONTNEED); }
#endif
void Release(void* address, size_t size) { munmap(address, size); }

}  // namespace platform
}  // namespace pce


namespace pce {
namespace gfx {

[[noreturn]] void ThrowNoMemory(size_t bytes);
void ThrowNoMemory(size_t bytes) {
    fprintf(stderr, "[memory] none for %zu bytes\n", bytes);
    throw std::bad_alloc();
}

}  // namespace gfx
}  // namespace pce

#endif
