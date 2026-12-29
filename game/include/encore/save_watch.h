#pragma once
// Whether the player's file really got onto the disk. The game's Save Block says "Saved!" in any case.

/** On the save thread: slot `slot` was written, or not, with what the save layer said of it (features/save_notice). */
void pce_SaveIsWritten(int slot, bool isGood, unsigned result);
/** A Save Block (or the end of the story) asks for a save, and its save thread is done. */
void pce_SaveIsAsked();
void pce_SaveIsDone();
