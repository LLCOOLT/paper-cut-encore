#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <stdlib.h>

#include "fiber_platform.h"
#include "internal.h"

namespace pce {
namespace platform {

namespace {

struct Fiber {
    void* handle;
    FiberEntry entry;
    void* argument;
};

void WINAPI Run(void* parameter) {
    Fiber* fiber = static_cast<Fiber*>(parameter);
    fiber->entry(fiber->argument);
    os::Fatal("a fiber's entry returned");
}

Fiber* NewFiber() {
    Fiber* fiber = static_cast<Fiber*>(calloc(1, sizeof(Fiber)));
    if (fiber == nullptr) {
        os::Fatal("no memory for a fiber");
    }
    return fiber;
}

}  // namespace

void* ThreadAsFiber() {
    static thread_local Fiber self;
    if (self.handle == nullptr) {
        self.handle = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
        if (self.handle == nullptr) {
            os::Fatal("cannot turn the thread into a fiber (error %lu)", GetLastError());
        }
    }
    return &self;
}

void* CreateFiber(size_t stackSize, FiberEntry entry, void* argument) {
    Fiber* fiber = NewFiber();
    fiber->entry = entry;
    fiber->argument = argument;
    // Reserves the whole size but commits only what gets used.
    fiber->handle = CreateFiberEx(0x10000, stackSize, FIBER_FLAG_FLOAT_SWITCH, Run, fiber);
    if (fiber->handle == nullptr) {
        os::Fatal("cannot create a fiber of %zu bytes (error %lu)", stackSize, GetLastError());
    }
    return fiber;
}

void SwitchFiber(void* /*from*/, void* to) { SwitchToFiber(static_cast<Fiber*>(to)->handle); }

void DeleteFiber(void* fiber) {
    ::DeleteFiber(static_cast<Fiber*>(fiber)->handle);
    free(fiber);
}

}  // namespace platform
}  // namespace pce

#endif
