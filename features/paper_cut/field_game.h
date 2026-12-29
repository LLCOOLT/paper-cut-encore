#pragma once
// Which file is played, and what of it Paper Cut's records are for (field_game.cpp).

namespace pce {
namespace field {

/** The save slot of the file in play, 0 the first; -1 while none is played. */
int GetSlot();
/** The file in play was begun new, and its story has not begun yet. */
bool IsNewFile();
/** What happens is the file's own: no mode and no practice plays with a copy of it, and no replay runs. */
bool IsOwnPlay();
/** Time that is spent loading, which a speedrun's timer leaves out. */
bool IsLoading();
/** The storybook that runs while the title waits: played like a room, but nobody's file. */
bool IsTitleDemo();
/** The title or the file select is up. */
bool IsAtTitle();

// Called by field_game.cpp: once in each frame of a file, as a battle has ended, and as a file has been loaded.
void WatchPlay();
void WatchNotes();
void LoadNotes(bool isNew);

}  // namespace field
}  // namespace pce
