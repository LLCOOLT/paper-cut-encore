#pragma once
// What the battle asks the duo moves (features/duo_moves). With the option off, all answers are "nothing new".

#include "types.h"

namespace wld {
namespace btl {
class CommandWork;
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The turn of `unit` begins. */
void pce_DuoUnitMoves(wld::btl::unit::BTLUNIT* unit);
/** Adds the duo moves of the list `kind` (ACTCLASS_*) after its `count` entries; returns how many there are then. */
s32 pce_AddDuoMoves(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit, s32 kind, s32 count);
/** The label of the ring's entry for the Bros. Attacks in the turn of `unit`, or null: there is none. */
const char* pce_GetBrosEntry(wld::btl::unit::BTLUNIT* unit);
/** `weapon` guards or hides Mario, and `unit` is the partner of player 3 or 4, whose guard would not end (world_moves.cpp). */
bool pce_IsMarioGuard(const wld::btl::unit::BTLUNIT* unit, const wld::btl::data::WEAPON* weapon);
/** False: `weapon` is a duo move, and the other of the two cannot join in now; or pce_IsMarioGuard. */
bool pce_CanPlayDuoMove(wld::btl::unit::BTLUNIT* unit, const wld::btl::data::WEAPON* weapon);
/** Why such a move is grey then: a number for CommandWork::m_CmdError after those of the game. */
s32 pce_GetDuoMoveError(const wld::btl::data::WEAPON* weapon);
/** The label of what is said for `error`; `own` is the game's. */
const char* pce_GetCommandError(s32 error, const char* own);
/** `unit` attacks: true each frame while a duo move plays in place of its script. */
bool pce_PlayDuoMove(wld::btl::unit::BTLUNIT* unit);

/** Whether the players can have duo moves now, and whether one plays. */
bool pce_AreDuoMovesOn();
bool pce_IsDuoMovePlaying();
