#include "internal.h"

#include "pce/system.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include <new>

namespace {
std::atomic<int64_t> s_StepClock(0);  // 0: real time
}  // namespace

namespace pce {
namespace os {

void Fatal(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    fputs("fatal: ", stderr);
    vfprintf(stderr, format, arguments);
    fputc('\n', stderr);
    va_end(arguments);
    fflush(stderr);
    abort();
}

namespace {

const size_t BUCKET_COUNT = 61;

struct Table {
    Bucket buckets[BUCKET_COUNT];
};

}  // namespace

Bucket& BucketFor(const void* object) {
    // Never destroyed: threads are still waiting when the program exits. Built on first use, because the game's
    // static constructors make mutexes; in static storage, because operator new belongs to the game.
    alignas(Table) static unsigned char storage[sizeof(Table)];
    static Table* table = new (storage) Table;
    return table->buckets[(reinterpret_cast<uintptr_t>(object) >> 2) % BUCKET_COUNT];
}

int64_t RealNanoseconds() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

int64_t MonotonicNanoseconds() {
    const int64_t now = s_StepClock.load(std::memory_order_relaxed);
    return now != 0 ? now : RealNanoseconds();
}

}  // namespace os
}  // namespace pce

void pce::UseStepClock() { s_StepClock = 1000000000; }

void pce::StepClock(int64_t nanoseconds) {
    if (s_StepClock.load() != 0) {
        s_StepClock += nanoseconds;
    }
}
