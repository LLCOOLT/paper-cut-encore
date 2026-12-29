// The controllers by their numbers (pce/pads.h).

#include "pce/pads.h"

#include <atomic>
#include <mutex>
#include <string>

namespace pce {
namespace input {

/** npad.cpp: what is held still of one controller, -1 for player 1's. */
bool GetHeldPad(int pad, PlayerState* state);

namespace {

struct Pads {
    std::mutex mutex;
    PlayerState states[PAD_COUNT] = {};
    PlayerState mainState = {};
    std::atomic<uint32_t> taken{0};
    std::atomic<int> main{-1};
    std::atomic<int> standIn{-1};
};

Pads& Get() {
    static Pads* pads = new Pads;
    return *pads;
}

}  // namespace

void SetPad(int pad, const PlayerState& state) {
    if (pad >= 0 && pad < PAD_COUNT) {
        std::lock_guard<std::mutex> lock(Get().mutex);
        Get().states[pad] = state;
    }
}

PlayerState GetPad(int pad) {
    if (pad < 0 || pad >= PAD_COUNT) {
        return PlayerState();
    }
    if (PlayerState held; GetHeldPad(pad, &held)) {
        return held;
    }
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().states[pad];
}

namespace {
std::atomic<bool> s_AreOthersWanted{false};
}  // namespace
void SetOthersWanted(bool areWanted) { s_AreOthersWanted = areWanted; }
bool AreOthersWanted() { return s_AreOthersWanted; }
void SetTakenPads(uint32_t pads) { Get().taken = pads; }
uint32_t GetTakenPads() { return Get().taken; }
void SetMainPad(int pad) { Get().main = pad; }
int GetMainPad() { return Get().standIn >= 0 ? Get().standIn : Get().main; }
int GetHostPad() { return Get().main; }
void SetStandIn(int pad) { Get().standIn = pad >= 0 && pad < PAD_COUNT ? pad : -1; }
int GetStandIn() { return Get().standIn; }

namespace {
std::atomic<int> s_ExtraPlaces[EXTRA_PAD_COUNT] = {-1, -1, -1, -1};
ExtraPads s_Extra = {};
std::string& GetFileName() {
    static std::string* name = new std::string;
    return *name;
}
}  // namespace
void SetExtraPads(const ExtraPads& pads) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    s_Extra = pads;
}
ExtraPads GetExtraPads() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return s_Extra;
}
void SetExtraPlace(int extra, int pad) { s_ExtraPlaces[extra] = pad; }
int GetExtraPlace(int extra) { return s_ExtraPlaces[extra]; }
void SetHostPadFile(const std::string& name) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    GetFileName() = name;
}
std::string GetHostPadFile() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return GetFileName();
}

void SetMainPadState(const PlayerState& state) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().mainState = state;
}

PlayerState GetMainPadState() {
    if (PlayerState held; GetHeldPad(-1, &held)) {
        return held;
    }
    if (const int standIn = Get().standIn; standIn >= 0) {
        return GetPad(standIn);
    }
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().mainState;
}

namespace {
std::atomic<bool> s_IsStallingShaken{false};
}

bool StallsWhenShaken(uint16_t vendor, uint16_t product) {
    // Joy-Con 2 (right, left), Pro Controller 2, the GameCube controller for the Switch 2
    return vendor == 0x057e && (product == 0x2066 || product == 0x2067 || product == 0x2069 || product == 0x2073) && !s_IsStallingShaken;
}
void SetStallingShaken(bool isWanted) { s_IsStallingShaken = isWanted; }

}  // namespace input
}  // namespace pce
