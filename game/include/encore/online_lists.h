#pragma once
// What the game's lists, counters and windows show, for the players who see the host's game (features/online/host_list.cpp and
// host_pages.cpp).

#include "types.h"

namespace ui {
namespace hud {
class Keyboard;
class Model;
}  // namespace hud
}  // namespace ui

/** A row of the select window is drawn: the label of its text ("" for an item's own name) and its price, -1: none. */
void pce_TellListRow(s32 index, const char* label, s32 price);
/** The counter of ui::hud::COUNTER_* is up in this frame, at `value`. */
void pce_TellCounter(s32 kind, s32 value);

/** One thing that a script does to a layout it shows (script/ui/model.cpp), by its native's name. */
enum pce_ModelAct : u8 {
    PCE_MODEL_CREATE,   // a: the layout
    PCE_MODEL_VISIBLE,  // x: whether
    PCE_MODEL_POS,      // a: the part, "" for all; place
    PCE_MODEL_SCALE,    // place
    PCE_MODEL_LOCATOR,  // a: on the part, "" for the layout; b
    PCE_MODEL_ANIME,    // a: the part or ""; b: its name; x: the channel; y: from the start though it plays
    PCE_MODEL_SPEED,    // a, x; place[0]
    PCE_MODEL_FRAME,    // a, x; place[0]
    PCE_MODEL_TEXT,     // a: the part or ""; b: the node; c: the message; count numbers x, y, z
    PCE_MODEL_NAME,     // b: the node; c: the message; a: the text put in; x: the number
    PCE_MODEL_CLOSE,
};
struct pce_ModelStep {
    pce_ModelAct act;
    const char* a = "";
    const char* b = "";
    const char* c = "";
    s32 x = 0, y = 0, z = 0, count = 0;
    f32 place[3] = {};
};
/** A script has just done this. */
void pce_TellModel(ui::hud::Model* model, const pce_ModelStep& step);

const int PCE_KEYBOARD_SLOTS = 8, PCE_KEY_LENGTH = 16;
/** A key by the letters it types: another game's keyboard may have it elsewhere, or not at all. */
struct pce_KeyText {
    s32 length = 0;  // 0: none
    u16 text[PCE_KEY_LENGTH] = {};
};
/** What the name entry shows. */
struct pce_KeyboardState {
    s32 type = 0;
    pce_KeyText cursor;
    u32 decisionDir = 0;  // not 0: the hand is on the button
    s32 slot = 0;
    bool isConfirming = false;
    pce_KeyText keys[PCE_KEYBOARD_SLOTS];
};
/** False while it is still being made or closes. */
bool pce_ReadKeyboard(const ui::hud::Keyboard* keyboard, pce_KeyboardState* state);
/** One that shows another game's: this game's buttons do nothing to it. Null: none. There is one at most. */
void pce_SetKeyboardCopy(ui::hud::Keyboard* keyboard);
/** To be called each frame until it shows this. */
void pce_ShowKeyboard(const pce_KeyboardState& state);

/** The lights of a house as a script has just set them: all with the name `light` ("": every one), or by an animation of that name. */
void pce_TellHouseLight(const char* house, const char* light, bool isAnime, f32 intensity);
void pce_SetHouseLight(const char* house, const char* light, bool isAnime, f32 intensity);
/** Whether filters of the picture leave a house alone, as a script has just said. */
void pce_TellHouseMask(const char* house, bool isMasked);
void pce_SetHouseMask(const char* house, bool isMasked);
