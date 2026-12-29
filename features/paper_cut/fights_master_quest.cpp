// The set of Master Quest and Remix that is in play. Which one it is, its text and the player's own sets are Paper Cut's
// (src/common/master_quest_*_pc.c); features/remix puts its fights and traits into the battles.
#include "fights_master_quest.h"

#include "fights_rules.h"
#include "port/gc_numbers.h"
#include "port/master_quest.h"
#include "port/master_quest_sets.h"
#include "port/remix2.h"
#include "port/settings.h"
#include "wld/btl/data/unit_data.h"

namespace pce {
namespace fights {
namespace {

namespace data = wld::btl::data;

const char* FindKind(int unit) {
    const char* const name = portMasterQuestUnitName(unit);
    return name != nullptr ? remix::FindKind(name) : nullptr;
}

s32 GetElement(int element) {
    switch (element) {
    case GC_ELEMENT_NORMAL:
        return static_cast<s32>(data::WEAPON_ELEMENT_NONE);
    case GC_ELEMENT_FIRE:
        return static_cast<s32>(data::WEAPON_ELEMENT_FIRE);
    case GC_ELEMENT_ICE:
        return static_cast<s32>(data::WEAPON_ELEMENT_COLD);
    case GC_ELEMENT_EXPLOSION:
        return static_cast<s32>(data::WEAPON_ELEMENT_EXPLOSION);
    case GC_ELEMENT_ELECTRIC:
        return static_cast<s32>(data::WEAPON_ELEMENT_THUNDER);
    default:
        return -1;
    }
}

/** The statuses have the same numbers in both games. */
void AddStatuses(const PortMqStatus (&from)[2], std::vector<remix::TraitStatus>* to) {
    for (const PortMqStatus& status : from) {
        if (status.type >= 0) {
            to->push_back({status.type, status.chance, status.turns, status.strength});
        }
    }
}

BattleSet Read(const PortMqSet& from) {
    BattleSet set;
    for (int i = 0; i < from.fightCount; i++) {
        const PortMqFight& line = from.fights[i];
        SetFight fight = {line.area, FindKind(line.lead), {}};
        for (int k = 0; k < line.count; k++) {
            if (const char* const kind = FindKind(line.units[k])) {
                fight.kinds.push_back(kind);
            }
        }
        if (fight.lead != nullptr && !fight.kinds.empty()) {
            set.fights.push_back(fight);
        }
    }
    for (int i = 0; i < from.enemyCount; i++) {
        const PortMqEnemy& line = from.enemies[i];
        remix::Trait trait;
        trait.area = line.area;
        trait.kind = FindKind(line.unit);
        trait.hpAdded = line.hpAdd;
        trait.hpPercent = line.hpPercent;
        trait.attackAdded = line.atkAdd;
        trait.element = GetElement(line.element);
        trait.isPiercing = line.pierce != 0;
        AddStatuses(line.hit, &trait.hits);
        AddStatuses(line.start, &trait.starts);
        if (line.variant > 0 && line.variant <= from.variantCount) {
            trait.version = std::make_shared<PortEnemyVariant>(from.variants[line.variant - 1]);
        }
        if (trait.kind != nullptr) {
            set.traits.push_back(trait);
        }
    }
    return set;
}

}  // namespace

const BattleSet& GetBattleSet() {
    static BattleSet s_Set;
    static const PortMqSet* s_From = nullptr;
    static int s_Version = -1, s_Own = -1;
    // Legend has the same enemies as Master Quest in the ways they fight, without their numbers.
    const PortMqSet* from = portMasterQuestActive();
    if (from == nullptr && IsLegend()) {
        from = portMasterQuestLegendSet();
    }
    // The player's own sets are all read into the same place.
    const int version = gPortMasterQuestVersion, own = gPortMasterQuestSet != nullptr ? *gPortMasterQuestSet : 0;
    if (from != s_From || version != s_Version || own != s_Own) {
        s_From = from;
        s_Version = version;
        s_Own = own;
        s_Set = from != nullptr ? Read(*from) : BattleSet();
    }
    return s_Set;
}

}  // namespace fights
}  // namespace pce
