#include "nn/os/os_Thread.h"

#include <string.h>

#include <atomic>

#include "internal.h"
#include "platform.h"
#include "tls.h"

namespace {

// The console gives the game three cores; it sizes its worker pools by this.
const uint64_t CORE_MASK = 0x7;
const int DEFAULT_PRIORITY = 16;
// Game stacks are sized for the console; PC libraries and drivers called from them need more.
const size_t MINIMUM_STACK = 0x100000;

enum State { STATE_CREATED = 1, STATE_RUNNING, STATE_FINISHED, STATE_DESTROYED };

// Lives inside the ThreadType.
struct Thread {
    int state;
    int priority;
    int core;
    nn::os::ThreadFunction function;
    void* argument;
    size_t stackSize;
    pce::platform::ThreadHandle* handle;
    char name[64];
};
static_assert(sizeof(Thread) <= sizeof(nn::os::ThreadType), "Thread fits ThreadType");
static_assert(alignof(Thread) <= alignof(nn::os::ThreadType), "Thread alignment");

Thread* Get(nn::os::ThreadType* thread) { return reinterpret_cast<Thread*>(thread->storage); }
const Thread* Get(const nn::os::ThreadType* thread) { return reinterpret_cast<const Thread*>(thread->storage); }

std::atomic<int> s_ThreadCount{1};
thread_local nn::os::ThreadType* t_Current;
// For the main thread and any the host made.
thread_local nn::os::ThreadType t_Foreign;

void Run(void* argument) {
    nn::os::ThreadType* type = static_cast<nn::os::ThreadType*>(argument);
    Thread* thread = Get(type);
    t_Current = type;
    nn::os::ThreadFunction function;
    void* functionArgument;
    pce::os::Bucket& bucket = pce::os::BucketFor(type);
    {
        std::lock_guard<std::mutex> lock(bucket.mutex);
        function = thread->function;
        functionArgument = thread->argument;
        if (thread->name[0] != '\0') {
            pce::platform::SetCurrentThreadName(thread->name);
        }
    }
    s_ThreadCount++;
    function(functionArgument);
    pce::os::RunTlsDestructors();
    s_ThreadCount--;
    std::lock_guard<std::mutex> lock(bucket.mutex);
    thread->state = STATE_FINISHED;
    bucket.changed.notify_all();
}

}  // namespace

namespace pce {
namespace os {

int ThreadCount() { return s_ThreadCount; }

}  // namespace os
}  // namespace pce

nn::Result nn::os::CreateThread(ThreadType* thread, ThreadFunction function, void* argument, void* stack,
                                size_t stackSize, int priority) {
    return CreateThread(thread, function, argument, stack, stackSize, priority, 0);
}

// The caller's stack goes unused: none of the PC systems lets every one of them run on it.
nn::Result nn::os::CreateThread(ThreadType* thread, ThreadFunction function, void* argument, void* /*stack*/,
                                size_t stackSize, int priority, int idealCore) {
    memset(thread->storage, 0, sizeof(thread->storage));
    Thread* state = Get(thread);
    state->state = STATE_CREATED;
    state->priority = priority;
    state->core = idealCore >= 0 && idealCore < 3 ? idealCore : 0;
    state->function = function;
    state->argument = argument;
    state->stackSize = stackSize < MINIMUM_STACK ? MINIMUM_STACK : stackSize;
    return nn::Result();
}

void nn::os::StartThread(ThreadType* type) {
    Thread* thread = Get(type);
    pce::os::Bucket& bucket = pce::os::BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    if (thread->state != STATE_CREATED) {
        pce::os::Fatal("StartThread on a thread that was not just created (%s)", thread->name);
    }
    thread->state = STATE_RUNNING;
    // The new thread blocks on this lock until the handle is stored.
    thread->handle = pce::platform::StartThread(Run, type, thread->stackSize, thread->priority);
}

// Returns at once for a thread that was never started.
void nn::os::WaitThread(ThreadType* type) {
    Thread* thread = Get(type);
    pce::os::Bucket& bucket = pce::os::BucketFor(type);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    bucket.changed.wait(lock, [thread] { return thread->state != STATE_RUNNING; });
}

// Waits first: the game destroys some workers right after telling them to stop.
void nn::os::DestroyThread(ThreadType* type) {
    WaitThread(type);
    Thread* thread = Get(type);
    if (thread->handle != nullptr) {
        pce::platform::JoinThread(thread->handle);
        thread->handle = nullptr;
    }
    thread->state = STATE_DESTROYED;
}

void nn::os::SetThreadName(ThreadType* type, const char* name) {
    Thread* thread = Get(type);
    pce::os::Bucket& bucket = pce::os::BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    strncpy(thread->name, name, sizeof(thread->name) - 1);
    thread->name[sizeof(thread->name) - 1] = '\0';
    // A running thread other than the caller keeps its old OS name.
    if (type == t_Current) {
        pce::platform::SetCurrentThreadName(thread->name);
    }
}

// Recorded for GetCurrentCoreNumber only: pinning threads to the PC's first cores would hurt.
void nn::os::SetThreadCoreMask(ThreadType* thread, int idealCore, uint64_t /*affinityMask*/) {
    if (idealCore >= 0 && idealCore < 3) {
        Get(thread)->core = idealCore;
    }
}

uint64_t nn::os::GetThreadAvailableCoreMask() { return CORE_MASK; }

int nn::os::GetCurrentCoreNumber() { return Get(GetCurrentThread())->core; }

nn::os::ThreadType* nn::os::GetCurrentThread() {
    if (t_Current == nullptr) {
        Thread* thread = Get(&t_Foreign);
        thread->state = STATE_RUNNING;
        thread->priority = DEFAULT_PRIORITY;
        t_Current = &t_Foreign;
    }
    return t_Current;
}

int nn::os::GetThreadCurrentPriority(const ThreadType* thread) { return Get(thread)->priority; }

void nn::os::YieldThread() { pce::platform::YieldNow(); }

void nn::os::SleepThread(TimeSpan time) {
    if (time.m_NanoSeconds <= 0) {
        pce::platform::YieldNow();
    } else {
        pce::platform::Sleep(time.m_NanoSeconds);
    }
}
