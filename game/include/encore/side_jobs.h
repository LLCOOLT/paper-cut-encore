#pragma once
// The calls of features/side_jobs in the game.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** The damage of a hit by the enemy of a wanted poster, which is stronger than others of its kind. */
s32 pce_ChangeWantedDamage(const wld::btl::unit::BTLUNIT* attacker, s32 damage);
