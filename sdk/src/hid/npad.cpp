// nn::hid's controllers: the state is what the host last set (pce/input.h).

#include <string.h>

#include <atomic>
#include <mutex>

#include "nn/hid/hid_Npad.h"
#include "pce/input.h"
#include "pce/pads.h"
#include "pce/steady.h"
#include "pce/touch.h"

namespace pce {
namespace input {
namespace {

struct Players {
    std::mutex mutex;
    PlayerState states[PLAYER_COUNT] = {};
    bool isOverridden = false;  // player 0's buttons and sticks are `override`'s
    PlayerState override = {};
    void (*filter)(PlayerState*) = nullptr;
    void (*readTouch)() = nullptr;
    int64_t samplingNumber = 0;

    Players() {
        states[0].connected = true;
        states[0].style = Style_Pro;
    }
};

Players& Get() {
    static Players* players = new Players;
    return *players;
}

struct Held {
    std::mutex mutex;
    std::atomic<bool> isOn{false};
    Hands hands;
};
Held& GetHeld() {
    static Held* held = new Held;
    return *held;
}
thread_local int s_OwnHands = 0;

/** The controllers as they are held still; false when they aren't, or not for this reading. */
bool GetHeldHands(Hands* hands) {
    if (!GetHeld().isOn || s_OwnHands > 0) {
        return false;
    }
    std::lock_guard<std::mutex> lock(GetHeld().mutex);
    *hands = GetHeld().hands;
    return true;
}

}  // namespace

bool GetHeldPad(int pad, PlayerState* state) {
    Hands hands;
    if (!GetHeldHands(&hands)) {
        return false;
    }
    *state = pad < 0 ? hands.player : hands.pads[pad];
    return true;
}

OwnHands::OwnHands() { s_OwnHands++; }
OwnHands::~OwnHands() { s_OwnHands--; }

void HoldHands(const Hands& hands) {
    std::lock_guard<std::mutex> lock(GetHeld().mutex);
    GetHeld().hands = hands;
    GetHeld().isOn = true;
}
void LetHandsGo() { GetHeld().isOn = false; }
bool AreHandsHeld() { return GetHeld().isOn && s_OwnHands == 0; }

void SetPlayerState(int player, const PlayerState& state) {
    if (player >= 0 && player < PLAYER_COUNT) {
        std::lock_guard<std::mutex> lock(Get().mutex);
        Get().states[player] = state;
    }
}

PlayerState GetHostState() {
    if (Hands held; GetHeldHands(&held)) {
        return held.player;
    }
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().states[0];
}

void SetOverride(uint32_t buttons, int32_t leftX, int32_t leftY) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().isOverridden = true;
    Get().override = {true, Style_Pro, buttons, leftX, leftY, 0, 0};
}

void ClearOverride() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().isOverridden = false;
}

void SetFilter(void (*filter)(PlayerState*)) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().filter = filter;
}

void SetTouchReader(void (*read)()) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().readTouch = read;
}

}  // namespace input
}  // namespace pce

