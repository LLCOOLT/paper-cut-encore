// The Lua tables that reach into Paper Cut's own parts: the map editor's things ("map"), costumes and partners' looks ("looks")
// and Paper Mario 64's enemies ("pm64"); and the names of the GameCube version, for mods that were written for it.
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <string>
#include <vector>

#include "../../libs/lua/src/lauxlib.h"
#include "../../libs/lua/src/lua.h"
#include "framework/kit.h"
#include "game.h"
#include "lua_host.h"
#include "mod_list.h"
#include "mods/patches.h"
#include "port/costume.h"
#include "port/lua_mods.h"
#include "port/map_edits.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_mod_foes.h"
#include "port/replay.h"
#include "port/statesync.h"

namespace pce {
namespace enemy_maker {
const char* GetKindTag(int number);  // features/paper_cut/fights_numbers.h
}
namespace fights {
int GetKindNumber(const std::string& tag);
}

namespace code_mods {
namespace lua {
namespace {

// ---------------------------------------------------------------------------------------------------------------------
// map
// ---------------------------------------------------------------------------------------------------------------------

const int DEPTH_MAX = 6;            // of tables in a thing
const size_t THING_MAX = 16 * 1024;  // letters of one

void AddText(const char* text, size_t length, std::string* out) {
    *out += '"';
    for (size_t i = 0; i < length; i++) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '"' || c == '\\') {
            *out += '\\';
            *out += static_cast<char>(c);
        } else if (c < 32) {
            char code[8];
            snprintf(code, sizeof(code), "\\u%04x", c);
            *out += code;
        } else {
            *out += static_cast<char>(c);
        }
    }
    *out += '"';
}

/** The value at `index` as the JSON of a map's file. False: it has something that can't stand there. */
bool ToJson(lua_State* L, int index, int depth, std::string* out) {
    index = lua_absindex(L, index);
    if (depth > DEPTH_MAX || out->size() > THING_MAX || lua_checkstack(L, 4) == 0) {
        return false;
    }
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN: *out += lua_toboolean(L, index) ? "true" : "false"; return true;
    case LUA_TNUMBER: {
        lua_pushvalue(L, index);  // (a number that is made a text where it stands would confuse lua_next)
        *out += lua_tostring(L, -1);
        lua_pop(L, 1);
        return true;
    }
    case LUA_TSTRING: {
        size_t length;
        const char* const text = lua_tolstring(L, index, &length);
        AddText(text, length, out);
        return true;
    }
    case LUA_TTABLE: break;
    default: return false;
    }
    const lua_Unsigned count = lua_rawlen(L, index);
    if (count > 0) {
        *out += '[';
        for (lua_Unsigned i = 1; i <= count; i++) {
            *out += i > 1 ? "," : "";
            lua_rawgeti(L, index, static_cast<lua_Integer>(i));
            const bool isGood = ToJson(L, -1, depth + 1, out);
            lua_pop(L, 1);
            if (!isGood) {
                return false;
            }
        }
        *out += ']';
        return true;
    }
    *out += '{';
    bool isFirst = true;
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) {
            lua_pop(L, 2);
            return false;
        }
        size_t length;
        const char* const key = lua_tolstring(L, -2, &length);
        *out += isFirst ? "" : ",";
        AddText(key, length, out);
        *out += ':';
        if (!ToJson(L, -1, depth + 1, out)) {
            lua_pop(L, 2);
            return false;
        }
        isFirst = false;
        lua_pop(L, 1);
    }
    *out += '}';
    return true;
}

