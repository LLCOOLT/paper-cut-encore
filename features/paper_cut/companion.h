#pragma once
// The second screen of a handheld with two (Paper Cut's port/companion.h): what its parts here tell each other. companion_state.cpp
// has what the game knows and does, companion_page.cpp the page, companion_screen.cpp the picture and who gets it.

#include <string>

#include "hud/hud.h"
#include "types.h"

namespace pce {
namespace companion {

// The page's canvas: the lower screen of the handheld that Paper Cut's page is made for.
const f32 PAGE_WIDTH = 1240.0f, PAGE_HEIGHT = 1080.0f;

/** A kind of thing that the page asks the game to do, once Mario is free. */
enum Wish {
    WISH_PARTNER,  // `value`: pouch::PARTY_*
    WISH_ITEM,     // its place in the bag; `target` 0: for Mario, 1: for the partner with him
    WISH_BADGE,    // the place of one that is worn, in the list of all: taken off
    WISH_MENU,     // ui::hud::WIN_MENU_*, -1: where it was; `target` 1: on to the Tattle Log. It opens on the second screen
};
void Ask(Wish wish, int value, int target = 0);

/** Draws the page as it is now and notes what can be touched. */
void DrawPage(hud::Canvas& canvas);
/** A touch on it, in its places. */
void TouchPage(f32 x, f32 y);
/** One of PORT_COMPANION_BUTTON_*. */
void PressPage(int button);

/** Whether somebody shows the second screen's picture now. */
bool IsShowing();
/** The Start menu that is up lies on the second screen: the first one has the game without it. */
bool IsMenuAway();
/** Whether the next menu to open does; for the one who opens it. */
void SetMenuAway(bool isAway);

}  // namespace companion
}  // namespace pce
