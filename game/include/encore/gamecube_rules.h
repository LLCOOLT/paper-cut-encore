#pragma once
// The GameCube game's rules in the place of this game's, one by one (features/paper_cut/itself_rules.cpp): Paper Cut's row
// "Remake rules" chooses them. While a rule is on, which it is by default, each function gives back what it was given.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** How long the sleep of a weapon lasts that belongs to the item `itemId`. */
s32 pce_PickSleepTurns(const char* itemId, s32 turns);
/** The chance in a hundred that a hit wakes a sleeper. */
s32 pce_PickWakeRate(s32 rate);
/** Whether nothing can confuse Mario's side in a match of the Glitz Pit. */
bool pce_IsArenaHeadClear();
/** What an explosion does to a part of `target`: unit::DEFENCE_ATTR_*. */
s32 pce_PickBlastDefence(const wld::btl::unit::BTLUNIT* target, s32 attribute);
/** A weapon's data::WEAPON_SPECIAL_FLAG_*, used by `attacker`, which for the stage and the audience is the system's unit. */
u32 pce_PickPiercing(const wld::btl::unit::BTLUNIT* attacker, u32 flags);
/** Whether a level-up heals the partners that aren't in the battle. */
bool pce_HealsEveryPartner();
/** Whether Merlee's charm for Star Points can still come at level 99. */
bool pce_KeepsMerleeExp();
