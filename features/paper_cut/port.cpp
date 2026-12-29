// What Paper Cut's own code asks of the game it runs in (extern/paper_cut/include/port), answered for this one.
#include "hid/manager.h"
#include "hud/hud.h"
#include "port/display.h"
#include "port/pou.h"
#include "port/text_scale.h"
#include "port/ui_kit.h"

// Its settings: settings_store.cpp (the values) and settings_page.cpp (the rows).

extern "C" {

int portInputDisplayPad(int chan, unsigned short* buttons, signed char* sticks, unsigned char* triggers) {
    const hid::Manager* const pads = hid::g_Manager;
    if (chan != 0 || pads == nullptr) {
        return 0;
    }
    // PAD_BUTTON_* of the GameCube, each with the button that does the same here
    static const struct {
        u32 from;
        unsigned short to;
    } BUTTONS[] = {
        {hid::PAD_LEFT, 0x1}, {hid::PAD_RIGHT, 0x2}, {hid::PAD_DOWN, 0x4}, {hid::PAD_UP, 0x8}, {hid::PAD_ZL, 0x10},
        {hid::PAD_R, 0x20}, {hid::PAD_L, 0x40}, {hid::PAD_A, 0x100}, {hid::PAD_B, 0x200}, {hid::PAD_X, 0x400},
        {hid::PAD_Y, 0x800}, {hid::PAD_PLUS | hid::PAD_START, 0x1000},
        {hid::PAD_ZR, 0x2000}, {hid::PAD_MINUS, 0x4000},
    };
    *buttons = 0;
    for (const auto& button : BUTTONS) {
        *buttons |= (pads->m_PadHold & button.from) != 0 ? button.to : 0;
    }
    for (int i = 0; i < 4; i++) {
        sticks[i] = static_cast<signed char>(pads->m_Sticks[i] * 100.0f);
    }
    triggers[0] = (*buttons & 0x40) != 0 ? 255 : 0;
    triggers[1] = (*buttons & 0x20) != 0 ? 255 : 0;
    return 1;
}

}  // extern "C"
