// Shared by the nn:: implementations: fatal errors, and the lock table behind every waitable object.
#pragma once

#include <stdint.h>

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace pce {
namespace os {

// Prints the message and aborts.
[[noreturn]] void Fatal(const char* format, ...) __attribute__((format(printf, 1, 2)));

// The opaque nn types are too small (12 bytes for a light event) or used before any set-up could run (static
// mutexes), so objects hold plain state and share a fixed table of locks, picked by address. A signal must change
// the state under the lock and not touch the object afterwards: a waiter may free it as soon as it gets the lock.
struct Bucket {
    std::mutex mutex;
    std::condition_variable changed;  // always notify_all: unrelated objects share it
};

Bucket& BucketFor(const void* object);

// Waits until `ready` or until `nanoseconds` have passed; returns ready's last value.
template <class Ready>
bool WaitFor(Bucket& bucket, std::unique_lock<std::mutex>& lock, int64_t nanoseconds, Ready ready) {
    // Clamped so that adding it to the clock cannot overflow.
    const int64_t longest = INT64_C(1000000000000000);
    if (nanoseconds > longest) {
        nanoseconds = longest;
    }
    if (nanoseconds <= 0) {
        return ready();
    }
    return bucket.changed.wait_for(lock, std::chrono::nanoseconds(nanoseconds), ready);
}

// Nanoseconds on a monotonic clock, from an arbitrary start.
int64_t MonotonicNanoseconds();
/** Real time even when tests step the clock above: for threads that wait for one another. */
int64_t RealNanoseconds();

}  // namespace os
}  // namespace pce
