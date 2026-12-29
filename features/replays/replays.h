#pragma once
// Runs that are recorded and played again exactly (docs/REPLAYS.md of Paper Cut), for the boards and the races that are made of them.
// Everything is for the main thread.

#include <string>
#include <vector>

#include "replay_file.h"
#include "types.h"

namespace pce {
namespace replays {

/** The folder of the files, with nothing at its end. */
std::string GetFolder();
bool ReadFile(const std::string& path, port_replay_file::Replay* replay);
bool WriteFile(const std::string& path, const port_replay_file::Replay& replay);

/** Why no run can begin now, in English, or null. */
const char* GetRefusal();

/** Where Mario stands a run is recorded, for a leaderboard's `board` or for none (-1). It begins as soon as every page is closed. */
bool AskRecord(const std::string& name, int board);
/** Back to the title: the hardcore file that begins next is recorded from its first free moment on. */
bool AskRecordFromTitle(const std::string& name);
/** Plays a file; `variable` is an environment variable that has `value` for as long as it plays (Paper Cut's boards), or null. */
bool AskPlay(const std::string& path, bool isFilmed, const char* variable, const char* value);
/** The player races the figure of a file, from the file's own beginning. */
bool AskRace(const std::string& path);
/** Ends what goes on: a recording is kept, after a replay or a race the player's own game comes back. */
void Stop();

/** The file that plays, is recorded or is raced; null when none is. */
const port_replay_file::Replay* GetReplay();
const std::string& GetPath();
bool IsRacing();
/** Whether a replay or a race is over and the player's own game is still on its way back. */
bool IsEnding();
/** Whether what is played is being saved as a video. */
bool IsFilmed();

/** The files, the newest first. */
std::vector<std::string> GetFiles();
/** Whether a file has a figure to race: in itself, or kept beside it. */
bool HasFigure(const std::string& path);

}  // namespace replays
}  // namespace pce
