#pragma once
// The rules that a slot of an Archipelago server brings along (features/paper_cut/world_slot.cpp). Without such a slot each of
// these leaves things as they are.

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct ENTRYUNIT;
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** The gauge for running away starts full: the rate it starts at. */
s32 pce_GetEscapeRate(s32 rate);
/** Mario is as fast on the Moon as elsewhere. */
bool pce_IsFastOnMoon();
/** The condition of every match counts as kept. */
bool pce_KeepsEveryCondition();

// An enemy that stands in another's place (features/paper_cut/world_slot_fights.cpp).
/** `unit` was made from `entry` and has its HP. */
void pce_SlotUnitEntry(wld::btl::unit::BTLUNIT* unit, const wld::btl::data::ENTRYUNIT* entry);
/** The damage of its attack before anything is added, and its defence. */
s32 pce_ChangeSlotAttack(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::data::WEAPON* weapon, s32 damage);
s32 pce_ChangeSlotDefence(const wld::btl::unit::BTLUNIT* target, s32 defence);
