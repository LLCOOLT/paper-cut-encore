// A partner whom Mario hasn't met yet, lent to a player while he has none to spare: somebody to walk about with. Nobody joins,
// the lent one has no ability and no turn in a battle, and leaves as soon as one of Mario's own partners is free.
#pragma once

#include "types.h"

namespace pce {
namespace coop {

/** Whether the companion `id` (pouch::PARTY_*) is only lent. */
bool IsLent(s32 id);
/** The next one who may be lent after `id`, himself lent, or 0. */
s32 GetNextLent(s32 id);

}  // namespace coop
}  // namespace pce
