// The switches for mods as a whole, on the page where the mods are. They are options of this game's own (mods/options.txt and
// code_mods/options.txt), which Paper Cut has no keys for. original_rules.cpp puts them beside the mods.
#include "encore/features.h"
#include "framework/settings.h"
#include "port/settings.h"

namespace {

const char* const OFF_ON[] = {"Off", "On"};

template <const char* const& KEY>
struct Row {
    static int Get() { return pce_GetOption(KEY) != 0 ? 1 : 0; }
    static void Set(int value) { pce::features::SetSetting(KEY, value); }
    static void Add(const char* label, const char* note, const char* id, const char* keywords) {
        portSettingsAddChoiceOf("Mods", label, note, 0, id, Get, Set, OFF_ON, 2, keywords);
    }
};
constexpr const char* USE = "mods.use";
constexpr const char* LUA = "code_mods.lua";
constexpr const char* NATIVE = "code_mods.native";

[[maybe_unused]] const bool s_IsAdded = [] {
    Row<USE>::Add("Use mods", "Off, the game is as it is without them; the list stays as it is.", "mods_use", "mods use all off on");
    Row<LUA>::Add("Run Lua mods", "Runs the Lua scripts of your mods. A script can't touch your files or the network.", "mods_lua", "mods lua scripts");
    Row<NATIVE>::Add("Mods with libraries",
                     "Starts the programs that are in your mods. They can do anything on your computer, so turn this on only for mods from "
                     "people you trust. They start with the game's next start.",
                     "mods_native", "mods native library code dll");
    return true;
}();

}  // namespace
