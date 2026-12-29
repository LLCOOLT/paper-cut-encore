#pragma once
#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace level_sync {

/** Whether enemies are raised to Mario's level now. */
bool IsOn();
/** The level of a kind of unit, by its name in the game's battle data; 0 when it has none. */
s32 GetKindLevel(const char* kind);
/** The most HP and the damage of an enemy once it is raised to Mario's level. */
s32 ChangeHp(const wld::btl::unit::BTLUNIT* unit, s32 hp);
s32 ChangeDamage(const wld::btl::unit::BTLUNIT* attacker, s32 damage);

}  // namespace level_sync
}  // namespace pce
