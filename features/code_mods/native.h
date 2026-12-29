#pragma once
// Native mods: libraries of a mod's own, built with Paper Cut's mod SDK (papercut_mod_api.h, which is the same file in both
// ports). Numbers and texts are all that goes between the program and a mod, so one library can run in both. Unlike Lua it
// is not shut in: it can do whatever a program can, which is why the player has to allow it first.

#include <string>
#include <vector>

#include "events.h"
#include "mod_list.h"

namespace pce {
namespace hud {
class Canvas;
}

namespace code_mods {
namespace native {

/** Loads the libraries of the mods in the list, once. They stay until the program ends. */
void Start();

void Tell(const char* event, const Values& values);
int Change(const char* event, int number, const Values& values);
void Paint(hud::Canvas& canvas);

/** Whether the mod's library runs, and otherwise why not (empty: it wasn't tried). */
bool IsRunning(const std::string& id, std::string* reason);
/** The functions of the game that the mod's library runs code at. */
std::vector<std::string> GetHooks(const std::string& id);

}  // namespace native
}  // namespace code_mods
}  // namespace pce
