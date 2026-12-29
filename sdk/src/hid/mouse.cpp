// The mouse (pce/mouse.h), kept between the window's thread and the game.

#include "pce/mouse.h"
#include "pce/steady.h"

#include <atomic>
#include <mutex>

namespace pce {
namespace input {
namespace {

struct State {
    std::mutex mutex;
    Mouse mouse;
    int clicks[MOUSE_BUTTON_COUNT] = {};  // all since the start
    float clickX[MOUSE_BUTTON_COUNT] = {}, clickY[MOUSE_BUTTON_COUNT] = {};
};
State& Get() {
    static State* state = new State;
    return *state;
}

std::atomic<bool> s_IsHeld{false};

}  // namespace

void MouseMoved(float x, float y, bool isOverPicture) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Mouse& mouse = Get().mouse;
    mouse.hasMoved = mouse.hasMoved || x != mouse.x || y != mouse.y;
    mouse.x = x;
    mouse.y = y;
    mouse.isOverPicture = isOverPicture;
}

void MouseClicked(MouseButton button) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    State& state = Get();
    state.mouse.clicks[button]++;
    if (state.mouse.isOverPicture) {
        state.clicks[button]++;
        state.clickX[button] = state.mouse.x;
        state.clickY[button] = state.mouse.y;
    }
}

int CountClicks(MouseButton button, float* x, float* y) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    const State& state = Get();
    if (x != nullptr) {
        *x = state.clickX[button];
    }
    if (y != nullptr) {
        *y = state.clickY[button];
    }
    return state.clicks[button];
}

void MouseWheel(int notches) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().mouse.wheel += notches;
}

void MousePushed(int x, int y) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().mouse.moveX += x;
    Get().mouse.moveY += y;
}

Mouse TakeMouse() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    const Mouse taken = Get().mouse;
    Mouse next;
    next.x = taken.x;
    next.y = taken.y;
    next.isOverPicture = taken.isOverPicture;
    Get().mouse = next;
    return AreHandsHeld() ? next : taken;
}

void HoldMouse(bool isHeld) { s_IsHeld = isHeld; }
bool IsMouseHeld() { return s_IsHeld; }

}  // namespace input
}  // namespace pce
