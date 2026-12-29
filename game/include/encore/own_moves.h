#pragma once
// Moves of the features' own in the battle's lists: Bowser's Fire Breath, those of Luigi's partners. With the options off
// every answer here is "nothing new" (features/play_as/own_moves.cpp).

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
void pce_OwnMovesUnitMoves(wld::btl::unit::BTLUNIT* unit);
/** The list `kind` (ACTCLASS_*) of `unit` has `count` moves. Adds or replaces some; returns how many there are then. */
s32 pce_AddOwnMoves(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit, s32 kind, s32 count);
/** `unit` attacks: true each frame while a move of the features' plays in place of its script. */
bool pce_PlayOwnMove(wld::btl::unit::BTLUNIT* unit);
/** What the party menu shows in place of the partner's move `weapon`; may be `weapon` itself. */
const wld::btl::data::WEAPON* pce_GetShownMove(const wld::btl::data::WEAPON* weapon);
