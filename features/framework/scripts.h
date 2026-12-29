#pragma once
// The scripts of the features: compiling them, and calling their functions when something happens in the game
// (pce_RunEvent).

#include <string>

#include "as/handle.h"

namespace pce {
namespace features {

/**
 * Compiles a script of the features folder, or returns none and says why in the log. It outlives changes of the map, and
 * its functions can be called from every other script.
 */
as::ScriptHandle LoadScript(const std::string& file);
/** Stops the script and forgets it. */
void UnloadScript(const as::ScriptHandle& script);

/** Calls the function `name` of the options script of the package, if it has one. It can't wait. */
void RunOptionScript(const std::string& id, const std::string& name);

/** Compiles the scripts of the options, once. */
void LoadOptionScripts();

}  // namespace features
}  // namespace pce
