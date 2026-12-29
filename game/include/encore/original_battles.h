#pragma once
// The GameCube game's rules of battles in the place of this game's (features/paper_cut/original_battles.cpp), each while its
// switch is on (original_rules.h). With all of them off every function gives back what it was given, or false.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** The level of a unit kind ("UNITKIND_ENEMY_..."), by which it gives its Star Points. */
s32 pce_PickEnemyLevel(const char* kind, s32 level);
/** The turns of the poison, the sleep or the stop (wld::btl::STATUS_*) that the weapon of this name brings. */
s32 pce_PickStatusTurns(const char* weapon, u32 status, s32 turns);
/** Whether a boss of this kind counts as tattled because an earlier form was. */
bool pce_IsTattledInOtherForm(const char* kind);
/** Whether this unit can't be tattled at all. */
bool pce_IsTattleBarred(const wld::btl::unit::BTLUNIT* unit);
/** Whether the command menu has no list of the tattles so far. */
bool pce_HasNoTattleList();
