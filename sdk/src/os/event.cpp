// Events, system events and multi-waits. They share one lock, because a multi-wait sleeps on several events.

#include "nn/os/os_Event.h"
#include "nn/os/os_MultiWait.h"
#include "nn/os/os_SystemEvent.h"
#include "pce/system.h"

#include <string.h>

#include "internal.h"

using pce::os::Bucket;

namespace {

Bucket& EventBucket() {
    static const char key = 0;
    return pce::os::BucketFor(&key);
}

struct Event {
    uint8_t signaled;
    uint8_t autoClear;
    uint32_t generation;  // as for light events
};
static_assert(sizeof(Event) <= sizeof(nn::os::EventType), "Event fits EventType");
static_assert(sizeof(Event) <= sizeof(nn::os::SystemEventType), "Event fits SystemEventType");

struct Holder {
    Event* event;
    Holder* next;
    struct MultiWait* owner;
};
static_assert(sizeof(Holder) <= sizeof(nn::os::MultiWaitHolderType), "Holder fits");

struct MultiWait {
    Holder* first;
};
static_assert(sizeof(MultiWait) <= sizeof(nn::os::MultiWaitType), "MultiWait fits");

void Initialize(Event* event, bool signaled, bool autoClear) {
    event->signaled = signaled;
    event->autoClear = autoClear;
    event->generation = 0;
}

void Signal(Event* event) {
    Bucket& bucket = EventBucket();
    std::lock_guard<std::mutex> lock(bucket.mutex);
    event->signaled = 1;
    if (!event->autoClear) {
        event->generation++;
    }
    bucket.changed.notify_all();
}

void Clear(Event* event) {
    std::lock_guard<std::mutex> lock(EventBucket().mutex);
    event->signaled = 0;
}

// Waits at most `nanoseconds`, or for ever when negative.
bool Wait(Event* event, int64_t nanoseconds) {
    Bucket& bucket = EventBucket();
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

Event* Get(nn::os::EventType* event) { return reinterpret_cast<Event*>(event->storage); }
Event* Get(nn::os::SystemEventType* event) { return reinterpret_cast<Event*>(event->storage); }
Holder* Get(nn::os::MultiWaitHolderType* holder) { return reinterpret_cast<Holder*>(holder->storage); }
MultiWait* Get(nn::os::MultiWaitType* multiWait) { return reinterpret_cast<MultiWait*>(multiWait->storage); }

}  // namespace

void nn::os::InitializeEvent(EventType* event, bool signaled, EventClearMode clearMode) {
    memset(event->storage, 0, sizeof(event->storage));
    Initialize(Get(event), signaled, clearMode == EventClearMode_AutoClear);
}
void nn::os::FinalizeEvent(EventType* /*event*/) {}
void nn::os::SignalEvent(EventType* event) { Signal(Get(event)); }
void nn::os::ClearEvent(EventType* event) { Clear(Get(event)); }
void nn::os::WaitEvent(EventType* event) { Wait(Get(event), -1); }
bool nn::os::TryWaitEvent(EventType* event) { return Wait(Get(event), 0); }

void pce::CreateSystemEvent(nn::os::SystemEventType* event, bool autoClear) {
    memset(event->storage, 0, sizeof(event->storage));
    Initialize(Get(event), false, autoClear);
}
void pce::SignalSystemEvent(nn::os::SystemEventType* event) { Signal(Get(event)); }

void nn::os::DestroySystemEvent(SystemEventType* /*event*/) {}
void nn::os::ClearSystemEvent(SystemEventType* event) { Clear(Get(event)); }
void nn::os::WaitSystemEvent(SystemEventType* event) { Wait(Get(event), -1); }
bool nn::os::TryWaitSystemEvent(SystemEventType* event) { return Wait(Get(event), 0); }
bool nn::os::TimedWaitSystemEvent(SystemEventType* event, TimeSpan timeout) {
    return Wait(Get(event), timeout.m_NanoSeconds < 0 ? 0 : timeout.m_NanoSeconds);
}

void nn::os::InitializeMultiWait(MultiWaitType* multiWait) { memset(multiWait->storage, 0, sizeof(multiWait->storage)); }
void nn::os::FinalizeMultiWait(MultiWaitType* /*multiWait*/) {}

void nn::os::InitializeMultiWaitHolder(MultiWaitHolderType* holder, EventType* event) {
    memset(holder->storage, 0, sizeof(holder->storage));
    Get(holder)->event = Get(event);
}
void nn::os::FinalizeMultiWaitHolder(MultiWaitHolderType* /*holder*/) {}

// Appended: WaitAny favours the holder linked first.
void nn::os::LinkMultiWaitHolder(MultiWaitType* multiWait, MultiWaitHolderType* holder) {
    Bucket& bucket = EventBucket();
    std::lock_guard<std::mutex> lock(bucket.mutex);
    Holder** link = &Get(multiWait)->first;
    while (*link != nullptr) {
        link = &(*link)->next;
    }
    *link = Get(holder);
    Get(holder)->next = nullptr;
    Get(holder)->owner = Get(multiWait);
    bucket.changed.notify_all();
}

void nn::os::UnlinkMultiWaitHolder(MultiWaitHolderType* type) {
    std::lock_guard<std::mutex> lock(EventBucket().mutex);
    Holder* holder = Get(type);
    if (holder->owner == nullptr) {
        return;
    }
    for (Holder** link = &holder->owner->first; *link != nullptr; link = &(*link)->next) {
        if (*link == holder) {
            *link = holder->next;
            break;
        }
    }
    holder->owner = nullptr;
}

// Returns a signalled holder without clearing its event, even an auto-clear one.
nn::os::MultiWaitHolderType* nn::os::WaitAny(MultiWaitType* multiWait) {
    Bucket& bucket = EventBucket();
    std::unique_lock<std::mutex> lock(bucket.mutex);
    for (;;) {
        for (Holder* holder = Get(multiWait)->first; holder != nullptr; holder = holder->next) {
            if (holder->event->signaled) {
                return reinterpret_cast<MultiWaitHolderType*>(holder);
            }
        }
        bucket.changed.wait(lock);
    }
}
