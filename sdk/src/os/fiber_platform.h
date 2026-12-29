// Stack switching; one implementation per system.
#pragma once

#include <stddef.h>

namespace pce {
namespace platform {

typedef void (*FiberEntry)(void* argument);

// A handle for the calling thread's own stack, so that fibers can switch back to it.
void* ThreadAsFiber();
// A new stack of `stackSize` bytes that runs entry(argument) when first switched to. entry must not return.
void* CreateFiber(size_t stackSize, FiberEntry entry, void* argument);
void SwitchFiber(void* from, void* to);
void DeleteFiber(void* fiber);

}  // namespace platform
}  // namespace pce
