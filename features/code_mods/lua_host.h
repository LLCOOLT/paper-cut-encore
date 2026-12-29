#pragma once
// Mods in Lua: each has a Lua of its own, which can neither open files nor reach the network, and which is stopped when it
// takes too long, needs too much memory or makes an error. The game and the other mods go on. The functions a mod can call
// are in lua_api.cpp, and docs/LUA_MODDING.md explains them to who writes one.

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "events.h"

struct lua_State;

namespace pce {
namespace hud {
class Canvas;
}

namespace code_mods {

struct Mod;

namespace lua {

/** Something drawn, in the 640 by 480 of the mods. */
struct Drawing {
    bool isText;
    float x, y, width, height, size;
    unsigned color;
    bool hasShadow;
    std::string text;
};

enum State { STATE_NONE, STATE_RUNNING, STATE_STOPPED };

/** Starts every Lua mod of the list anew, from its files. */
void Start();
void Stop();
/** After a change of the list: starts the mods that are new in it and stops those that are gone; the others go on. */
void Refresh();
bool IsOn();
/** What the mods want kept with a state of the game (ttyd.keep), by mod; and theirs again once that state is back. */
std::map<std::string, std::string> KeepValues();
/** `kind` is what the mods are told: "state" or "rewind". */
void GiveValues(const std::map<std::string, std::string>& kept, const char* kind = "state");
/** Before the first event of a frame: with `isDeveloping`, a mod whose files have changed starts again. */
void BeginFrame(bool isDeveloping);
/** The mods draw their picture for this frame. */
void DrawFrame();
/** Shows one drawing. */
void PaintDrawing(hud::Canvas& canvas, const Drawing& drawing);
/** Shows what they have drawn, and with the dev mode the errors that stopped mods. */
void Paint(hud::Canvas& canvas);

void Tell(const char* event, const Values& values);
int Change(const char* event, int number, const Values& values);
bool IsHeard(const char* event);
/**
 * An event whose functions change a table: `push` puts what they get on the stack, the table last, and says how many; after each,
 * `read` finds the table it returned, or else the one it got, on top. An error in either stops the mod like its own.
 */
void ChangeTable(const char* event, const std::function<int(lua_State*)>& push, const std::function<void(lua_State*)>& read);
/** The event "formation": the mods may change who stands in a fight, by the names of the kinds. False: they left it as it was. */
bool AskFormation(const std::string& area, const std::string& room, std::vector<std::string>* units);
/** A rule that a mod has set ("challenge_ohko"); 0 without one. */
int GetRule(const char* key);
/** The same with the rules that a mod has set to 0. False: none has set it. */
bool FindRule(const char* key, int* value);
/** The looks that the mods have chosen, for what draws them. After a change of the rules or the mods. */
void ResolveLooks();

State GetState(const std::string& id);
/** Why the mod was stopped, in one line. */
std::string GetError(const std::string& id);
struct Line {
    std::string text;
    bool isError;
};
/** What the mods printed and their errors, the oldest first. */
const std::vector<Line>& GetConsole();
void ClearConsole();

// For lua_api.cpp.

/** The Lua of the mod that this one, which may be a coroutine, belongs to. */
lua_State* GetMain(lua_State* L);
/** Whether a mod with this Lua is running. */
bool IsAlive(const lua_State* L);
/** The same for two games whose mod has the same files of Lua. */
unsigned long long GetFilesHash(lua_State* L);
/**
 * Calls the function that `reference` keeps with what `push` puts on the stack; `take` finds the one result on top. Errors of
 * both stop the mod like its own. False: it wasn't called or has stopped.
 */
bool CallReference(lua_State* L, int reference, const std::function<int(lua_State*)>& push, const std::function<void(lua_State*)>& take);
/** A value as bytes, and back; both only where an error is caught. False: it holds something that can't be carried. */
bool PackValue(lua_State* L, int index, std::string* out);
void PushValue(lua_State* L, const std::string& bytes);
/** Whether PushValue can read all of it, whoever wrote it. */
bool IsSoundValue(const std::string& bytes);
/** Puts such a value into the registry of a mod under `key`, or takes it away. False: the mod has stopped. */
bool KeepValue(lua_State* L, const void* key, const std::string& bytes);
bool ForgetValue(lua_State* L, const void* key);

/** Adds it to what the mods draw in this frame. */
void Draw(const Drawing& drawing);
/** The mod this Lua belongs to. */
const Mod& GetMod(lua_State* L);
bool IsDeveloping();
unsigned GetFrame();
void SetRule(lua_State* L, const std::string& key, bool isSet, int value);
void Print(const std::string& text, bool isError);
/** Puts the value on the stack as a text, and returns it. */
const char* PushText(lua_State* L, int index, size_t* length);

/** Gives a new Lua its tables: player, items, flags, map, battle, hud, rules and part of "ttyd", which is on the stack. */
void OpenApi(lua_State* L);
/** The tables that need Paper Cut's own parts (lua_tables.cpp): looks and pm64, and more of map. */
void OpenTables(lua_State* L);

}  // namespace lua
}  // namespace code_mods
}  // namespace pce
