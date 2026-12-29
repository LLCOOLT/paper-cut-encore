// The player's choice of keys and controllers (pce/controls.h), kept between the features and the host.

#include "pce/controls.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>

namespace pce {
namespace input {
namespace {

typedef std::chrono::steady_clock Clock;

struct State {
    std::mutex mutex;
    Controls controls = GetDefaultControls();
    float low = 0.0f, high = 0.0f;
    Clock::time_point pulseEnd;
    float gameLow[2] = {}, gameHigh[2] = {};  // the left and the right side
    float strength = 1.0f;
    bool isCapturing = false;
    int captured = 0;
    uint32_t capturedDevice = 0;
};

State& Get() {
    static State* state = new State;
    return *state;
}

std::atomic<bool> s_IsDeviceShaking{false};
std::atomic<bool> s_TriggerWall{false}, s_IsTouchpadStick{false};
std::atomic<int> s_Cue{Cue_None};
std::atomic<int32_t> s_RawSticks[4];

}  // namespace

Controls GetDefaultControls() {
    // Paper Cut's keys (extern/paper_cut/settings/bind_names.h), so that a player of both has the same ones, and the keys of
    // Paper Cut's own actions (bind_actions.cpp: Tab, Backspace, Left Shift and most letters) stay free. What the GameCube's
    // controller doesn't have is on M, the digits and the number pad.
    // Enter is 0x0d, Space 0x20, Escape 0x1b; the arrows are 0x25 to 0x28, the number pad's digits 0x60 to 0x69.
    static const uint8_t KEYS[CONTROL_COUNT][KEYS_EACH] = {
        {0x20, 0x0d}, {'E', 'X'}, {'R', 0}, {'F', 0},             // A, B, X, Y
        {'5', 0}, {'6', 0},                                        // the sticks pressed in
        {'1', 0}, {'3', 0}, {'Q', 0}, {'4', 0}, {0x1b, 0}, {'M', 0},  // L, R, ZL, ZR, plus, minus
        {'7', 0}, {'8', 0}, {'9', 0}, {'0', 0},                    // left, up, right, down
        {'A', 0x25}, {'W', 0x26}, {'D', 0x27}, {'S', 0x28},        // the left stick
        {0x64, 0}, {0x68, 0}, {0x66, 0}, {0x62, 0},                // the right stick
    };
    Controls controls = {};
    for (int i = 0; i < CONTROL_COUNT; i++) {
        for (int k = 0; k < KEYS_EACH; k++) {
            controls.keys[i][k] = KEYS[i][k];
        }
    }
    for (int i = 0; i < BUTTON_COUNT; i++) {
        controls.buttons[i] = static_cast<int8_t>(i);
    }
    controls.controller = Controller_First;
    controls.light = -1;
    for (int i = 0; i < 2; i++) {
        controls.stickPlay[i] = controls.triggerPoint[i] = -1;
    }
    for (int16_t& way : controls.ways) {
        way = Way_AsItIs;
    }
    return controls;
}

void SetControls(const Controls& controls) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().controls = controls;
}

Controls GetControls() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().controls;
}

void Pulse(float low, float high, int milliseconds) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().low = low;
    Get().high = high;
    Get().pulseEnd = Clock::now() + std::chrono::milliseconds(milliseconds);
}

void GetPulse(float* low, float* high) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    const State& state = Get();
    const bool isOn = Clock::now() < state.pulseEnd;
    // The console's controller has a motor for both bands in each half. Others have a heavy and a light one, which get the
    // low and the high band of the stronger half.
    *low = std::min(std::max(isOn ? state.low : 0.0f, std::max(state.gameLow[0], state.gameLow[1]) * state.strength), 1.0f);
    *high = std::min(std::max(isOn ? state.high : 0.0f, std::max(state.gameHigh[0], state.gameHigh[1]) * state.strength), 1.0f);
}

void SetRumble(float strength) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().strength = strength;
}

void SetGameRumble(bool isRight, float low, float high) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().gameLow[isRight] = low;
    Get().gameHigh[isRight] = high;
}

void SetRawSticks(const int32_t (&sticks)[4]) {
    for (int i = 0; i < 4; i++) {
        s_RawSticks[i] = sticks[i];
    }
}

void GetRawSticks(int32_t (*sticks)[4]) {
    for (int i = 0; i < 4; i++) {
        (*sticks)[i] = s_RawSticks[i];
    }
}

void SetTouchpadStick(bool isOn) { s_IsTouchpadStick = isOn; }
bool IsTouchpadStick() { return s_IsTouchpadStick; }

void SetDeviceShaking(bool isDoing) { s_IsDeviceShaking = isDoing; }
bool IsDeviceShaking() { return s_IsDeviceShaking; }
uint32_t GetStickPlaces(int32_t leftX, int32_t leftY, int32_t rightX, int32_t rightY) {
    const int32_t half = 32767 / 2;  // (of STICK_MAX, pce/input.h)
    const bool pushed[] = {leftX < -half, leftY > half, leftX > half, leftY < -half, rightX < -half, rightY > half, rightX > half, rightY < -half};
    uint32_t places = 0;
    for (int i = 0; i < 8; i++) {
        places |= pushed[i] ? 1u << (Control_StickLeft + i) : 0;
    }
    return places;
}

void SetTriggerWall(bool isOn) { s_TriggerWall = isOn; }
bool GetTriggerWall() { return s_TriggerWall; }

void PlayCue(Cue cue) {
    int waiting = s_Cue.load();
    while (cue > waiting && !s_Cue.compare_exchange_weak(waiting, cue)) {
    }
}

Cue TakeCue() { return static_cast<Cue>(s_Cue.exchange(Cue_None)); }

void StartCapture() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().isCapturing = true;
    Get().captured = 0;
}

void StopCapture() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().isCapturing = false;
}

int GetCaptured(uint32_t* device) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    *device = Get().capturedDevice;
    return Get().captured;
}

bool IsCapturing() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().isCapturing && Get().captured == 0;
}

void SetCaptured(int input, uint32_t device) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    if (Get().isCapturing && Get().captured == 0) {
        Get().captured = input;
        Get().capturedDevice = device;
    }
}

}  // namespace input
}  // namespace pce
