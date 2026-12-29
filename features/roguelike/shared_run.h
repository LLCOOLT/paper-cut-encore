#pragma once
// A run that a room plays together (shared_run.cpp), as in Paper Cut: the host's, and everyone comes along.

#include <string>

namespace pce {
namespace rogue {

/** The host has started one, and this guest's mode is about to begin: what run it is (PackRun), once. */
bool TakeAskedRun(std::string* run);
/** The run has begun here: the room's mode begins with it. Nothing for a run of one's own. */
void BeginSharedRun();
bool IsRunShared();
/** Somebody else's: what this game would keep of it isn't his. */
bool IsFollowing();
/** Whose turn it is to answer the open window is a seat of the room; -1 without a shared run. */
int GetChooserSeat();
/**
 * An answer was given here. True: it goes for this game now. False: it is another player's window, or it was sent to the host and
 * comes back from there.
 */
bool TellAnswer(int row);
/** The host is through the room `index` of this floor, or there is no way through it: told by him, and asked in the others' games. */
void TellThrough(int index);
bool IsThrough(int index);
/** Where the chooser's cursor is: told by him, and taken by the others; -1: he hasn't said. */
void TellCursor(int cursor);
int TakeCursor();

// run.cpp
/** The run as its file would have it, with everything the others need; and the way back. */
std::string PackRun();
/** An answer from the host, for the window that is open. */
void TakeAnswer(int row);

}  // namespace rogue
}  // namespace pce
