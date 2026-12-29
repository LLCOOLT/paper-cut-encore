#pragma once
// What the damage code asks the raid boss (features/raid). Outside a raid both give back what they get.

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** An attack on `target` begins: the weapon it is made with. */
wld::btl::data::WEAPON* pce_RaidWeapon(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target,
                                       wld::btl::data::WEAPON* weapon);
/** The HP `target` is about to lose by a hit of `attacker`. */
s32 pce_RaidDamage(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage);
