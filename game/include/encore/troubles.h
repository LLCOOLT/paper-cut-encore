#pragma once
// The calls of features/troubles in the game's Trouble Center.

#include "types.h"

/** The player has chosen the Trouble `number` on the board, or left it (-1): before the desk looks at the one he works on. */
void pce_ChooseTrouble(s32 number);
/** Around the function that clears the marks of all Troubles: those of the others that Mario holds stay. */
void pce_KeepTroubles(bool isBefore);
/** Whether Mario holds the Trouble beside the one he works on. */
bool pce_HoldsTrouble(s32 number);
/** Whether the board shows the Trouble `number` in green: Mario can get to its place now. */
bool pce_IsTroubleNear(s32 number);
