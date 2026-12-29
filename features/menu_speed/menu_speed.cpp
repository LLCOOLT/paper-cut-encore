// Paper Cut's "Menu speed". The pause menu waits for the movements of its pages and windows, so moving them faster is all that is needed. What
// goes on for as long as it is seen (the cursor, Mario on his page) keeps its speed.
#include <string.h>

#include "encore/feature_events.h"
#include "gfx/anim/anim_set.h"
#include "port/menu_speed.h"
#include "ui/hud/hud.h"

namespace {

const s32 MOVE_FRAMES = 24;  // about how long the GameCube game's pages take from tab to tab

/** Whether the movement brings something in or takes it away. */
bool IsComingOrGoing(const char* name) {
    static const char* const ENDS[] = {"_In", "_Out", "_Open", "Open", "_Close", "Close"};
    const size_t length = strlen(name);
    for (const char* end : ENDS) {
        const size_t endLength = strlen(end);
        if (length > endLength && strcmp(name + length - endLength, end) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

void pce_PaceMenu(const char* name, gfx::anim::Anim* anim) {
    // (Paper Cut says in how many frames such a movement is over; with "Less flashing" there is none to see)
    const s32 frames = portMenuFrames(MOVE_FRAMES);
    if (frames == MOVE_FRAMES || anim == nullptr || ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_CLOSED || !IsComingOrGoing(name)) {
        return;
    }
    anim->m_Speed = static_cast<f32>(MOVE_FRAMES) / static_cast<f32>(frames);
}
