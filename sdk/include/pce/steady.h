#pragma once
// The controllers of one step of the game, held still: while a run is recorded or played again every reading of a step gets the same,
// and it comes from the recording, not from the player's hands, when the run plays again.

#include "pce/pads.h"

namespace pce {
namespace input {

struct Hands {
    PlayerState player = {};  // player 1 as the game reads them: the keys, the screen's buttons and the controller in one
    PlayerState pads[PAD_COUNT] = {};
};

/** What the players hold now, past what is held still. */
Hands ReadHands();
/** Every reading gets these from now on. The mouse gives nothing meanwhile. */
void HoldHands(const Hands& hands);
void LetHandsGo();
bool AreHandsHeld();

/** While one of these is there, this thread reads the players' own hands: for windows that aren't part of the game. */
class OwnHands {
public:
    OwnHands();
    ~OwnHands();
};

}  // namespace input
}  // namespace pce
