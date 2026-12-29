#include "party_pads.h"

#include <dolphin/pad.h>

#include <algorithm>

#include "coop/coop.h"
#include "hid/manager.h"
#include "pce/mouse.h"
#include "pce/pads.h"
#include "pce/touch.h"
#include "port/ui_kit.h"

namespace pce {
namespace modes {
namespace {

const float HALF_WIDTH = 304.0f * 4.0f / 3.0f, HALF_HEIGHT = 240.0f;  // of the picture, in the kit's units

u16 GetStick(float x, float y) {
    const float HALF = 0.4f;
    return static_cast<u16>((x < -HALF ? PAD_BUTTON_LEFT : x > HALF ? PAD_BUTTON_RIGHT : 0) |
                            (y < -HALF ? PAD_BUTTON_DOWN : y > HALF ? PAD_BUTTON_UP : 0));
}

u16 ReadFirst() {
    const struct {
        u32 from;
        u16 to;
    } BUTTONS[] = {
        {hid::PAD_A, PAD_BUTTON_A},       {hid::PAD_B, PAD_BUTTON_B},         {hid::PAD_X, PAD_BUTTON_X},       {hid::PAD_Y, PAD_BUTTON_Y},
        {hid::PAD_ZL, PAD_TRIGGER_Z},     {hid::PAD_MINUS, PAD_TRIGGER_Z},    {hid::PAD_PLUS, PAD_BUTTON_START}, {hid::PAD_START, PAD_BUTTON_START},
        {hid::PAD_LEFT, PAD_BUTTON_LEFT}, {hid::PAD_RIGHT, PAD_BUTTON_RIGHT}, {hid::PAD_UP, PAD_BUTTON_UP},     {hid::PAD_DOWN, PAD_BUTTON_DOWN},
    };
    const tools::Pad pad = tools::ReadPlayersPad();
    u16 held = GetStick(pad.sticks[0], pad.sticks[1]);
    for (const auto& button : BUTTONS) {
        held |= (pad.hold & button.from) != 0 ? button.to : 0;
    }
    return held;
}

u16 ReadOther(const input::PlayerState& state) {
    const struct {
        u32 from;
        u16 to;
    } BUTTONS[] = {
        {input::Button_A, PAD_BUTTON_A},       {input::Button_B, PAD_BUTTON_B},         {input::Button_X, PAD_BUTTON_X},
        {input::Button_Y, PAD_BUTTON_Y},       {input::Button_Minus, PAD_TRIGGER_Z},   {input::Button_ZL, PAD_TRIGGER_Z},
        {input::Button_Plus, PAD_BUTTON_START},  {input::Button_Left, PAD_BUTTON_LEFT},
        {input::Button_Right, PAD_BUTTON_RIGHT}, {input::Button_Up, PAD_BUTTON_UP},     {input::Button_Down, PAD_BUTTON_DOWN},
    };
    u16 held = GetStick(static_cast<float>(state.leftX) / input::STICK_MAX, static_cast<float>(state.leftY) / input::STICK_MAX);
    for (const auto& button : BUTTONS) {
        held |= (state.buttons & button.from) != 0 ? button.to : 0;
    }
    return held;
}

/** The controller is player 1's. */
bool IsFirst(int pad) {
    return pad == input::GetStandIn() || (pad < input::REAL_PAD_COUNT && (input::GetHostPad() < 0 || pad == input::GetHostPad()));
}

}  // namespace

void PartyPads::start() {
    std::fill(m_Pads, m_Pads + PLAYERS, -1);
    std::fill(m_Held, m_Held + PLAYERS, static_cast<u16>(0xffff));
    clear();
}

void PartyPads::clear() { std::fill(m_Pressed, m_Pressed + PLAYERS, static_cast<u16>(0)); }

/** Who plays along already keeps their number; any other controller gets the first that is free. */
void PartyPads::findPads() {
    for (int player = 1; player < PLAYERS; player++) {
        if (m_Pads[player] < 0 && coop::IsPlaying(player)) {
            m_Pads[player] = coop::GetPlayerController(player);
        }
    }
    for (int pad = 0; pad < input::PAD_COUNT; pad++) {
        if (!input::GetPad(pad).connected || IsFirst(pad) || std::find(m_Pads + 1, m_Pads + PLAYERS, pad) != m_Pads + PLAYERS) {
            continue;
        }
        for (int player = 1; player < PLAYERS; player++) {
            if (m_Pads[player] < 0) {
                m_Pads[player] = pad;
                break;
            }
        }
    }
}

bool PartyPads::isConnected(int player) const {
    return player == 0 || (player > 0 && player < PLAYERS && m_Pads[player] >= 0 && input::GetPad(m_Pads[player]).connected);
}

tools::Pad PartyPads::readWhole(int player) const {
    const struct {
        u32 from, to;
    } BUTTONS[] = {
        {input::Button_A, hid::PAD_A},       {input::Button_B, hid::PAD_B},       {input::Button_X, hid::PAD_X},         {input::Button_Y, hid::PAD_Y},
        {input::Button_L, hid::PAD_L},       {input::Button_R, hid::PAD_R},       {input::Button_ZL, hid::PAD_ZL},       {input::Button_ZR, hid::PAD_ZR},
        {input::Button_Plus, hid::PAD_PLUS}, {input::Button_Minus, hid::PAD_MINUS}, {input::Button_Left, hid::PAD_LEFT}, {input::Button_Right, hid::PAD_RIGHT},
        {input::Button_Up, hid::PAD_UP},     {input::Button_Down, hid::PAD_DOWN},
    };
    const u32 WAYS[4][2] = {{hid::PAD_LS_LEFT, hid::PAD_LS_RIGHT}, {hid::PAD_LS_DOWN, hid::PAD_LS_UP}, {hid::PAD_RS_LEFT, hid::PAD_RS_RIGHT}, {hid::PAD_RS_DOWN, hid::PAD_RS_UP}};
    tools::Pad pad;
    if (player < 1 || !isConnected(player)) {
        return pad;
    }
    const input::PlayerState state = input::GetPad(m_Pads[player]);
    for (const auto& button : BUTTONS) {
        pad.hold |= (state.buttons & button.from) != 0 ? button.to : 0;
    }
    const int sticks[4] = {state.leftX, state.leftY, state.rightX, state.rightY};
    for (int i = 0; i < 4; i++) {
        pad.sticks[i] = static_cast<f32>(sticks[i]) / input::STICK_MAX;
        pad.hold |= pad.sticks[i] < -0.5f ? WAYS[i][0] : pad.sticks[i] > 0.5f ? WAYS[i][1] : 0;
    }
    return pad;
}

void PartyPads::read(bool isTaken) {
    findPads();
    for (int player = 0; player < PLAYERS; player++) {
        const u16 held = player == 0 ? ReadFirst() : isConnected(player) ? ReadOther(input::GetPad(m_Pads[player])) : static_cast<u16>(0);
        m_Pressed[player] = isTaken ? static_cast<u16>(held & ~m_Held[player]) : static_cast<u16>(0);
        m_Held[player] = held;
    }
}

void PartyPointer::read() {
    kind = 0;
    const input::Mouse mouse = input::TakeMouse();
    if (mouse.isOverPicture && (mouse.hasMoved || mouse.clicks[input::Mouse_Left] > 0)) {
        x = mouse.x * HALF_WIDTH;
        y = mouse.y * HALF_HEIGHT;
        kind = mouse.clicks[input::Mouse_Left] > 0 ? 1 : 2;
    }
    input::TouchPointerEvent touch;
    while (input::TakeTouchPointer(&touch)) {
        if (touch.type == input::TouchPointerEvent::Down) {
            x = (touch.x * 2.0f - 1.0f) * HALF_WIDTH;
            y = (1.0f - touch.y * 2.0f) * HALF_HEIGHT;
            kind = 1;
        }
    }
}

}  // namespace modes
}  // namespace pce
