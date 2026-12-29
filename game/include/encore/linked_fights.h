#pragma once
// The bosses of the player's other games in battle (features/paper_cut/linked_fights.cpp).

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
}
namespace unit {
class BTLUNIT;
class UNITPARTS;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The group of a battle against one of these bosses; null: `id` is another battle. */
const wld::btl::data::BattleGroupData* pce_FindLinkedGroup(const char* id);
/** A unit has entered the battle: it may be one of a boss's fight. */
void pce_LinkedFightEnters(wld::btl::unit::BTLUNIT* unit);
/** The same for one of the other game's enemies in a battle of this game's, after its numbers have been set. */
void pce_LinkedGuestEnters(wld::btl::unit::BTLUNIT* unit);
/** One frame of the act of `unit`; false: the game's own runs. */
bool pce_LinkedFightActs(wld::btl::unit::BTLUNIT* unit);
/** The act of a unit is over, and what follows from its hits still goes on. */
bool pce_LinkedFightIsBusy();
/** The HP that a hit takes from `target`. */
s32 pce_LinkedFightDamage(wld::btl::unit::BTLUNIT* target, s32 damage, u32* result, u32 specialFlags);
/** Whether a guard of this kind (BTL_PRIZELV_*) is to be heard now. */
bool pce_HasGuardSound(s32 type);
/** The label of the Tattle of a unit, `label` by the game. */
const char* pce_LinkedFightTattle(const wld::btl::unit::BTLUNIT* unit, const char* label);
/** The game has no card with a picture and numbers of it for the Tattle. */
bool pce_HasNoTattleCard(const wld::btl::unit::BTLUNIT* unit);
/** Goombella has tattled it; true: the game keeps nothing. */
bool pce_LinkedFightTattled(wld::btl::unit::BTLUNIT* unit);

/** Whether the unit, whose turn it is, is a linked partner still out of sight (Bow after Outta Sight): the turn is lost, and counted. */
bool pce_LosesTurnHidden(wld::btl::unit::BTLUNIT* unit);
