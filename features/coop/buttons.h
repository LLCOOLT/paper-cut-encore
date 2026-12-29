#pragma once
// What each button of the controllers of players 2 to 4 does: a layout for each of them, kept in the settings.

#include "pce/input.h"

namespace pce {
namespace coop {

const int PAD_PLACES = 16;  // the buttons by their place in input::Button, those of the game and those of a controller alike

/** The controller's button that does the job of the game's `button` for `player` (1 to 3), or -1. */
int GetPlayerButton(int player, int button);
/** Puts it there. The one that had `place` gets what this one had, so that no button is lost. */
void SetPlayerButton(int player, int button, int place);
/** Whether their right stick walks. */
bool IsPlayerSwapped(int player);
void SetPlayerSwapped(int player, bool isOn);
/** Everything on one half of the controller, or as at first. */
enum Half { HALF_BOTH, HALF_LEFT, HALF_RIGHT };
void SetPlayerHalf(int player, Half half);
Half GetPlayerHalf(int player);
/** What the controller of `player` holds, before the layout. */
input::PlayerState GetRawPad(int player);
/** Whether `player` has the keyboard: player 1, or who has traded places with them. */
bool HasKeyboard(int player);
/** What `state` is to the game by the layout of `player`. */
input::PlayerState MapPlayer(int player, const input::PlayerState& state);

}  // namespace coop
}  // namespace pce