namespace nn {
namespace hid {
namespace {

namespace input = ::pce::input;

// The console has the handheld controller under its own id: a player in that style is found there, not at 0 to 7.
bool Find(NpadIdType id, input::PlayerState* state) {
    input::Players& players = input::Get();
    input::Hands held;
    const bool isHeld = input::GetHeldHands(&held);
    for (int i = 0; i < input::PLAYER_COUNT; i++) {
        input::PlayerState player = players.states[i];
        if (i == 0 && isHeld) {
            const input::Style style = player.connected ? player.style : input::Style_Pro;
            player = held.player;
            player.style = style;
            player.connected = true;
        } else if (i == 0 && players.isOverridden) {
            const input::Style style = player.connected ? player.style : input::Style_Pro;
            player = players.override;
            player.style = style;  // a change of style would make the game ask for the controller again
        } else if (i == 0 && input::GetStandIn() >= 0) {
            const input::Style style = player.style;
            player = input::GetPad(input::GetStandIn());
            player.style = style;
            player.connected = true;  // (features/coop gives the place back when it is gone)
        }
        const bool handheld = player.style == input::Style_Handheld;
        if (player.connected && (id == NpadId_Handheld ? handheld : !handheld && id == static_cast<NpadIdType>(i))) {
            *state = player;
            return true;
        }
    }
    return false;
}

int32_t Clamp(int32_t value) {
    return value > input::STICK_MAX ? input::STICK_MAX : value < -input::STICK_MAX ? -input::STICK_MAX : value;
}

/** The buttons hid derives from a stick: left, up, right and down, from half way out. */
uint64_t StickButtons(const AnalogStickState& stick, int firstBit) {
    const int32_t half = input::STICK_MAX / 2;
    const uint64_t bits = (stick.x < -half ? 1 : 0) | (stick.y > half ? 2 : 0) | (stick.x > half ? 4 : 0) |
                          (stick.y < -half ? 8 : 0);
    return bits << firstBit;
}

/** The on-screen controls play along with the keys and the controller. */
void AddTouch(input::PlayerState* state) {
    const input::TouchState touch = input::GetTouchState();
    state->buttons |= touch.buttons;
    if (touch.leftX != 0 || touch.leftY != 0) {
        state->leftX = touch.leftX;
        state->leftY = touch.leftY;
    }
    if (touch.rightX != 0 || touch.rightY != 0) {
        state->rightX = touch.rightX;
        state->rightY = touch.rightY;
    }
}

void Read(NpadState* out, NpadIdType id) {
    memset(out, 0, sizeof(*out));
    input::PlayerState state;
    void (*filter)(input::PlayerState*) = nullptr;
    void (*readTouch)() = nullptr;
    bool isPlayers = false;
    const bool isHeld = input::AreHandsHeld();  // (the screen's buttons are in what is held)
    {
        std::lock_guard<std::mutex> lock(input::Get().mutex);
        out->samplingNumber = ++input::Get().samplingNumber;
        if (!Find(id, &state)) {
            return;
        }
        if ((id == NpadId_Handheld || id == static_cast<NpadIdType>(0)) && (isHeld || !input::Get().isOverridden)) {
            filter = input::Get().filter;
            readTouch = isHeld ? nullptr : input::Get().readTouch;
            isPlayers = !isHeld;
        }
    }
    if (readTouch != nullptr) {
        readTouch();
    }
    if (isPlayers) {
        AddTouch(&state);
    }
    if (filter != nullptr) {
        filter(&state);
    }
    out->analogStickL = {Clamp(state.leftX), Clamp(state.leftY)};
    out->analogStickR = {Clamp(state.rightX), Clamp(state.rightY)};
    out->buttons = (state.buttons & 0xffff) | StickButtons(out->analogStickL, 16) | StickButtons(out->analogStickR, 20);
    out->attributes = NpadAttribute_IsConnected;
    if (state.style != input::Style_Pro) {
        out->attributes |= NpadAttribute_IsLeftConnected | NpadAttribute_IsRightConnected;
    }
}

/** Player 1 as a reading of this moment gives them, before the features' filters. */
input::PlayerState ReadPlayer() {
    void (*readTouch)() = nullptr;
    input::PlayerState state = {};
    bool isPlayers = false;
    {
        std::lock_guard<std::mutex> lock(input::Get().mutex);
        if (!Find(static_cast<NpadIdType>(0), &state) && !Find(NpadId_Handheld, &state)) {
            return state;
        }
        if (!input::Get().isOverridden) {
            readTouch = input::Get().readTouch;
            isPlayers = true;
        }
    }
    if (readTouch != nullptr) {
        readTouch();
    }
    if (isPlayers) {
        AddTouch(&state);
    }
    return state;
}

}  // namespace

void InitializeNpad() {}
void SetSupportedNpadIdType(const NpadIdType*, size_t) {}
void SetSupportedNpadStyleSet(NpadStyleSet) {}
void SetNpadJoyHoldType(NpadJoyHoldType) {}

NpadStyleSet GetNpadStyleSet(const NpadIdType& id) {
    std::lock_guard<std::mutex> lock(input::Get().mutex);
    input::PlayerState state;
    if (!Find(id, &state)) {
        return NpadStyleSet(0);
    }
    return NpadStyleSet(state.style == input::Style_Pro ? 1u : state.style == input::Style_Handheld ? 2u : 4u);
}

void GetNpadState(NpadFullKeyState* outValue, const NpadIdType& id) { Read(outValue, id); }
void GetNpadState(NpadHandheldState* outValue, const NpadIdType& id) { Read(outValue, id); }
void GetNpadState(NpadJoyDualState* outValue, const NpadIdType& id) { Read(outValue, id); }

void ControllerSupportArg::SetDefault() {
    memset(this, 0, sizeof(*this));
    playerCountMax = 4;
    enableTakeOverConnection = true;
    enableLeftJustify = true;
    enablePermitJoyDual = true;
}

uint32_t ShowControllerSupport(const ControllerSupportArg&) {
    // There is no screen to show: it succeeds once a controller is there, and otherwise the game asks again.
    std::lock_guard<std::mutex> lock(input::Get().mutex);
    for (const input::PlayerState& state : input::Get().states) {
        if (state.connected) {
            return 0;
        }
    }
    return 1;
}

}  // namespace hid
}  // namespace nn

pce::input::Hands pce::input::ReadHands() {
    const OwnHands own;
    Hands hands;
    hands.player = nn::hid::ReadPlayer();
    for (int pad = 0; pad < PAD_COUNT; pad++) {
        hands.pads[pad] = GetPad(pad);
    }
    return hands;
}
