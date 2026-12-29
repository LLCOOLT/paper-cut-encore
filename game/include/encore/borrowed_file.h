#pragma once
// A play that borrows a place of the file list (features/import_saves/borrowed.cpp): a save warp and a named state go on
// as file 4, which can be a game of the player's own. Nothing writes over that one by itself; a Save Block does.

#include <types.h>

/** What is played from now on isn't the file of the place `slot`, though it has that number. */
void pce_BorrowFile(s32 slot);

/** The play hasn't been saved to its place yet, so what the save layer read last is of another file. */
bool pce_IsFileCopy();

/** The same, and the place has a file of the player's own. */
bool pce_IsFileBorrowed();

/** The place `slot` is about to be written with what is played. */
void pce_FileIsWritten(s32 slot);
