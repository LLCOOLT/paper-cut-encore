#include "nn/os/os_LightEvent.h"

#include <string.h>

#include "internal.h"

using pce::os::Bucket;
using pce::os::BucketFor;

namespace {

struct LightState {
    uint8_t signaled;
    uint8_t autoClear;
    uint8_t unused[2];
    // Counts signals of a manual-clear event, so that a waiter wakes even if it is cleared at once.
    uint32_t generation;
};
static_assert(sizeof(LightState) <= sizeof(nn::os::LightEventType), "LightState fits");
static_assert(alignof(LightState) <= alignof(nn::os::LightEventType), "LightState alignment");

LightState* Get(nn::os::LightEventType* event) { return reinterpret_cast<LightState*>(event->storage); }

// Waits at most `nanoseconds`, or for ever when negative.
bool Wait(nn::os::LightEventType* type, int64_t nanoseconds) {
    LightState* event = Get(type);
    Bucket& bucket = BucketFor(type);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    const uint32_t generation = event->generation;
    auto ready = [event, generation] { return event->signaled || event->generation != generation; };
    if (nanoseconds < 0) {
        bucket.changed.wait(lock, ready);
    } else if (!pce::os::WaitFor(bucket, lock, nanoseconds, ready)) {
        return false;
    }
    if (event->autoClear) {
        event->signaled = 0;
    }
    return true;
}

}  // namespace

void nn::os::InitializeLightEvent(LightEventType* event, bool signaled, EventClearMode clearMode) {
    memset(event->storage, 0, sizeof(event->storage));
    Get(event)->signaled = signaled;
    Get(event)->autoClear = clearMode == EventClearMode_AutoClear;
}

void nn::os::FinalizeLightEvent(LightEventType* /*event*/) {}

void nn::os::SignalLightEvent(LightEventType* type) {
    LightState* event = Get(type);
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    event->signaled = 1;
    if (!event->autoClear) {
        event->generation++;
    }
    bucket.changed.notify_all();
}

void nn::os::ClearLightEvent(LightEventType* event) {
    std::lock_guard<std::mutex> lock(BucketFor(event).mutex);
    Get(event)->signaled = 0;
}

void nn::os::WaitLightEvent(LightEventType* event) { Wait(event, -1); }

bool nn::os::TryWaitLightEvent(LightEventType* event) { return Wait(event, 0); }

bool nn::os::TimedWaitLightEvent(LightEventType* event, TimeSpan timeout) {
    return Wait(event, timeout.m_NanoSeconds < 0 ? 0 : timeout.m_NanoSeconds);
}
