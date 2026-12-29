// Reads off the game after each of its frames what has happened, and tells the mods.
#include "events.h"

#include <algorithm>
#include <map>
#include <set>

#include "encore/code_mods.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "game.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "lua_host.h"
#include "lua_party.h"
#include "mod_list.h"
#include "mods/mods.h"
#include "native.h"
#include "paper_cut/settings_tab.h"
#include "port/view.h"
#include "sys/system.h"
#include "wld/btl/ac.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

extern "C" int portSettingsIsOpen(void);  // (port/platform.h, which is for C only)

namespace pce {
namespace code_mods {
namespace {

using wld::btl::unit::BTLUNIT;

typedef std::map<std::string, int> Counts;

/** What the last frame was like. */
struct Seen {
    std::string map, area;
    bool isInBattle = false;
    int turn = 0;
    std::set<int> units;
    bool hasItems = false;
    Counts items, badges;  // how many of each Mario has; which badges he wears
} s_Seen;

bool s_HasNative = false;

Counts Count(std::initializer_list<game::Bag> bags) {
    Counts counts;
    for (const game::Bag bag : bags) {
        for (const std::string& name : game::GetItems(bag)) {
            counts[name]++;
        }
    }
    return counts;
}

/** Tells of each name that is in `more` more often than in `less`. */
void TellMore(const Counts& more, const Counts& less, const std::function<void(const std::string&)>& tell) {
    for (const auto& entry : more) {
        const auto found = less.find(entry.first);
        for (int i = found != less.end() ? found->second : 0; i < entry.second; i++) {
            tell(entry.first);
        }
    }
}

void ReadMap() {
    const std::string map = game::GetMap(), area = game::GetArea();
    if (map == s_Seen.map) {
        return;
    }
    if (!s_Seen.map.empty()) {
        Tell("map_unload", {s_Seen.map});
    }
    if (area != s_Seen.area) {
        if (!s_Seen.area.empty()) {
            Tell("area_leave", {s_Seen.area});
        }
        s_Seen.area = area;
        if (!area.empty()) {
            Tell("area_enter", {area});
        }
    }
    s_Seen.map = map;
    if (!map.empty()) {
        Tell("map_load", {map});
    }
}

void ReadBattle() {
    const bool isInBattle = game::IsInBattle();
    if (isInBattle && !s_Seen.isInBattle) {
        s_Seen.turn = 0;
        s_Seen.units.clear();
        Tell("battle_start");
    }
    if (isInBattle) {
        std::set<int> units;
        for (const int id : game::GetUnits()) {
            units.insert(id);
            game::Unit unit;
            // A number is given again only in a later frame than the one its unit went in, or so it is assumed.
            if (s_Seen.units.count(id) == 0 && IsHeard("unit_spawn") && game::GetUnit(id, &unit)) {
                Tell("unit_spawn", {id, unit.kind, unit.side});
            }
        }
        s_Seen.units.swap(units);
        const int turn = game::GetTurn();
        if (turn != s_Seen.turn) {
            s_Seen.turn = turn;
            Tell("turn_start", {turn});
        }
    } else if (s_Seen.isInBattle) {
        Tell("battle_end");
    }
    s_Seen.isInBattle = isInBattle;
}

void ReadItems() {
    // Without a game the next one's things are not new.
    if (!game::IsReady() || !(IsHeard("item_get") || IsHeard("item_lose") || IsHeard("badge_equip"))) {
        s_Seen.hasItems = false;
        return;
    }
    // From the bag into the storage is neither got nor lost.
    const Counts items = Count({game::BAG_HELD, game::BAG_STORED, game::BAG_KEY_ITEMS, game::BAG_BADGES});
    const Counts badges = Count({game::BAG_EQUIPPED});
    const Counts itemsBefore = s_Seen.items, badgesBefore = s_Seen.badges;
    const bool isKnown = s_Seen.hasItems;
    // Before the mods are told: what they give themselves is seen in the next frame.
    s_Seen.items = items;
    s_Seen.badges = badges;
    s_Seen.hasItems = true;
    if (isKnown) {
        TellMore(items, itemsBefore, [](const std::string& name) { Tell("item_get", {name}); });
        TellMore(itemsBefore, items, [](const std::string& name) { Tell("item_lose", {name}); });
        TellMore(badges, badgesBefore, [](const std::string& name) { Tell("badge_equip", {name, true}); });
        TellMore(badgesBefore, badges, [](const std::string& name) { Tell("badge_equip", {name, false}); });
    }
}

/** After each frame of the game: the end of this one for the mods, and the beginning of the next. */
void Update() {
    // The mods start with the first game that is played: before it, the game's own lists and texts are not there.
    static bool s_HasBegun = false;
    s_HasBegun = s_HasBegun || game::IsReady();
    if (!s_HasBegun) {
        return;
    }
    const bool hasLua = pce_GetOption("code_mods.lua") != 0;
    if (hasLua != lua::IsOn()) {
        hasLua ? lua::Start() : lua::Stop();
    }
    if (!s_HasNative && pce_GetOption("code_mods.native") != 0) {
        s_HasNative = true;
        native::Start();
    }
    // The game has 30 frames a second here and native mods are promised 60: each is told to them as two, one after the
    // other. Lua mods are told the rate (ttyd.frame_rate).
    Tell("frame_end");
    native::Tell("frame", {});
    native::Tell("frame_end", {});
    ReadMap();
    ReadBattle();
    ReadItems();
    lua::BeginFrame(hasLua && pce_GetOption("code_mods.dev") != 0);
    Tell("frame");
    lua_party::Update();
    lua::DrawFrame();
}

features::EachFrame s_EachFrame(Update);
[[maybe_unused]] const bool s_IsHeard = (mods::OnRefresh(lua::Refresh), true);
hud::Painter s_Painter([](hud::Canvas& canvas) {
    // Not over the settings page or the game's menu, and not on a photo without the HUD.
    if (portSettingsIsOpen() != 0 || pce_IsPaperCutSettingsUp() || game_ui::IsSheetOpen() || game_ui::IsListOpen() || portPhotoHideHud() != 0 || (sys::g_SystemFlags & sys::SYSTEM_FLAG_MENU) != 0) {
        return;
    }
    lua::Paint(canvas);
    native::Paint(canvas);
});

int GetId(const BTLUNIT* unit) { return unit != nullptr ? unit->m_Id : -1; }
bool IsOurs(const BTLUNIT* unit) { return unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER; }

}  // namespace

void Tell(const char* event, Values values) {
    lua::Tell(event, values);
    native::Tell(event, values);
}

int Change(const char* event, int number, Values values) { return native::Change(event, lua::Change(event, number, values), values); }

bool IsHeard(const char* event) { return s_HasNative || lua::IsHeard(event); }

}  // namespace code_mods
}  // namespace pce

