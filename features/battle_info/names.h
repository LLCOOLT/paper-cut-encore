#pragma once
// The names the battle information shows.

#include <string>

#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"

namespace battle_info {

/** The battle log's line for a status that `unit` shrugged off. */
void NoteResisted(wld::btl::unit::BTLUNIT* unit, s32 status);

/** A unit's name, as the target choice writes it. */
std::u16string GetUnitName(wld::btl::unit::BTLUNIT* unit);
/** The name of a STATUS_*, "" for the ones that are not shown. */
std::u16string GetStatusName(s32 status);
/** Whether the unit's HP shows: it was tattled, or the badge for it is on. What is not known yet stays a secret. */
bool IsHpShown(wld::btl::unit::BTLUNIT* unit);
bool IsDead(wld::btl::unit::BTLUNIT* unit);
/** Whether the player chooses a command now. */
bool IsChoosing();

}  // namespace battle_info
