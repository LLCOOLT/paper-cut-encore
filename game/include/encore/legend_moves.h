#pragma once
// The new moves of partners with Legend rank (features/rank_up_moves). Without that rank all answers are "nothing new".

#include "types.h"

namespace as {
class ScriptHandle;
}  // namespace as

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

/** Adds the partner's Legend move after the `count` entries of the list `kind` (ACTCLASS_*); returns how many there are then. */
s32 pce_AddLegendMoves(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit, s32 kind, s32 count);
/** `unit` is about to attack with what was chosen. */
void pce_LegendMoveBegins(wld::btl::unit::BTLUNIT* unit);
/** The script that has the event `function`, or null: it is not one of these moves'. */
const as::ScriptHandle* pce_GetLegendScript(const char* function);

/** For the Party tab: the name of the partner's Legend move, null without one; the weapon of that name; and the partner's own move that it is made of (another move's name comes back as it is). */
const char* pce_GetLegendMove(s32 party);
const wld::btl::data::WEAPON* pce_FindLegendMove(const char* name);
const char* pce_GetLegendBase(const char* name);

/** The Party tab shows partner `party`, its page at (x, y) of the 2D scene: his Legend rank stands after the rank's two Shine Sprites. */
void pce_ShowLegendStar(s32 party, f32 x, f32 y);

/** The HP that Legend rank adds to partner `party`, who has `rank`; `step`: what the last rank added. */
s32 pce_GetLegendHp(s32 party, s32 rank, s32 step);
/** Merlon raises partners to Legend rank now, as nobody is left for the game's own ranks. */
bool pce_OffersLegendRank();
/** Whether he can raise this one. */
bool pce_CanBecomeLegend(s32 party);
/** Mario's Shine Sprites as Merlon's scene counts them: it asks for three, and Legend rank costs more. */
s32 pce_CountShinesForRank(s32 have);
/** Partner `party` gets a rank past the game's last one. */
void pce_BecomeLegend(s32 party);
/** Rank is taken from `party`: true, it was Legend rank, which is gone now, and the game's own stays Ultra. */
bool pce_LoseLegend(s32 party);
/** What Merlon says in place of his text `label` while he offers Legend rank, else null. */
const char* pce_GetMerlonLabel(const char* label);
