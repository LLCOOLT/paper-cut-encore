#pragma once
// How far the story is, as a number that can be compared. The numbers are the GameCube version's (0 to 405).

#include "types.h"

namespace story_events {

/** The number of the story's last event; 0 when none is known. */
s32 GetNow();
/** The same as the room Mario is in has it: in Paper Cut's open world every chapter has a story of its own. */
s32 GetHere();
/** The number of the event `name` ("STG1_03"), a very high one when there is no such event. */
s32 GetNumber(const char* name);
/** Whether the story is at the event `name` or past it; in an open world, the story of the event's chapter. */
bool IsAtOrPast(const char* name);
/** How many of the eight chapters are over. */
s32 CountChapters();

}  // namespace story_events
