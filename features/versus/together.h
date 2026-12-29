#pragma once
// A versus fight of a room (features/online): every game runs the same mode, set-up and bouts, each player has the menus of his side,
// and the battles themselves are shared as those of the adventure are. The host starts it, by his set-up, and draws what is by chance.

#include "paper_cut/online_versus.h"
#include "types.h"

namespace pce {
namespace versus {
namespace together {

/** In a room with others, where a versus fight is everybody's. */
bool IsRoom();
/** Why this player can't start one there, in English; null: he can. */
const char* GetHindrance();
/** The host starts it: the others' games go into the mode as well. */
void Ask(bool isShowdown);

/** The mode that begins is the room's. */
bool Begin();
bool IsOn();
/** The next bout can be asked for: the others are there, or the host has told it, or nothing will come any more. */
bool IsBoutKnown();
/** The host tells `bout`; the others get his. The next battle is a shared one then. False: it is over, as somebody has left. */
bool TakeBout(paper_cut::VersusBout* bout);
/** The room's player who has `side` in this bout, by name. */
int GetSeat(int side);
/** This game leaves the mode. */
void End();

}  // namespace together
}  // namespace versus
}  // namespace pce
