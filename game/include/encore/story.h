#pragma once
// The names and numbers of the story's events, for the features ("STG1_00" is the beginning of chapter 1).

#include "types.h"

namespace pouch {

/** The number of the event called `name`, or -1 when there is none. The numbers grow with the story. */
s32 pce_FindStoryEvent(const char* name);
/** The name of the event `no`, "" when there is none. */
const char* pce_GetStoryEvent(s32 no);

/** Whether a room should play its scene from before the event `name` once more, though the story is past it. */
bool pce_PlaysAgainBefore(const char* name);

}  // namespace pouch
