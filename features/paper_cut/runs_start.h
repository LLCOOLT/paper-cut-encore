#pragma once
// How Paper Cut's runs begin in this game. Each is a mode of features/framework, which keeps the player's file and place and
// gives them back; it begins once Paper Cut's page is closed and Mario can walk.

namespace pce {
namespace kit {
struct Result;
}

namespace runs {

/** The refusals, in English as Paper Cut's pages have them in every language. */
extern const char* const NO_FIELD;
extern const char* const NOT_HERE;

/** Why the mode of the package `mode` can't be started now, or null. `isOwnInRoom`: each player of the room has a run of his own. */
const char* GetStartRefusal(const char* mode, bool isOwnInRoom = false);
/** Has it begin. One that was asked for before and hasn't begun gives way. */
void AskStart(const char* mode);
/** Whether `mode` was asked for and hasn't begun. */
bool IsAsked(const char* mode);
void CancelStart(const char* mode);

/** A battle of a run is over: its numbers for the results page (port/results.h). `dealt`: the damage our side did. */
void TellBattle(const kit::Result& result, int dealt);
/** The same for a run whose battles aren't battle_kit's: WatchBattle in every frame of the run, TellWatched after each. */
void WatchBattle();
void TellWatched(int result);  // btl::BATTLERESULT_*

}  // namespace runs
}  // namespace pce
