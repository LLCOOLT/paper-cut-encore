#include "nn/os/os_Fiber.h"

#include <string.h>

#include "fiber_platform.h"
#include "internal.h"

namespace {

// Lives inside the FiberType.
struct Fiber {
    void* native;
    nn::os::FiberFunction function;
    void* argument;
    nn::os::FiberType* previous;  // who last switched to it
    bool finished;
};
static_assert(sizeof(Fiber) <= sizeof(nn::os::FiberType), "Fiber fits FiberType");

Fiber* Get(nn::os::FiberType* fiber) { return reinterpret_cast<Fiber*>(fiber->_state); }

thread_local nn::os::FiberType* t_Current;
// Stands for the thread's own stack.
alignas(8) thread_local nn::os::FiberType t_Thread;

nn::os::FiberType* Current() {
    if (t_Current == nullptr) {
        Get(&t_Thread)->native = pce::platform::ThreadAsFiber();
        t_Current = &t_Thread;
    }
    return t_Current;
}

void Run(void* argument) {
    Fiber* fiber = Get(static_cast<nn::os::FiberType*>(argument));
    nn::os::FiberType* next = fiber->function(fiber->argument);
    fiber->finished = true;
    nn::os::SwitchToFiber(next);
    pce::os::Fatal("switched to a fiber that had ended");
}

}  // namespace

// The caller's stack goes unused: the system makes fiber stacks itself.
void nn::os::InitializeFiber(FiberType* fiber, FiberFunction function, void* argument, void* /*stack*/,
                             size_t stackSize, int /*option*/) {
    memset(fiber->_state, 0, sizeof(fiber->_state));
    Fiber* state = Get(fiber);
    state->function = function;
    state->argument = argument;
    state->native = pce::platform::CreateFiber(stackSize, Run, fiber);
}

void nn::os::FinalizeFiber(FiberType* fiber) {
    Fiber* state = Get(fiber);
    if (fiber == t_Current) {
        pce::os::Fatal("a fiber cannot finalise itself");
    }
    if (state->native != nullptr) {
        pce::platform::DeleteFiber(state->native);
        state->native = nullptr;
    }
}

// Null means back to whoever switched to the running fiber.
void nn::os::SwitchToFiber(FiberType* fiber) {
    FiberType* current = Current();
    if (fiber == nullptr) {
        fiber = Get(current)->previous;
        if (fiber == nullptr) {
            pce::os::Fatal("SwitchToFiber(null) outside a fiber");
        }
    } else {
        if (fiber == current) {
            return;
        }
        if (Get(fiber)->finished || Get(fiber)->native == nullptr) {
            pce::os::Fatal("switch to a fiber that has ended");
        }
        Get(fiber)->previous = current;
    }
    t_Current = fiber;
    pce::platform::SwitchFiber(Get(current)->native, Get(fiber)->native);
}
