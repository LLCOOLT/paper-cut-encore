// macOS, iOS, Android and Linux. Not yet built or tested on any of them.
#ifndef _WIN32

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <time.h>

#include "internal.h"
#include "platform.h"

namespace pce {
namespace platform {

struct ThreadHandle {
    pthread_t thread;
    ThreadEntry entry;
    void* argument;
};

namespace {

void* Run(void* argument) {
    ThreadHandle* handle = static_cast<ThreadHandle*>(argument);
    handle->entry(handle->argument);
    return nullptr;
}

}  // namespace

ThreadHandle* StartThread(ThreadEntry entry, void* argument, size_t stackSize, int /*priority*/) {
    ThreadHandle* handle = static_cast<ThreadHandle*>(malloc(sizeof(ThreadHandle)));
    if (handle == nullptr) {
        os::Fatal("no memory for a thread");
    }
    handle->entry = entry;
    handle->argument = argument;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, (stackSize + 0xffff) & ~static_cast<size_t>(0xffff));
    int error = pthread_create(&handle->thread, &attributes, Run, handle);
    pthread_attr_destroy(&attributes);
    if (error != 0) {
        os::Fatal("cannot start a thread (error %d)", error);
    }
    return handle;
}

void JoinThread(ThreadHandle* handle) {
    pthread_join(handle->thread, nullptr);
    free(handle);
}

void SetCurrentThreadName(const char* name) {
#ifdef __APPLE__
    pthread_setname_np(name);
#else
    char shortName[16] = {};
    for (int i = 0; i < 15 && name[i] != '\0'; i++) {
        shortName[i] = name[i];
    }
    pthread_setname_np(pthread_self(), shortName);
#endif
}

void YieldNow() { sched_yield(); }

void Sleep(int64_t nanoseconds) {
    timespec left = {static_cast<time_t>(nanoseconds / 1000000000), static_cast<long>(nanoseconds % 1000000000)};
    while (nanosleep(&left, &left) != 0 && errno == EINTR) {
    }
}

}  // namespace platform
}  // namespace pce

#endif
