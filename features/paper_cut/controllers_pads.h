#pragma once
// The controllers as Paper Cut's code sees them (the PAD functions of dolphin/pad.h, controllers_pads.cpp), for the rest of
// features/paper_cut. For the main thread.
#include <SDL3/SDL_gamepad.h>
#include <stdint.h>

namespace pce {
namespace input {
struct Controls;
struct Mouse;
}  // namespace input

namespace paper_cut {

/**
 * The number that Paper Cut's actions have for the controller of a player, 0 to 3 (bindact::hostPads: its place in
 * pce/pads.h and one); 0 for none.
 */
SDL_JoystickID GetPadNumber(int port);

/** A key by Windows' number, as the options have it, for SDL; SDL_SCANCODE_UNKNOWN for none. */
int GetScancode(int key);

/** Whether the right stick walks and the left one is the game's right one. */
bool IsStickSwapped();

/** What Paper Cut's code has set for the controllers and this game's options don't have: the sticks changed over, the light. */
void ApplyPads(input::Controls* controls);

/** Gives the controllers' buttons the places they have without any setting. */
void RestorePadButtons();

/** The mouse of this frame, given to Paper Cut's code as the events it knows. */
void SendMouse(const input::Mouse& mouse);

/** For tests: the buttons of a controller that isn't there (bits: input::Button), as the events that a real one's make. */
void PressTestPad(uint32_t buttons);

/** For the tests: the step's controller is one that SDL knows, too, as if it were plugged in. */
bool AttachTestPad();

/** For the tests: a controller that Windows gives no number, a Switch one or another by its product's number, and what is held on it.
 * The buttons are SDL's, by their place. */
bool HoldExtraPad(uint16_t vendor, uint16_t product, uint32_t buttons, int leftX, int leftY);

}  // namespace paper_cut
}  // namespace pce
