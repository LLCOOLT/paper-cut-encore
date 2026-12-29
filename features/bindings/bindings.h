#pragma once
// The player's keys and buttons, and the frame of everything here that has to do with controllers.

#include <string>

#include "types.h"

/** Called by the input manager once a frame, after it has read the controllers and before the game looks at them. */
void pce_ControlsFrame();

namespace pce {
namespace bindings {

/** The game sees these buttons (hid::PAD_*) as held in the next frame, besides what the player holds. */
void Press(u32 buttons);

/** What the menu calls the first key set for a button of the game (its place in input::Button); empty when it has none. */
std::string GetKeyName(int button);
/** The same with both keys. */
std::string GetKeyNames(int button);
/** The controller's button that does its job, or -1. */
int GetPadButton(int button);
/** What the menu calls that one; empty when there is none. */
std::string GetPadButtonName(int button);

/** The columns of a control (input::Control): its key, its second key, the controller's button, and, apart from those, its second button. */
enum Cell { CELL_KEY, CELL_SECOND_KEY, CELL_BUTTON, CELL_COUNT, CELL_SECOND_BUTTON = CELL_COUNT };
/** What the menu calls the control. */
std::string GetControlName(int control);
/** Whether the control has such a cell: a stick's direction has no button. */
bool HasCell(int control, int cell);
/** What is in it: Windows' number of a key (0: none), or a button's place in input::Button (-1: none), or a stick's direction in input::Control. */
int GetCell(int control, int cell);
std::string GetCellName(int control, int cell);
/** Puts it there, and takes it from the control that had it, unless both keep it. False: that key or button can't be one of the game's. */
bool SetCell(int control, int cell, int value, bool isKeptByBoth = false);
void ResetControl(int control);

/** The number of the input manager's frame. */
u32 GetFrame();

}  // namespace bindings
}  // namespace pce
