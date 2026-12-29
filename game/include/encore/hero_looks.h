#pragma once
// Whoever is wanted in the place of a Mario that isn't the player's, such as another player's (features/play_as/looks.cpp).

#include "types.h"

namespace wld {
namespace fld {
namespace data {
struct ModelSet;
}  // namespace data
}  // namespace fld
}  // namespace wld

/**
 * `set`, one of Mario's, is about to be loaded for somebody who plays as `who` (PORT_PLAY_AS_*). Returns `set`, or a copy that has the
 * hero's files behind its own; it stays valid. After each frame of the model's animations pce_UpdateLook (encore/play_as.h) shows him.
 */
const wld::fld::data::ModelSet* pce_AddHero(const wld::fld::data::ModelSet* set, s32 who);
