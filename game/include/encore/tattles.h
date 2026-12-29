#pragma once
// Goombella's Tattle of the people that Paper Cut has put in a room (features/paper_cut/tattles.cpp).

#include "wld/chr/chr.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The label of what Goombella says of an enemy in a battle: another one when it is Paper Cut's own foe (features/paper_cut/own_foes.h). */
const char* pce_GetOwnFoeTattle(const wld::btl::unit::BTLUNIT* unit, const char* label);
/** She has said it. True: it was such a foe, which has its own place in the log, and the game's enemy isn't tattled by it. */
bool pce_NoteOwnFoeTattled(const wld::btl::unit::BTLUNIT* unit);

/** The label of the text about `chr`: the game's own, or Paper Cut's when the game has none about him; "" when there is none. */
const char* pce_GetTattle(const wld::chr::Chr* chr);
/** The label that a talk shows: another one when it is Goombella's about a room that the game says nothing about. */
const char* pce_GetRoomTattle(const char* label);
