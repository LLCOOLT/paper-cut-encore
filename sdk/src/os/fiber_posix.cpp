// POSIX fiber implementation using a dedicated mmap stack with guard page and fiber_switch.S.
// Works identically on Linux, macOS, Android, and iOS (x86_64 and arm64).
#ifndef _WIN32

#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#include "fiber_platform.h"
#include "internal.h"

extern "C" void pce_fiber_switch(void** fromSp, void* toSp);

namespace pce {
namespace platform {

namespace {

struct Fiber {
    void* sp;
    void* mapping;
    size_t mappingSize;
    FiberEntry entry;
    void* argument;
};

#if defined(__x86_64__)
// On x86_64, the trampoline runs right after `ret` from pce_fiber_switch with the Fiber* in r12.
extern "C" void pce_fiber_trampoline_x64();
asm(
    ".text\n"
    ".globl "
#if defined(__APPLE__)
    "_pce_fiber_trampoline_x64\n_pce_fiber_trampoline_x64:\n"
#else
    "pce_fiber_trampoline_x64\npce_fiber_trampoline_x64:\n"
#endif
    "movq %r12, %rdi\n"
    "call "
#if defined(__APPLE__)
    "_pce_fiber_enter\n"
#else
    "pce_fiber_enter\n"
#endif
    "ud2\n");
#elif defined(__aarch64__)
extern "C" void pce_fiber_trampoline_arm64();
asm(
    ".text\n"
    ".align 2\n"
    ".globl "
#if defined(__APPLE__)
    "_pce_fiber_trampoline_arm64\n_pce_fiber_trampoline_arm64:\n"
#else
    "pce_fiber_trampoline_arm64\npce_fiber_trampoline_arm64:\n"
#endif
    "mov x0, x19\n"
    "bl "
#if defined(__APPLE__)
    "_pce_fiber_enter\n"
#else
    "pce_fiber_enter\n"
#endif
    "brk #0\n");
#endif

extern "C" [[noreturn]] void pce_fiber_enter(Fiber* fiber) {
    fiber->entry(fiber->argument);
    os::Fatal("a fiber's entry returned");
}

size_t GetPageSize() {
    static const size_t s_Page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
    return s_Page > 0 ? s_Page : 4096;
}

}  // namespace

void* ThreadAsFiber() {
    static thread_local Fiber self = {};
    return &self;
}

void* CreateFiber(size_t stackSize, FiberEntry entry, void* argument) {
    const size_t page = GetPageSize();
    if (stackSize < 64 * 1024) {
        stackSize = 64 * 1024;
    }
    const size_t usable = (stackSize + page - 1) & ~(page - 1);
    const size_t total = usable + page;  // bottom guard page

    void* mapping = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (mapping == MAP_FAILED) {
        os::Fatal("cannot allocate fiber stack of %zu bytes", total);
    }
    mprotect(mapping, page, PROT_NONE);

    Fiber* fiber = static_cast<Fiber*>(calloc(1, sizeof(Fiber)));
    if (fiber == nullptr) {
        munmap(mapping, total);
        os::Fatal("no memory for a fiber");
    }
    fiber->mapping = mapping;
    fiber->mappingSize = total;
    fiber->entry = entry;
    fiber->argument = argument;

    uint8_t* top = static_cast<uint8_t*>(mapping) + total;
    // Ensure 16-byte stack alignment.
    top = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(top) & ~static_cast<uintptr_t>(15));

#if defined(__x86_64__)
    // Push return address + saved registers + mxcsr/fcw matching pce_fiber_switch layout.
    // On entry to pce_fiber_trampoline_x64 via `ret`, rsp must be 8 mod 16 (SysV ABI),
    // so place dummy return slot / trampoline address at top - 8 (16-byte aligned before push).
    uint64_t* frame = reinterpret_cast<uint64_t*>(top);
    *--frame = 0;  // padding to maintain ABI alignment across trampoline call
    *--frame = reinterpret_cast<uint64_t>(pce_fiber_trampoline_x64);
    *--frame = 0;                                    // rbp
    *--frame = 0;                                    // rbx
    *--frame = reinterpret_cast<uint64_t>(fiber);    // r12 -> Fiber* argument
    *--frame = 0;                                    // r13
    *--frame = 0;                                    // r14
    *--frame = 0;                                    // r15
    // mxcsr (default 0x1f80) in low 32 bits, x87 fcw (default 0x037f) in high 32 bits
    *--frame = (UINT64_C(0x037f) << 32) | UINT64_C(0x1f80);
    fiber->sp = frame;
#elif defined(__aarch64__)
    uint64_t* frame = reinterpret_cast<uint64_t*>(top - 160);
    for (int i = 0; i < 20; i++) {
        frame[i] = 0;
    }
    frame[0] = reinterpret_cast<uint64_t>(fiber);                     // x19 -> Fiber* argument
    frame[11] = reinterpret_cast<uint64_t>(pce_fiber_trampoline_arm64); // x30 (lr)
    fiber->sp = frame;
#else
#error "Unsupported architecture for POSIX fibers"
#endif

    return fiber;
}

void SwitchFiber(void* from, void* to) {
    pce_fiber_switch(&static_cast<Fiber*>(from)->sp, static_cast<Fiber*>(to)->sp);
}

void DeleteFiber(void* fiberPtr) {
    Fiber* fiber = static_cast<Fiber*>(fiberPtr);
    if (fiber->mapping != nullptr) {
        munmap(fiber->mapping, fiber->mappingSize);
    }
    free(fiber);
}

}  // namespace platform
}  // namespace pce

#endif
