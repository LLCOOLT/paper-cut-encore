#pragma once
// The one thing Paper Cut's shared files ask the GameCube's picture for: how many of its 60 pictures a second have gone by.
#include <dolphin/types.h>

#ifdef __cplusplus
extern "C" {
#endif
/** Counts the game's frames, 60 a second whatever the screen's rate; stands still while the game does. */
u32 VIGetRetraceCount(void);
#ifdef __cplusplus
}
#endif
