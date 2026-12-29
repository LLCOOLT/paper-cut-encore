// The game's replacements for the global allocation functions, all through mem::g_Manager.
// On Apple platforms (macOS/iOS), libc++.1.dylib is a mandatory dynamic system library whose
// std::string/filesystem internals allocate and free via system malloc/free, so global new/delete
// must use malloc/free to stay ABI-compatible in both directions.

#include <stddef.h>
#ifdef __APPLE__
#include <stdlib.h>
#endif

#include "mem/manager.h"

/** Takes memory from the first heap. */
void* operator new(size_t size) {
#ifdef __APPLE__
    return malloc(size ? size : 1);
#else
    return mem::g_Manager->Alloc(size, 0x10, 0);
#endif
}

/** Takes memory from the first heap. */
void* operator new[](size_t size) {
#ifdef __APPLE__
    return malloc(size ? size : 1);
#else
    return mem::g_Manager->Alloc(size, 0x10, 0);
#endif
}

/** Gives memory back to the owning heap (or system free on Apple for malloc-backed allocations); null is allowed. */
void operator delete(void* ptr) noexcept {
    if (ptr == nullptr) {
        return;
    }
#ifdef __APPLE__
    if (mem::g_Manager != nullptr && mem::g_Manager->FreeIfOwned(ptr)) {
        return;
    }
    free(ptr);
#else
    if (mem::g_Manager != nullptr && mem::g_Manager->FreeIfOwned(ptr)) {
        return;
    }
    mem::g_Manager->Free(ptr);
#endif
}

/** Gives memory back to the owning heap (or system free on Apple for malloc-backed allocations); null is allowed. */
void operator delete[](void* ptr) noexcept {
    if (ptr == nullptr) {
        return;
    }
#ifdef __APPLE__
    if (mem::g_Manager != nullptr && mem::g_Manager->FreeIfOwned(ptr)) {
        return;
    }
    free(ptr);
#else
    if (mem::g_Manager != nullptr && mem::g_Manager->FreeIfOwned(ptr)) {
        return;
    }
    mem::g_Manager->Free(ptr);
#endif
}

void operator delete(void* ptr, size_t) noexcept { ::operator delete(ptr); }
void operator delete[](void* ptr, size_t) noexcept { ::operator delete[](ptr); }
