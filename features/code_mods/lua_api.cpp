// The functions a mod in Lua can call, beside those that listen to events (lua_host.cpp). The names are Paper Cut's. Items,
// flags and kinds of enemies are names here, where the GameCube version has numbers.
#include <string.h>

#include <algorithm>
#include <iterator>

#include "../../libs/lua/src/lauxlib.h"
#include "../../libs/lua/src/lua.h"
#include "battle_kit/battle_kit.h"
#include "game.h"
#include "lua_host.h"
#include "lua_party.h"
#include "mod_list.h"
#include "mods/patches.h"
#include "online/online.h"

namespace pce {
namespace code_mods {
namespace lua {
namespace {

const int API_VERSION = 1;

int GetInteger(lua_State* L, int index) {
    return static_cast<int>(std::min<lua_Integer>(std::max<lua_Integer>(luaL_checkinteger(L, index), -1000000000), 1000000000));
}

int PushInteger(lua_State* L, int value) {
    lua_pushinteger(L, value);
    return 1;
}

int PushSwitch(lua_State* L, bool value) {
    lua_pushboolean(L, value);
    return 1;
}

int PushName(lua_State* L, const std::string& name) {
    lua_pushlstring(L, name.data(), name.size());
    return 1;
}

void SetField(lua_State* L, const char* key, int value) {
    lua_pushinteger(L, value);
    lua_setfield(L, -2, key);
}

void SetField(lua_State* L, const char* key, const std::string& value) {
    PushName(L, value);
    lua_setfield(L, -2, key);
}

/** Puts this version's name for one of the GameCube version's on the stack, or false. */
bool PushOwnName(lua_State* L, const char* name) {
    const std::string own = mods::FromGameCubeName(name);
    if (!own.empty()) {
        lua_pushlstring(L, own.data(), own.size());
    }
    return !own.empty();
}

/** A name, also one that only the GameCube version has; a mod for that may give a number, and is told why that can't work. */
const char* GetName(lua_State* L, int index, const char* example) {
    if (lua_type(L, index) != LUA_TSTRING) {
        luaL_error(L, "a name is needed here, such as \"%s\": this version has no numbers for it", example);
    }
    return lua_tostring(L, PushOwnName(L, lua_tostring(L, index)) ? -1 : index);  // (stays on the stack while it is used)
}
const char* GetItem(lua_State* L) { return GetName(L, 1, "ITEM_USE_KINOKO"); }

// ---------------------------------------------------------------------------------------------------------------------
// player
// ---------------------------------------------------------------------------------------------------------------------

int GetPlayerStats(lua_State* L) {
    static const char* const NAMES[game::STAT_COUNT] = {"coins", "hp", "max_hp", "fp", "max_fp", "star_pieces", "shine_sprites",
                                                        "level", "star_points", "sp", "max_sp", "bp", "max_bp"};
    lua_newtable(L);
    for (int i = 0; i < game::STAT_COUNT; i++) {
        SetField(L, NAMES[i], game::GetStat(i));
    }
    SetField(L, "rank", game::GetRank());
    SetField(L, "jump_level", game::GetBootsLevel());
    SetField(L, "hammer_level", game::GetHammerLevel());
    return 1;
}

template <game::Stat STAT>
int SetPlayerStat(lua_State* L) {
    return PushSwitch(L, game::SetStat(STAT, GetInteger(L, 1)));
}

int AddCoins(lua_State* L) {
    const int coins = GetInteger(L, 1);
    return PushSwitch(L, game::IsReady() && game::SetStat(game::STAT_COINS, game::GetStat(game::STAT_COINS) + coins));
}

int GetPartner(lua_State* L) { return PushInteger(L, game::GetPartner()); }

int GetPlace(lua_State* L) {
    f32 place[3] = {};
    game::GetPosition(place);
    for (const f32 value : place) {
        lua_pushnumber(L, value);
    }
    return 3;
}

int SetPlace(lua_State* L) {
    const f32 place[3] = {static_cast<f32>(luaL_checknumber(L, 1)), static_cast<f32>(luaL_checknumber(L, 2)), static_cast<f32>(luaL_checknumber(L, 3))};
    return PushSwitch(L, game::SetPosition(place));
}

int GetPartnerStats(lua_State* L) {
    const int id = lua_isnoneornil(L, 1) ? game::GetPartner() : GetInteger(L, 1);
    game::Partner partner;
    if (!game::GetPartnerStats(id, &partner)) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    SetField(L, "id", id);
    PushSwitch(L, partner.hasJoined);
    lua_setfield(L, -2, "joined");
    SetField(L, "hp", partner.hp);
    SetField(L, "max_hp", partner.maxHp);
    SetField(L, "level", partner.level);
    return 1;
}

int SetPartnerHp(lua_State* L) { return PushSwitch(L, game::SetPartnerHp(GetInteger(L, 1), GetInteger(L, 2))); }

const luaL_Reg PLAYER[] = {
    {"stats", GetPlayerStats},
    {"set_hp", SetPlayerStat<game::STAT_HP>},
    {"set_fp", SetPlayerStat<game::STAT_FP>},
    {"set_max_hp", SetPlayerStat<game::STAT_MAX_HP>},
    {"set_max_fp", SetPlayerStat<game::STAT_MAX_FP>},
    {"set_coins", SetPlayerStat<game::STAT_COINS>},
    {"set_star_pieces", SetPlayerStat<game::STAT_STAR_PIECES>},
    {"set_shine_sprites", SetPlayerStat<game::STAT_SHINE_SPRITES>},
    {"add_coins", AddCoins},
    {"partner", GetPartner},
    {"pos", GetPlace},
    {"set_pos", SetPlace},
    {"partner_stats", GetPartnerStats},
    {"set_partner_hp", SetPartnerHp},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------------------------------------------------
// items, flags, map
// ---------------------------------------------------------------------------------------------------------------------

template <game::Bag BAG>
int GetItems(lua_State* L) {
    lua_newtable(L);
    lua_Integer count = 0;
    for (const std::string& name : game::GetItems(BAG)) {
        PushName(L, name);
        lua_rawseti(L, -2, ++count);
    }
    return 1;
}

const luaL_Reg ITEMS[] = {
    {"count", [](lua_State* L) { return PushInteger(L, game::CountItem(GetItem(L))); }},
    {"give", [](lua_State* L) { return PushSwitch(L, game::GiveItem(GetItem(L))); }},
    {"take", [](lua_State* L) { return PushSwitch(L, game::TakeItem(GetItem(L))); }},
    {"exists", [](lua_State* L) { return PushSwitch(L, game::FindItem(GetItem(L)) >= 0); }},
    {"held", GetItems<game::BAG_HELD>},
    {"stored", GetItems<game::BAG_STORED>},
    {"key_items", GetItems<game::BAG_KEY_ITEMS>},
    {"badges", GetItems<game::BAG_BADGES>},
    {"equipped", GetItems<game::BAG_EQUIPPED>},
    {nullptr, nullptr},
};

const char* GetFlagName(lua_State* L) { return GetName(L, 1, "GSWF_HOM_TRAIN_RETURN"); }

int GetStory(lua_State* L) {
    PushName(L, game::GetStoryName());
    lua_pushinteger(L, game::GetStory());
    return 2;
}

int SetStory(lua_State* L) {
    return PushSwitch(L, lua_type(L, 1) == LUA_TSTRING ? game::SetStory(lua_tostring(L, 1)) : game::SetStory(GetInteger(L, 1)));
}

const luaL_Reg FLAGS[] = {
    {"gsw", [](lua_State* L) { return PushInteger(L, game::GetWord(GetFlagName(L))); }},
    {"set_gsw", [](lua_State* L) { return PushSwitch(L, game::SetWord(GetFlagName(L), GetInteger(L, 2))); }},
    {"gswf", [](lua_State* L) { return PushSwitch(L, game::GetFlag(GetFlagName(L))); }},
    {"set_gswf", [](lua_State* L) { return PushSwitch(L, game::SetFlag(GetFlagName(L), lua_isnoneornil(L, 2) || lua_toboolean(L, 2))); }},
    {"story", GetStory},
    {"set_story", SetStory},
    {nullptr, nullptr},
};

const luaL_Reg MAP[] = {
    {"name", [](lua_State* L) { return PushName(L, game::GetMap()); }},
    {"area", [](lua_State* L) { return PushName(L, game::GetArea()); }},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------------------------------------------------
// battle
// ---------------------------------------------------------------------------------------------------------------------

int GetUnits(lua_State* L) {
    lua_newtable(L);
    lua_Integer count = 0;
    for (const int id : game::GetUnits()) {
        lua_pushinteger(L, id);
        lua_rawseti(L, -2, ++count);
    }
    return 1;
}

int GetUnit(lua_State* L) {
    const int id = GetInteger(L, 1);
    game::Unit unit;
    if (!game::GetUnit(id, &unit)) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    SetField(L, "id", id);
    SetField(L, "kind", unit.kind);
    SetField(L, "name", unit.kind);
    SetField(L, "tag", kit::GetKindLabel(unit.kind));  // the game's text for it
    SetField(L, "display_name", game::ToUtf8(unit.shown));
    SetField(L, "alliance", unit.side);
    SetField(L, "level", unit.level);
    SetField(L, "hp", unit.hp);
    SetField(L, "max_hp", unit.maxHp);
    SetField(L, "fp", unit.fp);
    SetField(L, "max_fp", unit.maxFp);
    const char* const names[3] = {"x", "y", "z"};
    for (int i = 0; i < 3; i++) {
        lua_pushnumber(L, unit.place[i]);
        lua_setfield(L, -2, names[i]);
    }
    return 1;
}

const luaL_Reg BATTLE[] = {
    {"active", [](lua_State* L) { return PushSwitch(L, game::IsInBattle()); }},
    {"turn", [](lua_State* L) { return PushInteger(L, game::GetTurn()); }},
    {"units", GetUnits},
    {"unit", GetUnit},
    {"kind_name", [](lua_State* L) {
        // A kind is its name here, so this only says whether there is one.
        const char* const kind = luaL_checkstring(L, 1);
        lua_pushstring(L, !kit::GetKindLabel(kind).empty() ? kind : nullptr);
        return 1;
    }},
    {"mario", [](lua_State* L) { return PushInteger(L, game::GetMario()); }},
    {"partner", [](lua_State* L) { return PushInteger(L, game::GetPartnerUnit()); }},
    {"set_hp", [](lua_State* L) { return PushSwitch(L, game::SetUnitHp(GetInteger(L, 1), GetInteger(L, 2))); }},
    {"set_max_hp", [](lua_State* L) { return PushSwitch(L, game::SetUnitMaxHp(GetInteger(L, 1), GetInteger(L, 2))); }},
    {"set_fp", [](lua_State* L) { return PushSwitch(L, game::SetUnitFp(GetInteger(L, 1), GetInteger(L, 2))); }},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------------------------------------------------
// hud, rules, ttyd
// ---------------------------------------------------------------------------------------------------------------------

unsigned GetColor(lua_State* L, int index, unsigned standard) {
    return lua_isnoneornil(L, index) ? standard : static_cast<unsigned>(luaL_checkinteger(L, index) & 0xffffffff);
}

int DrawText(lua_State* L) {
    Drawing drawing = {};
    drawing.isText = true;
    drawing.x = static_cast<float>(luaL_checknumber(L, 1));
    drawing.y = static_cast<float>(luaL_checknumber(L, 2));
    drawing.size = static_cast<float>(std::min(std::max(luaL_optnumber(L, 4, 18), 1.0), 200.0));
    drawing.color = GetColor(L, 5, 0xffffffff);
    drawing.hasShadow = lua_isnoneornil(L, 6) || lua_toboolean(L, 6);
    size_t length;
    const char* text = PushText(L, 3, &length);
    if (length > 512) {
        for (length = 512; length > 0 && (text[length] & 0xc0) == 0x80; length--) {
            // not in the middle of a letter
        }
    }
    drawing.text.assign(text, length);
    Draw(drawing);
    return 0;
}

int DrawBox(lua_State* L) {
    Drawing drawing = {};
    drawing.x = static_cast<float>(luaL_checknumber(L, 1));
    drawing.y = static_cast<float>(luaL_checknumber(L, 2));
    drawing.width = static_cast<float>(luaL_checknumber(L, 3));
    drawing.height = static_cast<float>(luaL_checknumber(L, 4));
    drawing.color = GetColor(L, 5, 0x000000a0);
    Draw(drawing);
    return 0;
}

const luaL_Reg HUD[] = {{"text", DrawText}, {"rect", DrawBox}, {nullptr, nullptr}};

bool IsRule(const std::string& key) {
    static const char* const RULES[] = {"challenge_ohko", "challenge_guard", "challenge_commands", "challenge_no_battle_items", "pm64_enemies", "pm64_only"};
    return std::any_of(std::begin(RULES), std::end(RULES), [&key](const char* rule) { return key == rule; });
}

int ChangeRule(lua_State* L) {
    const std::string key = luaL_checkstring(L, 1);
    const bool isSet = !lua_isnoneornil(L, 2);
    const int value = !isSet ? 0 : lua_isboolean(L, 2) ? lua_toboolean(L, 2) : GetInteger(L, 2);
    if (!IsRule(key)) {
        Print("[" + GetMod(L).id + "] this version has no rule " + key, false);
    }
    SetRule(L, key, isSet, value);
    return 0;
}

int ReadRule(lua_State* L) {
    int value;
    if (!FindRule(luaL_checkstring(L, 1), &value)) {
        lua_pushnil(L);
        return 1;
    }
    return PushInteger(L, value);
}

const luaL_Reg RULES[] = {{"set", ChangeRule}, {"get", ReadRule}, {nullptr, nullptr}};

/** The partners' numbers are the same in both versions, and their names those of the GameCube version's source. */
int GetConstant(lua_State* L) {
    static const char* const PARTNERS[] = {"PARTNER_NONE", "PARTNER_GOOMBELLA", "PARTNER_KOOPS", "PARTNER_BOBBERY", "PARTNER_YOSHI",
                                           "PARTNER_FLURRIE", "PARTNER_VIVIAN", "PARTNER_MS_MOWZ"};
    const std::string name = luaL_checkstring(L, 1);
    for (int i = 0; i < 8; i++) {
        if (name == PARTNERS[i]) {
            return PushInteger(L, i);
        }
    }
    if (PushOwnName(L, name.c_str())) {
        return 1;
    }
    if (game::FindItem(name.c_str()) >= 0 || name.compare(0, 4, "GSW_") == 0 || name.compare(0, 5, "GSWF_") == 0) {
        return PushName(L, name);
    }
    lua_pushnil(L);
    return 1;
}

int SetMessage(lua_State* L) {
    if (!game::SetMessage(luaL_checkstring(L, 1), luaL_optstring(L, 2, nullptr))) {
        return luaL_error(L, "ttyd.message: no label, a text over 4000 letters, or too many texts");
    }
    return 0;
}

const luaL_Reg TTYD[] = {
    {"option", [](lua_State* L) {
        return PushInteger(L, GetModOption(GetMod(L).id, luaL_checkstring(L, 1), lua_isnoneornil(L, 2) ? 0 : GetInteger(L, 2)));
    }},
    {"const", GetConstant},
    {"message", SetMessage},
    {"frame", [](lua_State* L) { return PushInteger(L, static_cast<int>(GetFrame())); }},
    {"online", [](lua_State* L) { return PushSwitch(L, online::GetRoom().isInRoom()); }},
    {"can_change", [](lua_State* L) { return PushSwitch(L, true); }},
    {"dev_mode", [](lua_State* L) { return PushSwitch(L, IsDeveloping()); }},
    {nullptr, nullptr},
};

/** Paper Cut's tables that have nothing behind them here say so, instead of "attempt to index a nil value". */
int TellMissing(lua_State* L) {
    return luaL_error(L, "%s.%s isn't in this version of the game", lua_tostring(L, lua_upvalueindex(1)), luaL_tolstring(L, 2, nullptr));
}

void SetLibrary(lua_State* L, const char* name, const luaL_Reg* functions) {
    lua_newtable(L);
    luaL_setfuncs(L, functions, 0);
    lua_setglobal(L, name);
}

}  // namespace

void OpenApi(lua_State* L) {
    luaL_setfuncs(L, TTYD, 0);
    SetField(L, "game", "SWITCH");
    SetField(L, "mod_id", GetMod(L).id);
    SetField(L, "api", API_VERSION);
    SetField(L, "frame_rate", 30);
    SetLibrary(L, "player", PLAYER);
    SetLibrary(L, "items", ITEMS);
    SetLibrary(L, "flags", FLAGS);
    SetLibrary(L, "map", MAP);
    SetLibrary(L, "battle", BATTLE);
    SetLibrary(L, "hud", HUD);
    SetLibrary(L, "rules", RULES);
    lua_getglobal(L, "battle");
    SetField(L, "MARIO_SIDE", 0);
    SetField(L, "ENEMY_SIDE", 1);
    SetField(L, "GUARD_NONE", 0);
    SetField(L, "GUARD", 1);
    SetField(L, "SUPERGUARD", 2);
    lua_pop(L, 1);
    lua_getglobal(L, "hud");
    SetField(L, "width", 640);
    SetField(L, "height", 480);
    lua_pop(L, 1);
    OpenTables(L);
    lua_party::Open(L);
}

}  // namespace lua
}  // namespace code_mods
}  // namespace pce
