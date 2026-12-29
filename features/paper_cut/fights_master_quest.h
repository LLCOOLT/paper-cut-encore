#pragma once
// The set of Master Quest and Remix that is in play (extern/paper_cut/include/port/master_quest.h), in this game's names.

#include <string>
#include <vector>

#include "remix/sets.h"

namespace pce {
namespace fights {

struct SetFight {
    std::string area;
    const char* lead;                // the kind of the group's first enemy in the game
    std::vector<const char*> kinds;  // of the one to five enemies that take their places
};
struct BattleSet {
    std::vector<SetFight> fights;
    std::vector<remix::Trait> traits;
};

/** By the settings now, empty when nothing is remixed. It stays as it is until the settings change. */
const BattleSet& GetBattleSet();

}  // namespace fights
}  // namespace pce
