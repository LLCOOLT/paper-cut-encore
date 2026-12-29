#pragma once
// The player's mods as far as they have code, in the order of the list of mods. Each is a folder in "mods" beside the
// program (or where PCE_MODS says):
//
//   mods/NAME/mod.json          its id, name and options, as for Paper Cut; it may be missing
//   mods/NAME/lua/main.lua      a mod in Lua (lua_host.h)
//   mods/NAME/lib/SYSTEM/*      a native mod's library: windows-x64 or linux-x64 (native.h)
//
// Which mods are on, and their order, is in "mods.txt" of the save folder: "+ NAME" or "- NAME". New ones come last, on.

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pce {
namespace code_mods {

/** Something the player can set of a mod. */
struct ModOption {
    enum Kind { KIND_SWITCH, KIND_NUMBER, KIND_CHOICE } kind;
    std::string key, label;
    std::vector<std::string> choices;
    int minimum = 0, maximum = 1, standard = 0;
};

struct Mod {
    std::string id, name, version, author;
    std::filesystem::path folder;
    std::vector<ModOption> options;
    std::filesystem::path library;           // empty: none for this system
    bool hasLua = false;
    bool hasOtherLibraries = false;          // it has some, but for other systems
};

/** The mods that are on and have code, as they were when they were first asked for. */
std::vector<Mod>& GetMods();
Mod* FindMod(const std::string& id);

/** The values are kept in "mod_options.txt" of the save folder. */
int GetModOption(const std::string& id, const std::string& key, int fallback);
void SetModOption(const std::string& id, const std::string& key, int value);

/** The files of the mod's "lua" folder by their paths, "lua/main.lua"; links are not followed. */
std::map<std::string, std::string> ReadLuaFiles(const std::filesystem::path& folder);
/** A number that is another one when a file of the "lua" folder was added, taken away or written. */
unsigned long long GetLuaStamp(const std::filesystem::path& folder);

}  // namespace code_mods
}  // namespace pce
