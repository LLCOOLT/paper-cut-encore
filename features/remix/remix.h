#pragma once
#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct ENTRYUNIT;
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace remix {

using wld::btl::unit::BTLUNIT;

/** The remix seed: everything that is remixed is chosen by it. */
u32 GetSeed();
/** A number made of `number` and `text`: always the same for the same two. */
u32 Hash(u32 number, const char* text);
/** A new game begins: nothing of the remix waits for it any more. */
inline void Begin() {}
/** Whether the fights are Master Quest's or the player's own. */
bool IsMasterQuest();

/**
 * A unit of this kind in one of the area's own groups, to be copied: with its height and its items; or null. The groups of
 * one area are loaded at a time, but the pictures and moves of every enemy are there from the start.
 */
const wld::btl::data::ENTRYUNIT* FindUnit(const char* kind);
/** Whether the unit is of this kind, by its name in the game's battle data. */
bool IsKind(const BTLUNIT* unit, const char* kind);

/** The most HP of an enemy with its traits, and of a boss made harder. */
s32 ChangeHp(const BTLUNIT* unit, s32 hp);
/** The damage of a hit, by or on a boss that is remixed. */
s32 ChangeDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage);

}  // namespace remix
}  // namespace pce
