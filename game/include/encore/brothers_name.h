#pragma once
// What the game asks and tells Brothers mode (features/brothers) outside the battle's own turns.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** Mario has just been given `hp` and `fp` on the field, whether he needed them or not; PCE_HEAL_FULL: he was filled up. */
void pce_BrothersHeal(s32 hp, s32 fp);
const s32 PCE_HEAL_FULL = 9999;
/** Whether the script that calls is a Heart Block's look at who is hurt, and Luigi is: it doesn't work when everybody is full. */
bool pce_BrothersNeedHeartBlock();
/** Whether Luigi has the partner's place in this battle: the status bar has no partner then, in his own turn either, when the first fighter would count as one. */
bool pce_BrothersFillPartnersPlace();
/** A file has been loaded. */
void pce_BrothersFileLoaded();

/** The label of the game's text with this unit's name when he is Luigi, else `label`: he is a unit of Mario's kind and would be called like him. */
const char* pce_BrothersName(const wld::btl::unit::BTLUNIT* unit, const char* label);
