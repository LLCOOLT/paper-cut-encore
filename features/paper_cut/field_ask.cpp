// The card of a small question over the field (port/field_ask_card.h): when it may come up, and player 1's buttons for it.
#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "port/field_ask.h"
#include "port/field_ask_card.h"

extern "C" {
int portMenuOpen(void);
int portSettingsIsOpen(void);
int portSpeechWindowUp(void);
}

namespace {

using namespace pce;

const int STICK_PUSHED = input::STICK_MAX / 4;

keys::Filter s_Keys([] { return hud::IsInGame(); }, [](input::PlayerState& pad) {
    const bool isMoved = pad.leftX > STICK_PUSHED || pad.leftX < -STICK_PUSHED || pad.leftY > STICK_PUSHED || pad.leftY < -STICK_PUSHED;
    pad.buttons &= ~portFieldAskKeys(pad.buttons, isMoved ? 1 : 0, input::Button_A, input::Button_B);
});

}  // namespace

extern "C" {

int portFieldAskFree(void) {
    return portMenuOpen() || portSpeechWindowUp() || portSettingsIsOpen() || features::IsPageOpen() ? 0 : 1;
}

/** Where a click or a tap was, in the units of the card: from the middle of the picture, up is positive. */
int portFieldAskPointed(float* x, float* y) {
    const game_ui::Pointer pointer = game_ui::ReadPointer(1000.0f);
    if (!pointer.isPress) {
        return 0;
    }
    const float HALF_WIDTH = 304.0f * 4.0f / 3.0f;  // (as in ui_kit.cpp)
    *x = pointer.x / (hud::WIDTH * 0.5f) * HALF_WIDTH;
    *y = pointer.y / (hud::HEIGHT * 0.5f) * 240.0f;
    return 1;
}

void portFieldAskShow(void (*draw)(void)) { draw(); }

}  // extern "C"
