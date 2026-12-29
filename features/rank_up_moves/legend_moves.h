#pragma once
// The new move that each partner has with Legend rank. Each is one of the partner's own moves with changes: the game's script plays it with
// the game's weapon, which has the new move's numbers for as long as it plays. Only the parade of headbonks has a script of ours.

#include "types.h"
#include "wld/btl/data/unit_data.h"

namespace pce {
namespace legend {

/** Whether the partner (PARTY_*) has Legend rank and the option is on. */
bool HasRank(s32 party);
/** The move as it stands in the lists; null when the battle's data has no such partner. */
wld::btl::data::WEAPON* GetMove(s32 party);

}  // namespace legend
}  // namespace pce
