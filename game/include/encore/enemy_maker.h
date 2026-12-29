#pragma once
// What the battles ask the enemy maker (features/enemy_maker).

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

/** Makes a unit that enters a battle the player's version of its kind, if there is one. */
void pce_ChangeEnemy(wld::btl::unit::BTLUNIT* unit);
/** The weapon as this attacker uses it: itself, or a copy with the move the enemy borrows. */
wld::btl::data::WEAPON* pce_ChangeEnemyWeapon(const wld::btl::unit::BTLUNIT* attacker, wld::btl::data::WEAPON* weapon);
/** The damage of a hit with the enemies' own attack and defence. `result` is BattleCalculateDamage's. */
s32 pce_ChangeEnemyDamage(wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage, u32* result);
/** The coins this enemy leaves on top of the game's. */
s32 pce_GetEnemyCoins(const wld::btl::unit::BTLUNIT* unit);
