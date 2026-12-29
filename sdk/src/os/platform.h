// What the OS has to supply for threads; one implementation per system (thread_win32.cpp, thread_posix.cpp).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace pce {
namespace platform {

typedef void (*ThreadEntry)(void* argument);
struct ThreadHandle;

// Starts a thread. `priority` is the console's: 0 is the most urgent, 16 the normal one, 31 the least.
ThreadHandle* StartThread(ThreadEntry entry, void* argument, size_t stackSize, int priority);
// Waits for the thread to end and releases the handle.
void JoinThread(ThreadHandle* handle);
void SetCurrentThreadName(const char* name);
void YieldNow();
void Sleep(int64_t nanoseconds);

}  // namespace platform
}  // namespace pce