/** Reads the thing on the stack and places it; what is wrong with it goes to `why`. No Lua error is raised in here. */
bool Place(lua_State* L, std::string* why) {
    const std::string room = game::GetMap();
    std::string text = "{\"room\":\"" + room + "\",\"things\":[";
    if (!ToJson(L, 1, 0, &text)) {
        *why = "a thing has names with texts, numbers and lists";
        return false;
    }
    text += "]}";
    std::string named;
    std::vector<PortMapThing> things;
    std::vector<std::string> errors;
    portMapEditsParse(text, "map.place", named, things, errors);
    if (!errors.empty() || things.size() != 1) {
        *why = errors.empty() ? "that is no thing" : errors[0];
        return false;
    }
    return !room.empty() && portMapEditsPlaceNow(&things[0]) != 0;
}

int PlaceThing(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    bool isPlaced;
    {
        std::string why;
        isPlaced = Place(L, &why);
        lua_pushlstring(L, why.data(), why.size());
    }
    if (lua_rawlen(L, -1) != 0) {
        return luaL_error(L, "%s", lua_tostring(L, -1));
    }
    lua_pushboolean(L, isPlaced);
    return 1;
}

const luaL_Reg MAP[] = {
    {"place", PlaceThing},
    {"remove", [](lua_State* L) { lua_pushboolean(L, portMapEditsRemoveNow(luaL_checkstring(L, 1))); return 1; }},
    {"edits", [](lua_State* L) { lua_pushinteger(L, portMapEditsCount(nullptr, lua_isnoneornil(L, 1) ? game::GetMap().c_str() : luaL_checkstring(L, 1))); return 1; }},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------------------------------------------------
// looks
// ---------------------------------------------------------------------------------------------------------------------

// What is drawn asks from any thread.
std::atomic<int> s_Skins[8] = {{-2}, {-2}, {-2}, {-2}, {-2}, {-2}, {-2}, {-2}};
std::atomic<int> s_Costume{-1};

int GetPartnerArgument(lua_State* L) {
    const lua_Integer partner = luaL_checkinteger(L, 1);
    luaL_argcheck(L, partner >= 1 && partner <= 7, 1, "a partner: 1 (Goombella) to 7 (Ms. Mowz)");
    return static_cast<int>(partner);
}

int PushNames(lua_State* L, int count, const char* (*getName)(int)) {
    lua_createtable(L, count, 0);
    for (int i = 0; i < count; i++) {
        lua_pushstring(L, getName(i));
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

int PushNameOrNil(lua_State* L, const char* name) {
    lua_pushstring(L, name);  // (nil for null)
    return 1;
}

int Find(const char* name, int count, const char* (*getName)(int)) {
    for (int i = 0; i < count; i++) {
        if (strcmp(getName(i), name) == 0) {
            return i;
        }
    }
    return -1;
}

int CountSkins() { return portReplayActive() ? 0 : portSkinCount(); }

/**
 * What a mod wants worn: nil takes the choice back, false is nothing over their own look, a name is one of the list. It is kept
 * with the mod's rules under a key of its own, so that it ends with the mod. False: there is none of that name.
 */
bool Choose(lua_State* L, int index, const char* key, int count, const char* (*getName)(int)) {
    int choice = -1;
    if (!lua_isnoneornil(L, index) && (!lua_isboolean(L, index) || lua_toboolean(L, index))) {
        choice = Find(luaL_checkstring(L, index), count, getName);
        if (choice < 0) {
            return false;
        }
    }
    SetRule(L, key, !lua_isnoneornil(L, index), choice);
    ResolveLooks();
    return true;
}

const luaL_Reg LOOKS[] = {
    {"skins", [](lua_State* L) { return PushNames(L, CountSkins(), portSkinName); }},
    {"skin", [](lua_State* L) {
        const int skin = portSkinOf(GetPartnerArgument(L));
        return PushNameOrNil(L, skin >= 0 ? portSkinName(skin) : nullptr);
    }},
    {"set_skin", [](lua_State* L) {
        static const char* const KEYS[] = {"", "looks 1", "looks 2", "looks 3", "looks 4", "looks 5", "looks 6", "looks 7"};
        const int partner = GetPartnerArgument(L);
        lua_pushboolean(L, Choose(L, 2, KEYS[partner], CountSkins(), portSkinName));
        return 1;
    }},
    {"costumes", [](lua_State* L) { return PushNames(L, portCostumeCount(), portCostumeName); }},
    {"costume", [](lua_State* L) {
        const int costume = portCostumeCurrent();
        return PushNameOrNil(L, costume > 0 ? portCostumeName(costume - 1) : nullptr);
    }},
    {"set_costume", [](lua_State* L) { lua_pushboolean(L, Choose(L, 1, "looks costume", portCostumeCount(), portCostumeName)); return 1; }},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------------------------------------------------
// pm64
// ---------------------------------------------------------------------------------------------------------------------

/** The number that Paper Cut's tables have for a kind of this game's ("UNITKIND_ENEMY_KURIBOO", "kuriboo"), 0: none. */
int GetKind(lua_State* L) {
    if (lua_type(L, 1) == LUA_TNUMBER) {
        return static_cast<int>(luaL_checkinteger(L, 1));
    }
    std::string name = luaL_checkstring(L, 1);
    const std::string START = "UNITKIND_ENEMY_";
    name.erase(0, name.compare(0, START.size(), START) == 0 ? START.size() : 0);
    for (char& c : name) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    }
    return fights::GetKindNumber(name);
}

const luaL_Reg PM64[] = {
    {"linked", [](lua_State* L) { lua_pushboolean(L, portPm64Linked() != PM64_NONE); return 1; }},
    {"ready", [](lua_State* L) { lua_pushboolean(L, portPm64Linked() != PM64_NONE && !portStateSyncOn()); return 1; }},
    {"active", [](lua_State* L) { lua_pushboolean(L, portPm64Linked() != PM64_NONE && !portStateSyncOn() && GetRule("pm64_enemies") > 0); return 1; }},
    {"enemies", [](lua_State* L) { return PushNames(L, portPm64EnemyCount(), [](int i) { return portPm64EnemyInfo(i)->english; }); }},
    {"cousin", [](lua_State* L) {
        const int cousin = portPm64CousinOf(GetKind(L), 1, 0);
        return PushNameOrNil(L, cousin >= 0 ? portPm64EnemyInfo(cousin)->english : nullptr);
    }},
    {"kind", [](lua_State* L) {
        const char* const name = luaL_checkstring(L, 1);
        for (int number = 1; number < 512; number++) {
            const char* const tag = enemy_maker::GetKindTag(number);
            const int cousin = tag != nullptr && tag[0] != '\0' ? portPm64CousinOf(number, 1, 0) : -1;
            if (cousin >= 0 && strcmp(portPm64EnemyInfo(cousin)->english, name) == 0) {
                return PushNameOrNil(L, tag);
            }
        }
        return PushNameOrNil(L, nullptr);
    }},
    {nullptr, nullptr},
};

}  // namespace

void ResolveLooks() {
    for (int partner = 1; partner <= 7; partner++) {
        int choice;
        s_Skins[partner] = FindRule(("looks " + std::to_string(partner)).c_str(), &choice) ? choice : -2;
    }
    int costume;
    s_Costume = FindRule("looks costume", &costume) ? costume + 1 : -1;
}

void OpenTables(lua_State* L) {
    lua_getglobal(L, "map");
    luaL_setfuncs(L, MAP, 0);
    lua_pop(L, 1);
    luaL_newlib(L, LOOKS);
    lua_setglobal(L, "looks");
    luaL_newlib(L, PM64);
    lua_setglobal(L, "pm64");
}

}  // namespace lua
}  // namespace code_mods
}  // namespace pce

extern "C" {

int portLuaCostumeChoice(void) { return pce::code_mods::lua::s_Costume; }
int portLuaSkinChoice(int partner) { return partner >= 1 && partner <= 7 ? pce::code_mods::lua::s_Skins[partner].load() : -2; }

}  // extern "C"
