#pragma once
// Paper Cut's keys on the pages of the Start menu ("Wardrobe", "Storage", "Loadouts"): buttons of the game's own menu on the
// page's sheet, beside the window that explains things. They move with the sheet, and a click or a tap presses them.

#include <string>

#include "types.h"

namespace pce {
namespace game_ui {
struct Pointer;
}
namespace sheet_keys {

/** Their places: under the sheet, at the left of the help window and at its right. */
enum Slot { LEFT_TOP, LEFT_BOTTOM, RIGHT_TOP, RIGHT_BOTTOM, SLOT_COUNT };

/**
 * For the page that is open, in each frame in which it takes the buttons: the key is there, with `text`, whose marks ({X}) become
 * the game's pictures of the buttons. True: it has just been pressed with the mouse or a finger. The controller's button for it is the page's own to read. `isOverWindow`: the page has a
 * window up, and the key lies over it.
 */
bool Show(Slot slot, const std::u16string& text, bool isOverWindow = false);

/**
 * For the pointer in the Start menu (features/menu_mouse), a finger's taps too: whether one of the keys is at this place of the menu's scene.
 * It lights up, and a click presses it.
 */
bool PointAt(f32 x, f32 y, bool isClick);

/** What the mouse and the fingers did in this frame, for a page that has more than these keys. */
const game_ui::Pointer& GetPointer();

}  // namespace sheet_keys
}  // namespace pce
