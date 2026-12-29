// Timer events keep the time of their next expiry and are brought up to date by whoever looks; no timer thread.

#include "nn/os/os_TimerEvent.h"

#include <string.h>

#include "internal.h"

using pce::os::Bucket;
using pce::os::BucketFor;
using pce::os::RealNanoseconds;

namespace {

struct Timer {
    uint8_t signaled;
    uint8_t autoClear;
    uint8_t running;
    int64_t next;
    int64_t interval;  // 0 for a one-shot
};
static_assert(sizeof(Timer) <= sizeof(nn::os::TimerEventType), "Timer fits");

Timer* Get(nn::os::TimerEventType* event) { return reinterpret_cast<Timer*>(event->storage); }

void Update(Timer* timer, int64_t now) {
    if (!timer->running || now < timer->next) {
        return;
    }
    timer->signaled = 1;
    if (timer->interval > 0) {
        // Missed periods count once.
        timer->next += ((now - timer->next) / timer->interval + 1) * timer->interval;
    } else {
        timer->running = 0;
    }
}

bool Consume(Timer* timer) {
    if (!timer->signaled) {
        return false;
    }
    if (timer->autoClear) {
        timer->signaled = 0;
    }
    return true;
}

int64_t After(int64_t now, int64_t delay) {
    if (delay < 0) {
        delay = 0;
    }
    return delay > INT64_MAX - now ? INT64_MAX : now + delay;
}

// Starting discards an expiry that nobody has waited for.
void Start(nn::os::TimerEventType* type, int64_t first, int64_t interval) {
    Timer* timer = Get(type);
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    timer->signaled = 0;
    timer->running = 1;
    timer->next = After(RealNanoseconds(), first);
    timer->interval = interval;
    bucket.changed.notify_all();
}

}  // namespace

void nn::os::InitializeTimerEvent(TimerEventType* event, EventClearMode clearMode) {
    memset(event->storage, 0, sizeof(event->storage));
    Get(event)->autoClear = clearMode == EventClearMode_AutoClear;
}

void nn::os::FinalizeTimerEvent(TimerEventType* /*event*/) {}

void nn::os::StartOneShotTimerEvent(TimerEventType* event, TimeSpan time) { Start(event, time.m_NanoSeconds, 0); }

void nn::os::StartPeriodicTimerEvent(TimerEventType* event, TimeSpan first, TimeSpan interval) {
    Start(event, first.m_NanoSeconds, interval.m_NanoSeconds);
}

void nn::os::StopTimerEvent(TimerEventType* type) {
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    Update(Get(type), RealNanoseconds());
    Get(type)->running = 0;
    bucket.changed.notify_all();
}

void nn::os::SignalTimerEvent(TimerEventType* type) {
    Bucket& bucket = BucketFor(type);
    std::lock_guard<std::mutex> lock(bucket.mutex);
    Get(type)->signaled = 1;
    bucket.changed.notify_all();
}

void nn::os::WaitTimerEvent(TimerEventType* type) {
    Timer* timer = Get(type);
    Bucket& bucket = BucketFor(type);
    std::unique_lock<std::mutex> lock(bucket.mutex);
    for (;;) {
        const int64_t now = RealNanoseconds();
        Update(timer, now);
        if (Consume(timer)) {
            return;
        }
        if (timer->running) {
            const int64_t left = timer->next - now;
            bucket.changed.wait_for(lock, std::chrono::nanoseconds(left < 1000000000 ? left : 1000000000));
        } else {
            bucket.changed.wait(lock);
        }
    }
}

bool nn::os::TryWaitTimerEvent(TimerEventType* type) {
    std::lock_guard<std::mutex> lock(BucketFor(type).mutex);
    Update(Get(type), RealNanoseconds());
    return Consume(Get(type));
}
