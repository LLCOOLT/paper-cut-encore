// What a file has of the things that can be collected, and the counters that the features here add to. The achievements
// themselves, their page and their toasts are Paper Cut's (port/achievements.h, features/paper_cut/field_achievements.cpp).
#include "achievements.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "badge_try/badge_try.h"
#include "encore/features.h"
#include "port/achievements.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/res/res.h"

namespace pce {
namespace achievements {
namespace {

s32 CountFlags(const char* format, s32 first, s32 last, s32* total) {
    s32 count = 0;
    for (s32 i = first; i <= last; i++) {
        char name[64];
        snprintf(name, sizeof(name), format, i);
        count += pouch::g_Switch->getGswf(name);
    }
    *total = last - first + 1;
    return count;
}

/** How many items of these kinds the player has had, of those the Journal lists. */
s32 CountItems(s32 firstKind, s32 lastKind, s32* total) {
    s32 count = 0;
    *total = 0;
    for (const auto* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        // The Gold Medal is the reward for having all the others.
        if (item->kind < firstKind || item->kind > lastKind || item->kindOrder < 0 || strcmp(item->id, "ITEM_BADGE_SUPER_EMBLEM_GOLD") == 0) {
            continue;
        }
        (*total)++;
        count += wld::fld::item::IsCollected(as::string(item->id));
    }
    return count;
}
s32 CountBadges(s32* total) { return CountItems(wld::fld::item::ITEM_KIND_BADGE_JUMP, wld::fld::item::ITEM_KIND_BADGE_OTHER, total); }
s32 CountRecipes(s32* total) { return CountItems(wld::fld::item::ITEM_KIND_USE_COOK, wld::fld::item::ITEM_KIND_USE_COOK, total); }

s32 CountTattles(s32* total) {
    const wld::res::ResElf* data = wld::btl::data::g_EnemyDataRes.getAs<wld::res::ResElf>();
    *total = 0;
    if (data == nullptr) {
        return 0;
    }
    const auto* enemies = static_cast<const ui::hud::MonosiriData*>(data->getSymbol("wld::btl::data::s_Data"));
    const s32 number = *static_cast<const s32*>(data->getSymbol("wld::btl::data::s_DataNum"));
    s32 count = 0;
    for (s32 i = 0; i < number; i++) {
        if (enemies[i].logText != nullptr) {
            (*total)++;
            count += pouch::g_Switch->getGswf(("GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_" + std::string(enemies[i].kind)).c_str());
        }
    }
    return count;
}

/** How far the file is with the achievement; `goal` becomes the number that earns it. */

}  // namespace

void Count(const std::string& counter, s32 number) { portAchievementCounterAdd(counter.c_str(), number); }

Totals GetTotals() {
    Totals totals;
    totals.troubles.count = CountFlags("GSWF_IRI_COMP_%02d", 1, 30, &totals.troubles.all);
    totals.badges.count = CountBadges(&totals.badges.all);
    totals.recipes.count = CountRecipes(&totals.recipes.all);
    totals.tattles.count = CountTattles(&totals.tattles.all);
    totals.starPieces.count = CountFlags("GSWF_STARPIECE_%02d", 0, 99, &totals.starPieces.all);
    totals.shines.count = CountFlags("GSWF_SHINE_%02d", 0, 41, &totals.shines.all);
    return totals;
}

}  // namespace achievements
}  // namespace pce
