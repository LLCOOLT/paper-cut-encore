#include "comfort_prompts.h"

#include <stdlib.h>

#include "button_prompts.h"
#include "comfort_setting.h"
#include "hud/keys.h"
#include "pce/controls.h"
#include "pce/hotkeys.h"
#include "pce/input.h"
#include "pce/touch.h"

namespace {

using namespace pce;

const paper_cut::Setting s_Choice("button_prompts");
enum { USED_NOTHING, USED_KEYBOARD, USED_PAD, USED_TOUCH } s_Used;

bool IsKeyboardUsed(const input::Controls& controls) {
    for (const auto& keys : controls.keys) {
        for (const uint8_t key : keys) {
            if (key != 0 && input::IsKeyHeld(key)) {
                return true;
            }
        }
    }
    return false;
}

bool IsUsed(const input::PlayerState& pad) {
    const int HALF = 16000;
    bool isUsed = pad.buttons != 0;
    for (const int stick : {pad.leftX, pad.leftY, pad.rightX, pad.rightY}) {
        isUsed = isUsed || abs(stick) > HALF;
    }
    return isUsed;
}

/** Whether a finger is on the screen or holds one of its controls, which have the names of the console's buttons. */
bool IsTouchUsed() {
    if (input::TakeTouchUsed()) {
        return true;
    }
    const input::TouchState touch = input::GetTouchState();
    return touch.buttons != 0 || touch.leftX != 0 || touch.leftY != 0 || touch.rightX != 0 || touch.rightY != 0;
}

// What reaches the game comes from the on-screen controls, the keyboard or a controller; only the first two can be asked by
// themselves.
keys::Filter s_Filter([] { return s_Choice.Get() == kAuto; }, [](input::PlayerState& pad) {
    // A key or a finger that was just let go can still be in `pad` for a frame, which is no controller.
    const int KEY_FRAMES = 4, TOUCH_FRAMES = 15;  // (a tap on a menu presses its button a little later)
    static int s_KeyFrames = 0;
    if (IsTouchUsed()) {
        s_Used = USED_TOUCH;
        s_KeyFrames = TOUCH_FRAMES;
    } else if (IsKeyboardUsed(input::GetControls())) {
        s_Used = USED_KEYBOARD;
        s_KeyFrames = KEY_FRAMES;
    } else if (s_KeyFrames > 0) {
        s_KeyFrames--;
    } else if (IsUsed(pad)) {
        s_Used = USED_PAD;
    }
});

}  // namespace

bool pce::paper_cut::GetPromptStyle(GlyphStyle* style) {
    switch (s_Choice.Get()) {
        case kXbox: *style = GlyphStyle::Xbox; return true;
        case kPlayStation: *style = GlyphStyle::PlayStation; return true;
        case kSwitch: *style = GlyphStyle::Switch; return true;
        case kKeyboard: *style = GlyphStyle::Keyboard; return true;
        case kSteamDeck: *style = GlyphStyle::SteamDeck; return true;
        case kOriginal: return false;
        default: break;
    }
    if (s_Used == USED_NOTHING || s_Used == USED_TOUCH) {
        return false;  // the game's own
    }
    *style = s_Used == USED_KEYBOARD                                                 ? GlyphStyle::Keyboard
             : input::GetControls().controller == input::Controller_PlayStation ? GlyphStyle::PlayStation
                                                                                 : GlyphStyle::Xbox;
    return true;
}
