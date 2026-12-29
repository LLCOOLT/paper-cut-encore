#pragma once
// The pointer that Paper Cut's own "Mouse in menus" gives to this game's lists (controllers_menu.cpp).

namespace pce {
namespace input {
struct Mouse;
}

namespace paper_cut {

/**
 * What the pointer did over a menu since the last frame, as the mouse would tell it. False: Paper Cut's file doesn't take
 * part, and the mouse itself counts.
 */
bool TakePointer(input::Mouse* mouse);

/** Whether the mouse was moved with its button held since the last call: for a number's bar, which follows it. -1 to 1, y up. */
bool TakeDrag(float* x, float* y);

/** Whether what a menu shows goes along with a finger that is moved on it. A tap there counts when the finger is lifted. */
bool IsScrolledByDrag();
/** A finger comes down; whether something went along with it since. */
void BeginDrag();
bool HasScrolled();

}  // namespace paper_cut
}  // namespace pce
