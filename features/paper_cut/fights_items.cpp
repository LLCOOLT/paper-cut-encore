// What Paper Cut's own badges and dishes (extern/paper_cut/include/port/battlex.h, battlex_items.h, luigi_challenge.h) ask
// of the game: its item table and what isn't in this game.
#include <string.h>

#include <map>
#include <string>

#include "fights_rules.h"
#include "framework/kit.h"
#include "new_items/items.h"
#include "pages/pages.h"
#include "port/badge_builder.h"
#include "port/battlex_items.h"
#include "port/luigi_challenge.h"
#include "port/pause_forms.h"
#include "wld/fld/data/item_data.h"
#include "world_numbers.h"

namespace {

using wld::fld::item::ItemData;

/**
 * What each badge costs by the game's own table. Luigi's challenge holds the costs in the table itself at 1, but only once a
 * file is played, so they are copied when the table has just been loaded.
 */
std::map<std::string, int>& GetCosts() {
    static std::map<std::string, int> s_Costs;
    return s_Costs;
}

pce::features::EachFrame s_Frame([] {
    static const ItemData* s_Table = nullptr;
    const ItemData* const table = wld::fld::data::GetItemTable();
    if (table != s_Table) {
        s_Table = table;
        for (const ItemData* item = table; item != nullptr && item->id != nullptr; item++) {
            GetCosts().insert({item->id, item->needBp});
        }
    }
});

int HasNoMain(struct WindowWork*) { return -1; }  // back at once

}  // namespace

extern "C" {

// Missing: Paper Cut's own badges and dishes as items of this game, so its item table gets no entries for them.
void portItemsInit(void) {}

int portBadgeGrantsOther(int id, const short** grants) {
    // The badge maker's: what each slot is set to.
    if (id >= PORT_BADGE_CUSTOM_MIN && id < PORT_BADGE_CUSTOM_MIN + PORT_BADGE_CUSTOM_COUNT) {
        static short s_Grants[PORT_BADGE_CUSTOM_COUNT][PORT_BADGE_GRANTS];
        short* const made = s_Grants[id - PORT_BADGE_CUSTOM_MIN];
        int icon = 0, count = 0;
        portBadgeMakerGet(id - PORT_BADGE_CUSTOM_MIN, made, &icon);
        while (count < PORT_BADGE_GRANTS && made[count] != 0) {
            count++;
        }
        *grants = made;
        return count;
    }
    // Missing: Paper Mario 64's badges and the badge builder's in this game, so they grant nothing.
    *grants = nullptr;
    return 0;
}

enum { PORT_BADGE_STAR_FINDER = 0x16D };  // (the number that Paper Cut has for it)
const char* portItemNameOther(int id) { return id == PORT_BADGE_STAR_FINDER ? "Star Finder" : ""; }
const char* portItemDescriptionOther(int id) {
    return id == PORT_BADGE_STAR_FINDER ? "Chimes near Star Pieces and Shine Sprites not yet found." : "";
}

int portBadgeRealCost(int id) {
    const char* const item = id > 0 ? pce::paper_cut::FindItem(id) : nullptr;
    const auto cost = item != nullptr ? GetCosts().find(item) : GetCosts().end();
    return cost != GetCosts().end() ? cost->second : 0;
}

// (luigi_challenge/luigi_challenge.cpp holds every badge of more than 1 BP at 1 while its rule is on)
int portLuigiChallengeCost(int cost) { return cost > 1 && pce::fights::GetChallenge("challenge_luigi") != 0 ? 1 : cost; }

// The badge builder's page is the game's own list window here, which can only stand over the field: it opens there once the menu
// is closed.
extern const PortPausePage gPortBadgeBuilder;
const PortPausePage gPortBadgeBuilder = {[](int) { pce::pages::Request(pce::new_items::OpenFolding); }, HasNoMain, nullptr, nullptr};

}  // extern "C"
