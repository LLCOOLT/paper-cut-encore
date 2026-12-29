#pragma once
// What Remix gives the enemies of an area, in this game's names.

#include <memory>
#include <string>
#include <vector>

#include "port/enemy_variant.h"
#include "types.h"
#include "wld/btl/unit/btlunit.h"

namespace pce {
namespace remix {

/** A status an enemy's attacks may leave or that it starts with. */
struct TraitStatus {
    s32 status;  // wld::btl::STATUS_*
    s32 chance;  // in percent
    s32 turns;
    s32 strength;
};

/** What a line "enemy AREA ENEMY TRAIT ..." gives a kind of enemy. */
struct Trait {
    std::string area;  // empty: every area
    const char* kind = nullptr;
    s32 hpAdded = 0;
    s32 hpPercent = 100;
    s32 attackAdded = 0;
    std::vector<TraitStatus> hits;    // left by its attacks
    std::vector<TraitStatus> starts;  // from the start of the battle
    s32 element = -1;                 // of its attacks, WEAPON_ELEMENT_*
    bool isPiercing = false;
    std::shared_ptr<PortEnemyVariant> version;  // the Enemy maker's, "variant="; none in most lines
};

/** The version of an enemy that the set in force has for `unit` here; null: none. */
const PortEnemyVariant* GetVersion(const wld::btl::unit::BTLUNIT* unit);
/** The traits in force; none while the settings have none. */
const std::vector<Trait>& GetTraits();

/** The unit's name in the game's battle data by its name in a set, or null. */
const char* FindKind(const std::string& name);

}  // namespace remix
}  // namespace pce
