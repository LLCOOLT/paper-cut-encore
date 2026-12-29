// The fingers on a touch screen (pce/touch.h), kept between the host, the on-screen controls and the pages.

#include "pce/touch.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>

namespace pce {
namespace input {
namespace {

typedef std::chrono::steady_clock Clock;
const std::chrono::milliseconds OLDEST_POINTER(500), LONGEST_PAUSE(150);
const size_t MOST_POINTERS = 64, MOST_FINGERS = 256;

struct Pointer {
    TouchPointerEvent event;
    Clock::time_point at;
};

struct Shared {
    std::mutex mutex;
    TouchState state;
    std::deque<TouchFinger> fingers;
    std::deque<Pointer> pointers;
    Clock::time_point askedAt;
    bool isAsked = false;
};
Shared& Get() {
    static Shared* shared = new Shared;
    return *shared;
}

std::atomic<bool> s_IsOn{false}, s_IsOtherUsed{false}, s_IsOverlayOpen{false}, s_IsTouchUsed{false};
std::atomic<int> s_OverlayOpenRequest{-1};

}  // namespace

void PushTouchFinger(const TouchFinger& finger) {
    if (finger.kind == TouchFinger::Down || finger.kind == TouchFinger::Move) {
        s_IsTouchUsed = true;
    }
    std::lock_guard<std::mutex> lock(Get().mutex);
    auto& fingers = Get().fingers;
    // A finger that slides tells of itself more often than the game looks: only where it is now counts.
    if (finger.kind == TouchFinger::Move && !fingers.empty() && fingers.back().kind == TouchFinger::Move && fingers.back().id == finger.id) {
        fingers.back() = finger;
        return;
    }
    if (fingers.size() >= MOST_FINGERS) {
        // Nobody reads them, as while a map loads. What was down then must not stay held.
        fingers.clear();
        fingers.push_back({TouchFinger::AllLost, 0, 0.0f, 0.0f});
    }
    fingers.push_back(finger);
}

bool TakeTouchFinger(TouchFinger* finger) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    auto& fingers = Get().fingers;
    if (fingers.empty()) {
        return false;
    }
    *finger = fingers.front();
    fingers.pop_front();
    return true;
}

bool TakeTouchUsed() { return s_IsTouchUsed.exchange(false); }

void SetTouchControlsOn(bool isOn) { s_IsOn = isOn; }
bool AreTouchControlsOn() { return s_IsOn; }

void SetTouchState(const TouchState& state) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().state = state;
}

TouchState GetTouchState() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().state;
}

void SetOtherInputUsed() { s_IsOtherUsed = true; }
bool TakeOtherInputUsed() { return s_IsOtherUsed.exchange(false); }

void SetOverlayMenuOpen(bool isOpen) { s_IsOverlayOpen.store(isOpen, std::memory_order_release); }
bool IsOverlayMenuOpen() { return s_IsOverlayOpen.load(std::memory_order_acquire); }

static std::atomic<bool> s_IsBackKeyOn{false};
void SetBackKeyOn(bool isOn) { s_IsBackKeyOn = isOn; }
bool IsBackKeyOn() { return s_IsBackKeyOn; }

void RequestOverlayMenuOpen(int startTab) { s_OverlayOpenRequest.store(startTab < 0 ? 0 : startTab, std::memory_order_release); }
int TakeOverlayMenuOpenRequest() { return s_OverlayOpenRequest.exchange(-1, std::memory_order_acq_rel); }

void PushTouchPointer(const TouchPointerEvent& ev) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    auto& pointers = Get().pointers;
    if (pointers.size() >= MOST_POINTERS) {
        pointers.pop_front();
    }
    pointers.push_back({ev, Clock::now()});
}

bool TakeTouchPointer(TouchPointerEvent* out) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    auto& pointers = Get().pointers;
    const Clock::time_point now = Clock::now();
    Get().askedAt = now;
    Get().isAsked = true;
    while (!pointers.empty()) {
        const Pointer first = pointers.front();
        pointers.pop_front();
        if (now - first.at <= OLDEST_POINTER) {
            *out = first.event;
            return true;
        }
    }
    return false;
}

void ClearTouchPointers() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().pointers.clear();
}

bool AreTouchPointersWanted() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().isAsked && Clock::now() - Get().askedAt <= LONGEST_PAUSE;
}

}  // namespace input
}  // namespace pce
