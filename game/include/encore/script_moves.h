#pragma once
// Moves whose scripts aren't the game's: those of the Pixls, of Paper Mario 64's partners and of Luigi's, which play in the places of Mario's
// partners (features/paper_cut/gc_scripts.cpp and gc_moves.cpp). Without one of these in a partner's place every answer is "nothing new".

#include "as/manager.h"
#include "types.h"

namespace wld {
namespace btl {
class CommandWork;
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The script that has the event `function` ("gcevt::main"), or null: then it is the game's own. */
const as::ScriptHandle* pce_GetMoveScript(const char* function);
/** The list `kind` (ACTCLASS_*) of `unit` has `count` moves. Replaces them by those of who stands in the unit's place; how many there are then. */
s32 pce_AddScriptMoves(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit, s32 kind, s32 count);
/** What the party menu shows in place of the partner's move `weapon`; may be `weapon` itself. */
const wld::btl::data::WEAPON* pce_GetShownScriptMove(const wld::btl::data::WEAPON* weapon);
