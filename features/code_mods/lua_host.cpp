#include "lua_host.h"
#include "lua_party.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <memory>

#include "../../libs/lua/src/lauxlib.h"
#include "../../libs/lua/src/lua.h"
#include "../../libs/lua/src/lua_port_api.h"
#include "../../libs/lua/src/lualib.h"
#include "game.h"
#include "hud/hud.h"
#include "mod_list.h"

namespace pce {
namespace code_mods {
namespace lua {
namespace {

// The limits are Paper Cut's.
const size_t MEMORY_MAX = 32u << 20;  // of one mod
const int CHECK_STEP = 100;           // instructions between two looks at the budget
const long CALL_BUDGET = 10000;       // looks: a million instructions for a call
const long MAIN_BUDGET = 100000;      // and ten for main.lua
const std::chrono::seconds CALL_TIME(5);  // for functions of Lua's that take long in one instruction
const unsigned RELOAD_STEP = 10;      // frames between two looks at the files
const size_t CONSOLE_LINES = 300;
const size_t DRAWINGS_MAX = 2048;
const float DRAWN_AREA_MAX = 8.0f;    // screens full of boxes in one picture: they are drawn by the processor
const size_t CARRIED_MAX = 1u << 20;  // bytes a mod may carry over when it is loaded again
const int CARRIED_DEPTH = 32;         // tables in tables

struct Host {
    Mod mod;
    std::map<std::string, std::string> files;
    unsigned long long stamp = 0;
    lua_State* L = nullptr;
    State state = STATE_NONE;
    std::string error;
    std::map<std::string, int> events;  // the list of functions for each, as a reference in Lua's registry
    std::map<std::string, int> rules;
    size_t memory = 0;
    unsigned created = 0;  // Lua's objects are numbered, so that a text never shows an address
    unsigned long matchSteps = 0;
    long budget = 0;
    std::chrono::steady_clock::time_point started;  // the call
    bool isOverBudget = false;
    int depth = 0;  // it is being called; what it causes is not told to itself
    int reloadSave = LUA_NOREF, reloadLoad = LUA_NOREF;
    std::string carried;
    bool hasCarried = false;
    int keepSave = LUA_NOREF, keepLoad = LUA_NOREF;  // ttyd.keep
};

std::vector<std::unique_ptr<Host>> s_Hosts;
std::vector<Line> s_Console;
std::vector<Drawing> s_Drawn, s_Shown;
unsigned s_Frame = 0;
bool s_IsDeveloping = false;
bool s_IsOn = false;
bool s_IsRefreshed = true;  // the hosts are those of the list of mods

char s_LoadedKey;  // its address is a name in Lua's registry

Host& GetHost(lua_State* L) { return **static_cast<Host**>(lua_getextraspace(L)); }

// ---------------------------------------------------------------------------------------------------------------------
// Limits
// ---------------------------------------------------------------------------------------------------------------------

void* Allocate(void* user, void* block, size_t before, size_t size) {
    Host* host = static_cast<Host*>(user);
    if (block == nullptr) {
        before = 0;  // Lua says here what it is for
    }
    if (size == 0) {
        lua_port_free(block);
        host->memory -= before;
        return nullptr;
    }
    if (size > before && host->memory - before + size > MEMORY_MAX) {
        return nullptr;
    }
    void* moved = lua_port_realloc(block, size, &host->created);
    if (moved != nullptr) {
        host->memory += size - before;
    }
    return moved;
}

void Check(lua_State* L, lua_Debug*);

void StopBudget(lua_State* L, Host* host) {
    if (!host->isOverBudget) {
        host->isOverBudget = true;
        // From now on every instruction is an error, so that no pcall can catch it and go on.
        lua_sethook(L, Check, LUA_MASKCOUNT, 1);
        lua_sethook(host->L, Check, LUA_MASKCOUNT, 1);
    }
    luaL_error(L, "took too long (past the limit for one call)");
}

void Check(lua_State* L, lua_Debug*) {
    Host& host = GetHost(L);
    if (host.isOverBudget || --host.budget <= 0 || std::chrono::steady_clock::now() - host.started > CALL_TIME) {
        StopBudget(L, &host);
    }
}

/** The search in texts tells its steps here: each counts as an instruction. */
void CheckMatch(lua_State* L, unsigned long steps) {
    Host& host = GetHost(L);
    host.matchSteps += steps;
    host.budget -= static_cast<long>(host.matchSteps / CHECK_STEP);
    host.matchSteps %= CHECK_STEP;
    if (host.isOverBudget || host.budget <= 0) {
        StopBudget(L, &host);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Calls
// ---------------------------------------------------------------------------------------------------------------------

void Close(Host* host) {
    if (host->L != nullptr) {
        lua_close(host->L);
        host->L = nullptr;
    }
    host->events.clear();
    host->rules.clear();
    ResolveLooks();
    host->reloadSave = host->reloadLoad = host->keepSave = host->keepLoad = LUA_NOREF;
}

void Fail(Host* host, const std::string& why) {
    host->state = STATE_STOPPED;
    host->error = why.substr(0, why.find('\n'));
    Print(host->mod.id + " stopped: " + why, true);
    Close(host);
}

int AddTraceback(lua_State* L) {
    const char* message = lua_tostring(L, 1);
    luaL_traceback(L, L, message != nullptr ? message : "an error that is no text", 1);
    return 1;
}

/** The text of the error on top of the stack. */
std::string GetMessage(lua_State* L) { return lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "an error"; }

/**
 * Calls the function that lies under `count` arguments on the stack. True: its `results` lie there instead. False: the mod
 * was stopped, and its Lua is gone.
 */
bool Call(Host* host, int count, int results, long budget = CALL_BUDGET) {
    lua_State* L = host->L;
    const int base = lua_gettop(L) - count;
    lua_pushcfunction(L, AddTraceback);
    lua_insert(L, base);
    host->budget = budget;
    host->matchSteps = 0;
    host->isOverBudget = false;
    host->started = std::chrono::steady_clock::now();
    lua_sethook(L, Check, LUA_MASKCOUNT, CHECK_STEP);
    host->depth++;
    const int status = lua_pcall(L, count, results, base);
    host->depth--;
    if (status != LUA_OK) {
        const std::string message = GetMessage(L);
        Fail(host, status == LUA_ERRMEM ? "ran out of memory" : message);
        return false;
    }
    lua_remove(L, base);
    return true;
}

/** What `Run` puts on the stack; it is called where an error is caught, for even a text can need too much memory. */
typedef std::function<int(lua_State*)> Push;

int PushAndCall(lua_State* L) {
    const Push& push = *static_cast<const Push*>(lua_touserdata(L, 1));
    lua_remove(L, 1);
    lua_call(L, push(L), 1);
    return 1;
}

/** Calls the function on top of the stack with what `push` adds. One result lies there afterwards. */
bool Run(Host* host, const Push& push) {
    lua_State* L = host->L;
    lua_pushcfunction(L, PushAndCall);
    lua_insert(L, -2);
    lua_pushlightuserdata(L, const_cast<Push*>(&push));
    lua_insert(L, -2);
    return Call(host, 2, 1);
}

/** Gives the result on top of the stack to `take`, where an error is caught, and removes it. */
bool Take(Host* host, const std::function<void(lua_State*)>& take) {
    lua_State* L = host->L;
    lua_pushcfunction(L, [](lua_State* inner) {
        const auto& function = *static_cast<const std::function<void(lua_State*)>*>(lua_touserdata(inner, 1));
        lua_remove(inner, 1);
        function(inner);
        return 0;
    });
    lua_insert(L, -2);
    lua_pushlightuserdata(L, const_cast<std::function<void(lua_State*)>*>(&take));
    lua_insert(L, -2);
    return Call(host, 2, 0);
}

int PushValues(lua_State* L, const Values& values) {
    luaL_checkstack(L, static_cast<int>(values.size()) + 1, "an event");
    for (const Value& value : values) {
        switch (value.kind) {
        case Value::KIND_NUMBER: lua_pushinteger(L, value.number); break;
        case Value::KIND_SWITCH: lua_pushboolean(L, value.number); break;
        case Value::KIND_TEXT: lua_pushlstring(L, value.text.data(), value.text.size()); break;
        }
    }
    return static_cast<int>(values.size());
}

/** Calls every function the mods have for the event; a number that one returns becomes `*number`, if there is one. */
void Dispatch(const char* event, const Values& values, int* number) {
    for (size_t i = 0; i < s_Hosts.size(); i++) {
        Host* host = s_Hosts[i].get();
        if (host->L == nullptr || host->depth > 0 || host->events.count(event) == 0) {
            continue;
        }
        lua_State* L = host->L;
        const int top = lua_gettop(L);
        // Nothing here may need memory: an error outside of a call would end the program.
        lua_rawgeti(L, LUA_REGISTRYINDEX, host->events[event]);
        const lua_Integer count = static_cast<lua_Integer>(lua_rawlen(L, -1));
        for (lua_Integer at = 1; at <= count; at++) {
            if (lua_rawgeti(L, top + 1, at) != LUA_TFUNCTION) {
                lua_pop(L, 1);
                continue;
            }
            if (!Run(host, [&values, number](lua_State* inner) {
                    const int pushed = PushValues(inner, values);
                    if (number != nullptr) {
                        lua_pushinteger(inner, *number);
                    }
                    return pushed + (number != nullptr);
                })) {
                break;
            }
            if (number != nullptr && lua_isnumber(L, -1)) {
                const lua_Number result = lua_tonumber(L, -1);
                if (result == result) {
                    *number = static_cast<int>(std::min<lua_Number>(std::max<lua_Number>(result, INT_MIN), INT_MAX));
                }
            }
            lua_pop(L, 1);
        }
        if (host->L != nullptr) {
            lua_settop(L, top);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The safe part of Lua's own library
// ---------------------------------------------------------------------------------------------------------------------

bool HasAddress(int type) {
    return type == LUA_TTABLE || type == LUA_TFUNCTION || type == LUA_TTHREAD || type == LUA_TUSERDATA || type == LUA_TLIGHTUSERDATA;
}

void PushNumberOf(lua_State* L, int index) {
    const unsigned number = lua_port_objid(L, index);
    char text[16] = "builtin";
    if (number != 0) {
        snprintf(text, sizeof(text), "0x%08x", number);
    }
    lua_pushstring(L, text);
}

int ToString(lua_State* L) {
    luaL_checkany(L, 1);
    PushText(L, 1, nullptr);
    return 1;
}

/** string.format, whose %s and %p show objects by their number as tostring does. */
int Format(lua_State* L) {
    size_t length;
    const char* text = luaL_checklstring(L, 1, &length);
    std::string format(text, length);
    int argument = 1;
    for (size_t i = 0; i < format.size(); i++) {
        if (format[i] != '%') {
            continue;
        }
        i = format.find_first_not_of("-+ #0123456789.", i + 1);
        if (i == std::string::npos) {
            break;
        }
        if (format[i] == '%') {
            continue;
        }
        if (++argument <= lua_gettop(L) && HasAddress(lua_type(L, argument)) && (format[i] == 's' || format[i] == 'p')) {
            if (format[i] == 's') {
                PushText(L, argument, nullptr);
            } else {
                PushNumberOf(L, argument);
                format[i] = 's';
            }
            lua_replace(L, argument);
        }
    }
    lua_pushlstring(L, format.data(), format.size());
    lua_replace(L, 1);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 1);
    return 1;
}

int PrintValues(lua_State* L) {
    std::string line = "[" + GetHost(L).mod.id + "] ";
    const int count = lua_gettop(L);
    for (int i = 1; i <= count; i++) {
        size_t length;
        const char* text = PushText(L, i, &length);
        line += i > 1 ? "\t" : "";
        line.append(text, length);
        lua_pop(L, 1);
    }
    Print(line, false);
    return 0;
}

/** load, for texts only: a compiled chunk could do what a text can't. */
int Load(lua_State* L) {
    const bool hasEnvironment = lua_gettop(L) >= 4;
    lua_settop(L, 4);
    lua_pushliteral(L, "t");
    lua_replace(L, 3);
    if (!hasEnvironment) {
        lua_settop(L, 3);  // a nil there would be the environment
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

/**
 * A function of Lua's that goes through a list in one instruction, however long the list says it is: its steps count first.
 * The second upvalue is the place of the argument with the first index, 0: the list is as long as it is.
 */
int CallCounted(lua_State* L) {
    const int range = static_cast<int>(lua_tointeger(L, lua_upvalueindex(2)));
    lua_Integer first = 1, last = 0;
    if (range != 0 && !lua_isnoneornil(L, range + 1)) {
        first = lua_isnoneornil(L, range) ? 1 : lua_tointeger(L, range);
        last = lua_tointeger(L, range + 1);
    } else if (lua_type(L, 1) == LUA_TTABLE && lua_getmetatable(L, 1)) {
        // Only a metatable can tell a length that isn't there.
        lua_pop(L, 1);
        last = luaL_len(L, 1);
    }
    if (last >= first) {
        CheckMatch(L, static_cast<unsigned long>(std::min<lua_Unsigned>(static_cast<lua_Unsigned>(last) - static_cast<lua_Unsigned>(first), 1000000000)));
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

/** string.rep, which would count to the end even if there is nothing to repeat. */
int Repeat(lua_State* L) {
    size_t length, between = 0;
    luaL_checklstring(L, 1, &length);
    luaL_checkinteger(L, 2);
    luaL_optlstring(L, 3, "", &between);
    if (length + between == 0) {
        lua_pushliteral(L, "");
        return 1;
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 1);
    return 1;
}

/** setmetatable without __gc: Lua calls that without counting instructions, so it could stop the game for ever. */
int SetMetatable(lua_State* L) {
    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_pushliteral(L, "__gc");
        if (lua_rawget(L, 2) != LUA_TNIL) {
            return luaL_error(L, "a mod can't use __gc");
        }
        lua_pop(L, 1);
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 1);
    return 1;
}

/** math.randomseed, which without a number starts the mod's own row again: the same in every run. */
int SeedRandom(lua_State* L) {
    if (lua_gettop(L) == 0) {
        unsigned long long seed = 0xcbf29ce484222325ull;
        for (const char c : GetHost(L).mod.id) {
            seed = (seed ^ static_cast<unsigned char>(c)) * 0x100000001b3ull;
        }
        lua_pushinteger(L, static_cast<lua_Integer>(seed >> 1));
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

/** require "a.b" runs the mod's own lua/a/b.lua, once. */
int Require(lua_State* L) {
    const std::string name = luaL_checkstring(L, 1);
    lua_rawgetp(L, LUA_REGISTRYINDEX, &s_LoadedKey);
    if (lua_getfield(L, -1, name.c_str()) != LUA_TNIL) {
        return 1;
    }
    lua_pop(L, 1);
    std::string path = "lua/" + name + ".lua";
    std::replace(path.begin() + 4, path.end() - 4, '.', '/');
    const auto& files = GetHost(L).files;  // only these can be asked for, whatever the name is
    const auto file = files.find(path);
    if (file == files.end()) {
        return luaL_error(L, "require: the mod has no %s", path.c_str());
    }
    if (luaL_loadbufferx(L, file->second.data(), file->second.size(), ("@" + path).c_str(), "t") != LUA_OK) {
        return lua_error(L);
    }
    lua_pushstring(L, name.c_str());
    lua_call(L, 1, 1);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, true);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, name.c_str());
    return 1;
}

// ---------------------------------------------------------------------------------------------------------------------
// Listening to events, and loading a mod again in its place
// ---------------------------------------------------------------------------------------------------------------------

int On(lua_State* L) {
    const std::string event = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    std::map<std::string, int>& events = GetHost(L).events;
    if (events.count(event) == 0) {
        lua_newtable(L);
        const int list = luaL_ref(L, LUA_REGISTRYINDEX);
        events[event] = list;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, events[event]);
    lua_pushvalue(L, 2);
    lua_rawseti(L, -2, static_cast<lua_Integer>(lua_rawlen(L, -2)) + 1);
    return 0;
}

int Off(lua_State* L) {
    const std::string event = luaL_checkstring(L, 1);
    lua_settop(L, 2);
    std::map<std::string, int>& events = GetHost(L).events;
    const auto found = events.find(event);
    if (found == events.end()) {
        return 0;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, found->second);
    lua_newtable(L);  // a new list: the old one may be walked through right now
    lua_Integer kept = 0;
    for (lua_Integer i = 1; i <= static_cast<lua_Integer>(lua_rawlen(L, 3)); i++) {
        lua_rawgeti(L, 3, i);
        if (lua_isnil(L, 2) || lua_rawequal(L, -1, 2)) {
            lua_pop(L, 1);
        } else {
            lua_rawseti(L, 4, ++kept);
        }
    }
    if (kept == 0) {
        luaL_unref(L, LUA_REGISTRYINDEX, found->second);
        events.erase(found);
    } else {
        lua_rawseti(L, LUA_REGISTRYINDEX, found->second);
    }
    return 0;
}

int OnReload(lua_State* L) {
    Host& host = GetHost(L);
    luaL_unref(L, LUA_REGISTRYINDEX, host.reloadSave);
    luaL_unref(L, LUA_REGISTRYINDEX, host.reloadLoad);
    host.reloadSave = host.reloadLoad = LUA_NOREF;
    if (!lua_isnoneornil(L, 1)) {
        luaL_checktype(L, 1, LUA_TFUNCTION);
        luaL_checktype(L, 2, LUA_TFUNCTION);
        lua_pushvalue(L, 1);
        host.reloadSave = luaL_ref(L, LUA_REGISTRYINDEX);
        lua_pushvalue(L, 2);
        host.reloadLoad = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return 0;
}

/** ttyd.keep(save, load): the mod's own values, kept with each state of the game; with nil it stops. */
int Keep(lua_State* L) {
    Host& host = GetHost(L);
    for (int* place : {&host.keepSave, &host.keepLoad}) {
        luaL_unref(L, LUA_REGISTRYINDEX, *place);
        *place = LUA_NOREF;
    }
    if (!lua_isnoneornil(L, 1)) {
        luaL_checktype(L, 1, LUA_TFUNCTION);
        luaL_checktype(L, 2, LUA_TFUNCTION);
        lua_pushvalue(L, 1);
        host.keepSave = luaL_ref(L, LUA_REGISTRYINDEX);
        lua_pushvalue(L, 2);
        host.keepLoad = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return 0;
}

/** Writes a value as bytes. False: it holds something that can't be carried over, or too much. */
bool Pack(lua_State* L, int index, int depth, std::string* out) {
    index = lua_absindex(L, index);
    const auto add = [out](char kind, const void* data, size_t size) {
        *out += kind;
        out->append(static_cast<const char*>(data), size);
    };
    if (out->size() > CARRIED_MAX || depth > CARRIED_DEPTH || !lua_checkstack(L, 4)) {
        return false;
    }
    switch (lua_type(L, index)) {
    case LUA_TNIL: add('n', "", 0); return true;
    case LUA_TBOOLEAN: add(lua_toboolean(L, index) ? 't' : 'f', "", 0); return true;
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) {
            const lua_Integer value = lua_tointeger(L, index);
            add('i', &value, sizeof(value));
        } else {
            const lua_Number value = lua_tonumber(L, index);
            add('d', &value, sizeof(value));
        }
        return true;
    case LUA_TSTRING: {
        size_t size;
        const char* text = lua_tolstring(L, index, &size);
        add('s', &size, sizeof(size));
        out->append(text, size);
        return true;
    }
    case LUA_TTABLE:
        add('T', "", 0);
        for (lua_pushnil(L); lua_next(L, index) != 0; lua_pop(L, 1)) {
            if (!Pack(L, -2, depth + 1, out) || !Pack(L, -1, depth + 1, out)) {
                lua_pop(L, 2);
                return false;
            }
        }
        add('e', "", 0);
        return true;
    default:
        return false;
    }
}

/**
 * The opposite. The bytes may be another player's or a file's, so nothing in them is believed: what doesn't add up is an error.
 * Without `L` it only looks whether they do, and gives false when not.
 */
bool Unpack(lua_State* L, const std::string& in, size_t* at, int depth = 0) {
    const auto fail = [L] { return L != nullptr ? luaL_error(L, "a kept value is damaged") != 0 : false; };
    const auto take = [&in, at](void* data, size_t size) {
        if (in.size() - *at < size) {
            return false;
        }
        memcpy(data, in.data() + *at, size);
        *at += size;
        return true;
    };
    char kind = 0;
    if (depth > CARRIED_DEPTH + 1 || !take(&kind, 1)) {
        return fail();
    }
    if (L != nullptr) {
        luaL_checkstack(L, 4, "a kept value");
    }
    switch (kind) {
    case 'i': {
        lua_Integer value;
        if (!take(&value, sizeof(value))) {
            return fail();
        }
        if (L != nullptr) {
            lua_pushinteger(L, value);
        }
        return true;
    }
    case 'd': {
        lua_Number value;
        if (!take(&value, sizeof(value))) {
            return fail();
        }
        if (L != nullptr) {
            lua_pushnumber(L, value);
        }
        return true;
    }
    case 's': {
        size_t size;
        if (!take(&size, sizeof(size)) || in.size() - *at < size) {
            return fail();
        }
        if (L != nullptr) {
            lua_pushlstring(L, in.data() + *at, size);
        }
        *at += size;
        return true;
    }
    case 'T':
        if (L != nullptr) {
            lua_newtable(L);
        }
        for (;;) {
            if (*at >= in.size()) {
                return fail();
            }
            if (in[*at] == 'e') {
                ++*at;
                return true;
            }
            // (nil and "not a number" can't be keys)
            lua_Number number = 0.0;
            if (in[*at] == 'd' && in.size() - *at > sizeof(number)) {
                memcpy(&number, in.data() + *at + 1, sizeof(number));
            }
            if (in[*at] == 'n' || number != number || !Unpack(L, in, at, depth + 1) || !Unpack(L, in, at, depth + 1)) {
                return fail();
            }
            if (L != nullptr) {
                lua_rawset(L, -3);
            }
        }
    case 'n':
    case 't':
    case 'f':
        if (L != nullptr) {
            kind == 'n' ? lua_pushnil(L) : lua_pushboolean(L, kind == 't');
        }
        return true;
    default:
        return fail();
    }
}

int PackResult(lua_State* L) {
    std::string* out = static_cast<std::string*>(lua_touserdata(L, 2));
    lua_pushboolean(L, Pack(L, 1, 0, out));
    return 1;
}

// ---------------------------------------------------------------------------------------------------------------------
// Starting
// ---------------------------------------------------------------------------------------------------------------------

/** Everything a new Lua gets. It is called where an error is caught. */
int Prepare(lua_State* L) {
    const luaL_Reg libraries[] = {{LUA_GNAME, luaopen_base},        {LUA_COLIBNAME, luaopen_coroutine}, {LUA_TABLIBNAME, luaopen_table},
                                  {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math},    {LUA_UTF8LIBNAME, luaopen_utf8}};
    for (const luaL_Reg& library : libraries) {
        luaL_requiref(L, library.name, library.func, 1);
        lua_pop(L, 1);
    }
    for (const char* name : {"dofile", "loadfile"}) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_getglobal(L, "string");
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_port_openmatch(L, CheckMatch);
    lua_getfield(L, -1, "format");
    lua_pushcclosure(L, Format, 1);
    lua_setfield(L, -2, "format");
    lua_getfield(L, -1, "rep");
    lua_pushcclosure(L, Repeat, 1);
    lua_setfield(L, -2, "rep");
    lua_getglobal(L, "table");
    const std::pair<const char*, int> counted[] = {{"move", 2}, {"concat", 3}, {"insert", 0}, {"remove", 0}, {"sort", 0}};
    for (const auto& function : counted) {
        lua_getfield(L, -1, function.first);
        lua_pushinteger(L, function.second);
        lua_pushcclosure(L, CallCounted, 2);
        lua_setfield(L, -2, function.first);
    }
    lua_getglobal(L, "setmetatable");
    lua_pushcclosure(L, SetMetatable, 1);
    lua_setglobal(L, "setmetatable");
    lua_getglobal(L, "load");
    lua_pushcclosure(L, Load, 1);
    lua_setglobal(L, "load");
    lua_register(L, "tostring", ToString);
    lua_register(L, "print", PrintValues);
    lua_register(L, "require", Require);
    lua_getglobal(L, "math");
    lua_getfield(L, -1, "randomseed");
    lua_pushcclosure(L, SeedRandom, 1);
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, "randomseed");
    lua_call(L, 0, 0);
    lua_newtable(L);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &s_LoadedKey);
    const luaL_Reg functions[] = {{"on", On}, {"off", Off}, {"on_reload", OnReload}, {"keep", Keep}, {"log", PrintValues}, {nullptr, nullptr}};
    luaL_newlib(L, functions);
    OpenApi(L);
    lua_setglobal(L, "ttyd");
    return 0;
}

void Open(Host* host) {
    host->memory = 0;
    host->created = 0;
    host->error.clear();
    host->L = lua_newstate(Allocate, host);
    if (host->L == nullptr) {
        Fail(host, "Lua can't be started");
        return;
    }
    lua_State* L = host->L;
    *static_cast<Host**>(lua_getextraspace(L)) = host;
    lua_pushcfunction(L, Prepare);
    if (!Call(host, 0, 0)) {
        return;
    }
    const std::string& main = host->files["lua/main.lua"];
    if (luaL_loadbufferx(L, main.data(), main.size(), "@lua/main.lua", "t") != LUA_OK) {
        const std::string message = GetMessage(L);  // of the Lua that Fail closes
        Fail(host, message);
        return;
    }
    if (Call(host, 0, 0, MAIN_BUDGET)) {
        host->state = STATE_RUNNING;
        Print(host->mod.id + ": running", false);
    }
}

/** Calls the function `reference` of the mod and writes what it returns to `packed`; false: nothing can be kept. */
bool PackAnswer(Host* host, int reference, const char* function, std::string* packed) {
    lua_rawgeti(host->L, LUA_REGISTRYINDEX, reference);
    if (!Call(host, 0, 1)) {
        return false;
    }
    lua_pushcfunction(host->L, PackResult);
    lua_insert(host->L, -2);
    lua_pushlightuserdata(host->L, packed);
    if (!Call(host, 2, 1)) {
        return false;
    }
    const bool isPacked = lua_toboolean(host->L, -1) != 0;
    lua_pop(host->L, 1);
    if (!isPacked) {
        Print(host->mod.id + ": what " + function + " returned can't be carried over", true);
    }
    return isPacked;
}

/**
 * Starts the mod again from its changed files. What its function for that returns goes from the old one to the new one; if the
 * new one doesn't start, it waits for the next that does, so that a slip of the pen loses nothing.
 */
void Reopen(Host* host) {
    if (host->L != nullptr && host->reloadSave != LUA_NOREF) {
        std::string packed;
        if (PackAnswer(host, host->reloadSave, "ttyd.on_reload", &packed)) {
            host->carried = packed;
            host->hasCarried = true;
        }
    }
    Close(host);
    Open(host);
    if (host->state != STATE_RUNNING || host->L == nullptr) {
        return;
    }
    if (host->hasCarried && host->reloadLoad != LUA_NOREF) {
        lua_rawgeti(host->L, LUA_REGISTRYINDEX, host->reloadLoad);
        if (Run(host, [host](lua_State* L) {
                size_t at = 0;
                Unpack(L, host->carried, &at);
                lua_pushliteral(L, "reload");
                return 2;
            })) {
            lua_pop(host->L, 1);
        }
    }
    host->hasCarried = false;
}

const Host* FindHost(const std::string& id) {
    for (const auto& host : s_Hosts) {
        if (host->mod.id == id) {
            return host.get();
        }
    }
    return nullptr;
}

}  // namespace

std::map<std::string, std::string> KeepValues() {
    std::map<std::string, std::string> kept;
    for (const auto& host : s_Hosts) {
        std::string packed;
        if (host->state == STATE_RUNNING && host->L != nullptr && host->depth == 0 && host->keepSave != LUA_NOREF &&
            PackAnswer(host.get(), host->keepSave, "ttyd.keep", &packed)) {
            kept[host->mod.id + "#" + std::to_string(host->stamp)] = packed;  // (changed files: the value is no longer theirs)
        }
    }
    return kept;
}

void GiveValues(const std::map<std::string, std::string>& kept, const char* kind) {
    for (const auto& host : s_Hosts) {
        if (host->state != STATE_RUNNING || host->L == nullptr || host->depth != 0 || host->keepLoad == LUA_NOREF) {
            continue;
        }
        const auto found = kept.find(host->mod.id + "#" + std::to_string(host->stamp));
        lua_rawgeti(host->L, LUA_REGISTRYINDEX, host->keepLoad);
        if (Run(host.get(), [&](lua_State* L) {
                size_t at = 0;
                if (found != kept.end()) {
                    Unpack(L, found->second, &at);
                } else {
                    lua_pushnil(L);
                }
                lua_pushstring(L, kind);
                return 2;
            })) {
            lua_pop(host->L, 1);
        }
    }
    Tell("state_load", {kind});
}

const char* PushText(lua_State* L, int index, size_t* length) {
    index = lua_absindex(L, index);
    if (!HasAddress(lua_type(L, index))) {
        return luaL_tolstring(L, index, length);
    }
    if (luaL_getmetafield(L, index, "__tostring") != LUA_TNIL) {
        lua_pop(L, 1);
        return luaL_tolstring(L, index, length);
    }
    lua_pushstring(L, luaL_typename(L, index));
    lua_pushliteral(L, ": ");
    PushNumberOf(L, index);
    lua_concat(L, 3);
    return lua_tolstring(L, -1, length);
}

void Print(const std::string& text, bool isError) {
    fprintf(stderr, "[lua] %s\n", text.c_str());
    for (size_t at = 0; at <= text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        s_Console.push_back({text.substr(at, end - at), isError});
        at = end + 1;
    }
    if (s_Console.size() > CONSOLE_LINES) {
        s_Console.erase(s_Console.begin(), s_Console.end() - CONSOLE_LINES);
    }
}

const Mod& GetMod(lua_State* L) { return GetHost(L).mod; }
bool IsDeveloping() { return s_IsDeveloping; }
unsigned GetFrame() { return s_Frame; }

void SetRule(lua_State* L, const std::string& key, bool isSet, int value) {
    if (isSet) {
        GetHost(L).rules[key] = value;
    } else {
        GetHost(L).rules.erase(key);
    }
}

bool FindRule(const char* key, int* value) {
    for (const auto& host : s_Hosts) {
        const auto found = host->rules.find(key);
        if (found != host->rules.end()) {
            *value = found->second;
            return true;
        }
    }
    return false;
}

int GetRule(const char* key) {
    int value = 0;
    FindRule(key, &value);
    return value;
}

void Draw(const Drawing& drawing) {
    if (s_Drawn.size() < DRAWINGS_MAX) {
        s_Drawn.push_back(drawing);
    }
}

void Start() {
    Stop();
    s_IsOn = true;
    Refresh();
}

void Refresh() {
    if (!s_IsOn) {
        return;
    }
    // (a mod that changes the list from one of its functions: at the next frame, when none of them runs)
    if (std::any_of(s_Hosts.begin(), s_Hosts.end(), [](const auto& host) { return host->depth != 0; })) {
        s_IsRefreshed = false;
        return;
    }
    s_IsRefreshed = true;
    decltype(s_Hosts) old;
    old.swap(s_Hosts);
    for (const Mod& mod : GetMods()) {
        if (!mod.hasLua) {
            continue;
        }
        const auto known = std::find_if(old.begin(), old.end(), [&mod](const auto& host) { return host != nullptr && host->mod.id == mod.id && host->mod.folder == mod.folder; });
        if (known != old.end()) {
            s_Hosts.push_back(std::move(*known));
            continue;
        }
        s_Hosts.emplace_back(new Host);
        Host* host = s_Hosts.back().get();
        host->mod = mod;
        host->stamp = GetLuaStamp(mod.folder);
        host->files = ReadLuaFiles(mod.folder);
        Open(host);
    }
    for (const auto& host : old) {
        if (host != nullptr) {
            Print(host->mod.id + ": turned off", false);
            Close(host.get());
        }
    }
}

void Stop() {
    s_IsOn = false;
    for (const auto& host : s_Hosts) {
        Close(host.get());
    }
    s_Hosts.clear();
    s_Drawn.clear();
    s_Shown.clear();
}

bool IsOn() { return s_IsOn; }

void BeginFrame(bool isDeveloping) {
    s_Frame++;
    s_IsDeveloping = isDeveloping;
    if (!s_IsRefreshed) {
        Refresh();
    }
    for (size_t i = 0; isDeveloping && s_Frame % RELOAD_STEP == 0 && i < s_Hosts.size(); i++) {
        Host* host = s_Hosts[i].get();
        const unsigned long long stamp = GetLuaStamp(host->mod.folder);
        if (stamp == host->stamp) {
            continue;
        }
        host->stamp = stamp;
        std::map<std::string, std::string> files = ReadLuaFiles(host->mod.folder);
        if (files != host->files && files.count("lua/main.lua") != 0) {
            Print(host->mod.id + ": its files have changed", false);
            host->files.swap(files);
            Reopen(host);
        }
    }
}

void DrawFrame() {
    s_Drawn.clear();
    Dispatch("hud", {}, nullptr);
    lua_party::Draw();
    s_Shown.swap(s_Drawn);
}

void PaintDrawing(hud::Canvas& canvas, const Drawing& drawing) {
    // The mods' 640 by 480 stand in the middle of the wider picture; places left of 0 and right of 640 are on it, too.
    const float scale = hud::HEIGHT / 480.0f, left = (hud::WIDTH - 640.0f * scale) / 2.0f;
    if (!isfinite(drawing.x) || !isfinite(drawing.y) || !isfinite(drawing.width) || !isfinite(drawing.height) || !isfinite(drawing.size)) {
        return;
    }
    const auto limit = [](float value) { return std::min(std::max(value, -10000.0f), 10000.0f); };
    const float x = left + limit(drawing.x) * scale, y = limit(drawing.y) * scale;
    if (!drawing.isText) {
        const float width = limit(drawing.width) * scale, height = limit(drawing.height) * scale;
        if (width > 0.0f && height > 0.0f) {
            canvas.box(x, y, width, height, 0.0f, drawing.color);
        }
        return;
    }
    hud::TextStyle style;
    style.size = std::min(std::max(drawing.size, 1.0f), 200.0f) * scale;
    style.color = drawing.color;
    const std::u16string text = game::ToWide(drawing.text);
    if (drawing.hasShadow) {
        hud::TextStyle shadow = style;
        shadow.color = (drawing.color & 0xff) * 3 / 4;
        canvas.text(x + 1.5f * scale, y + 1.5f * scale, text, shadow);
    }
    canvas.text(x, y, text, style);
}

void Paint(hud::Canvas& canvas) {
    float area = 0.0f;
    for (const Drawing& drawing : s_Shown) {
        if (!drawing.isText) {
            const float width = std::min(std::max(drawing.width, 0.0f), 854.0f), height = std::min(std::max(drawing.height, 0.0f), 480.0f);
            area += width * height / (854.0f * 480.0f);
            if (!(area <= DRAWN_AREA_MAX)) {
                break;
            }
        }
        PaintDrawing(canvas, drawing);
    }
    float y = 30.0f;
    for (size_t i = 0; s_IsDeveloping && i < s_Hosts.size(); i++) {
        if (s_Hosts[i]->state == STATE_STOPPED) {
            hud::TextStyle style;
            style.size = 28.0f;
            style.align = hud::ALIGN_CENTER;
            style.maxWidth = 1700.0f;
            y = canvas.plate(hud::WIDTH / 2.0f, y, game::ToWide(s_Hosts[i]->mod.id + ": " + s_Hosts[i]->error), style, hud::RED).bottom + 10.0f;
        }
    }
}

void Tell(const char* event, const Values& values) { Dispatch(event, values, nullptr); }

int Change(const char* event, int number, const Values& values) {
    Dispatch(event, values, &number);
    return number;
}

void ChangeTable(const char* event, const std::function<int(lua_State*)>& push, const std::function<void(lua_State*)>& read) {
    static const char s_Table = 0;  // (its address is where the table lies that the function got, which it may change)
    for (size_t i = 0; i < s_Hosts.size(); i++) {
        Host* host = s_Hosts[i].get();
        const auto found = host->events.find(event);
        if (host->L == nullptr || host->depth > 0 || found == host->events.end()) {
            continue;
        }
        lua_State* L = host->L;
        const int top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, found->second);
        const lua_Integer count = static_cast<lua_Integer>(lua_rawlen(L, -1));
        for (lua_Integer at = 1; at <= count; at++) {
            if (lua_rawgeti(L, top + 1, at) != LUA_TFUNCTION) {
                lua_pop(L, 1);
                continue;
            }
            const std::function<int(lua_State*)> pushAll = [&push](lua_State* inner) {
                const int pushed = push(inner);
                lua_pushvalue(inner, -1);
                lua_rawsetp(inner, LUA_REGISTRYINDEX, &s_Table);
                return pushed;
            };
            const std::function<void(lua_State*)> readOne = [&read](lua_State* inner) {
                if (!lua_istable(inner, -1)) {
                    lua_rawgetp(inner, LUA_REGISTRYINDEX, &s_Table);
                }
                read(inner);
            };
            if (!Run(host, pushAll) || !Take(host, readOne)) {
                break;
            }
        }
        if (host->L != nullptr) {
            lua_settop(L, top);
        }
    }
}

bool AskFormation(const std::string& area, const std::string& room, std::vector<std::string>* units) {
    const std::vector<std::string> before = *units;
    ChangeTable(
        "formation",
        [&](lua_State* L) {
            lua_pushstring(L, area.c_str());
            lua_pushstring(L, room.c_str());
            lua_newtable(L);
            for (size_t unit = 0; unit < units->size(); unit++) {
                lua_pushstring(L, (*units)[unit].c_str());
                lua_rawseti(L, -2, static_cast<lua_Integer>(unit) + 1);
            }
            return 3;
        },
        [&](lua_State* L) {
            const int list = lua_gettop(L);
            const char* names[5];
            size_t count = 0;
            while (count < 5 && lua_rawgeti(L, list, static_cast<lua_Integer>(count) + 1) == LUA_TSTRING) {
                names[count++] = lua_tostring(L, -1);
            }
            if (count > 0) {
                units->assign(names, names + count);
            }
        });
    return *units != before;
}

lua_State* GetMain(lua_State* L) { return GetHost(L).L; }

bool IsAlive(const lua_State* L) {
    return L != nullptr && std::any_of(s_Hosts.begin(), s_Hosts.end(), [L](const auto& host) { return host != nullptr && host->L == L && host->state == STATE_RUNNING; });
}

unsigned long long GetFilesHash(lua_State* L) {
    unsigned long long hash = 14695981039346656037ull;
    const auto add = [&hash](const std::string& text) {
        for (const char c : text) {
            hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        }
        hash = (hash ^ 0x100) * 1099511628211ull;  // (where one text ends)
    };
    for (const auto& file : GetHost(L).files) {
        add(file.first);
        add(file.second);
    }
    return hash;
}

bool CallReference(lua_State* L, int reference, const std::function<int(lua_State*)>& push, const std::function<void(lua_State*)>& take) {
    if (!IsAlive(L) || reference == LUA_NOREF || GetHost(L).depth > 0) {
        return false;
    }
    Host* const host = &GetHost(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, reference);
    return Run(host, push) && Take(host, take);
}

bool PackValue(lua_State* L, int index, std::string* out) { return Pack(L, index, 0, out); }

void PushValue(lua_State* L, const std::string& bytes) {
    size_t at = 0;
    Unpack(L, bytes, &at);
}

bool IsSoundValue(const std::string& bytes) {
    size_t at = 0;
    return Unpack(nullptr, bytes, &at) && at == bytes.size();
}

bool KeepValue(lua_State* L, const void* key, const std::string& bytes) {
    if (!IsAlive(L) || GetHost(L).depth > 0) {
        return false;
    }
    const std::function<void(lua_State*)> keep = [&](lua_State* inner) {
        PushValue(inner, bytes);
        lua_rawsetp(inner, LUA_REGISTRYINDEX, key);
    };
    lua_pushcfunction(L, [](lua_State* inner) {
        (*static_cast<const std::function<void(lua_State*)>*>(lua_touserdata(inner, 1)))(inner);
        return 0;
    });
    lua_pushlightuserdata(L, const_cast<std::function<void(lua_State*)>*>(&keep));
    return Call(&GetHost(L), 1, 0);
}

bool ForgetValue(lua_State* L, const void* key) { return KeepValue(L, key, "n"); }

bool IsHeard(const char* event) {
    for (const auto& host : s_Hosts) {
        if (host->events.count(event) != 0) {
            return true;
        }
    }
    return false;
}

State GetState(const std::string& id) {
    const Host* host = FindHost(id);
    return host != nullptr ? host->state : STATE_NONE;
}

std::string GetError(const std::string& id) {
    const Host* host = FindHost(id);
    return host != nullptr ? host->error : std::string();
}

const std::vector<Line>& GetConsole() { return s_Console; }
void ClearConsole() { s_Console.clear(); }

}  // namespace lua
}  // namespace code_mods
}  // namespace pce
