#pragma once
// The mouse in the menus.

#include "types.h"

namespace ui {
class Layer;
namespace hud {
struct SelectWork;
}
}  // namespace ui

namespace pce {
namespace input {
struct Mouse;
}
namespace menu_mouse {

/** The same for the Start menu (start_menu.cpp). False: it isn't up, or a page of ours has it; else whether the pointer is on a place. */
bool PointAtStartMenu(const input::Mouse& mouse, bool* isOnPlace);
/** The same for a battle's menus (battle.cpp), clicks and all. False: none is up. */
bool PointAtBattle(const input::Mouse& mouse);
bool IsBattleMenuUp();

/** A place in the units of a menu's scene: from the middle of the picture, y up. */
struct Spot {
    f32 x = 0.0f, y = 0.0f;
    bool isThere = false;
};
/** The pointer's place in the scene of `layer`: its camera is asked for two points, and what is between them is straight. */
Spot GetPointer(const input::Mouse& mouse, const ui::Layer& layer);

/**
 * For a menu of the game's that has its own work with the pointer, in each frame in which it takes the buttons: the mouse, or null while
 * it lies still (the keys have the cursor then) or is off the picture. Clicks are the A Button, but only on what SetOnRow has named.
 */
const input::Mouse* TakeListPointer();
void SetOnRow(bool isOnRow);

/** One frame. */
void Update();
/** Whether a list of the game's own is up, whose rows the pointer picks. */
bool IsListUp();
/** The window of goods or items in which the player chooses now, or null. */
const ui::hud::SelectWork* GetOpenSelect();
/** Whether it is the world map, which moves under the pointer instead. */
bool IsMapUp();
/** The rows of the list whose scroll bar is at this place (as input::Mouse has it), for each half of the picture's height; 0: no bar. */
f32 GetRowsAtBar(f32 x, f32 y);

}  // namespace menu_mouse
}  // namespace pce

namespace ui {
namespace hud {
class Keyboard;
}
}  // namespace ui

/** The same for the keyboard for a name (keyboard.cpp): the finger goes to the key. */
void pce_PointKeyboard(ui::hud::Keyboard* keyboard);

/** The row of a list the pointer is on, out of `count`; `row`, the one the cursor is on, when the mouse picks none. */
s32 pce_GetPointedRow(ui::Layer& layer, s32 count, s32 row);
/** The same for the file screen's cards, each a layer of its own. */
s32 pce_GetPointedFile(ui::Layer* files, s32 count, s32 cursor);