using namespace pce::code_mods;

namespace {
const int DAMAGE_LIMIT = 9999;  // the game reckons on with the number before it cuts it to its own highest damage
int LimitDamage(int damage) { return std::min(std::max(damage, 0), DAMAGE_LIMIT); }
}  // namespace

s32 pce_ModDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage, u32* result) {
    if (damage < 0 || (*result & wld::btl::BTL_CODE_FLAG_ABSORB) != 0) {
        return damage;  // it heals
    }
    s32 changed = damage;
    if (IsHeard("damage")) {
        const int wanted = Change("damage", damage, {GetId(attacker), GetId(target)});
        changed = wanted != damage ? LimitDamage(wanted) : damage;
    }
    if (changed > 0 && IsOurs(target) && lua::GetRule("challenge_ohko") != 0) {
        changed = std::max(changed, target->m_Hp);
    }
    // The code of the hit says whether it did anything, and has to go with the new number.
    if (changed != damage) {
        const u32 code = *result & 0xff;
        if (changed <= 0) {  // whatever the element was: the game does the same with a hit that does nothing
            *result = (*result & ~0xffu) | wld::btl::BTL_CODE_DMG_NOTHING;
        } else if (changed > 0 && code == wld::btl::BTL_CODE_DMG_NOTHING) {
            *result = (*result & ~0xffu) | wld::btl::BTL_CODE_DMG_NORMAL;
        }
    }
    return changed;
}

s32 pce_ModFpDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage, u32* result) {
    if (!lua::IsHeard("fp_damage") || (*result & wld::btl::BTL_CODE_FLAG_ABSORB) != 0) {
        return damage;
    }
    const int wanted = Change("fp_damage", damage, {GetId(attacker), GetId(target)});
    if (wanted == damage) {
        return damage;
    }
    if (wanted > 0 && (*result & 0xff) == wld::btl::BTL_CODE_DMG_NOTHING) {
        *result = (*result & ~0xffu) | wld::btl::BTL_CODE_DMG_NORMAL;
    }
    return LimitDamage(wanted);
}

s32 pce_ModGuard(const BTLUNIT* unit, s32 result, bool canCounter) {
    using namespace wld::btl::ac;
    if (!lua::IsOn() || !IsOurs(unit)) {
        return result;
    }
    const int kind = result == DFACRESULT_SUCCESS ? 1 : result == DFACRESULT_COUNTER ? 2 : 0;
    int changed = lua::IsHeard("guard_result") ? Change("guard_result", kind) : kind;
    const int rule = lua::GetRule("challenge_guard");  // 1: no plain guard, 2: none at all
    if ((rule == 1 && changed == 1) || rule == 2) {
        changed = 0;
    }
    if (changed == 2 && !canCounter) {
        changed = 1;
    }
    if (changed == 1 || changed == 2) {
        Tell("guard", {GetId(unit), changed == 2});
    }
    return changed == kind || changed < 0 || changed > 2 ? result
           : changed == 1 ? DFACRESULT_SUCCESS : changed == 2 ? DFACRESULT_COUNTER : DFACRESULT_FAILED_LATE;
}

s32 pce_ModCommandLevel(s32 level) {
    return lua::IsHeard("command_level") ? std::min(std::max(Change("command_level", level), 0), 6) : level;
}
