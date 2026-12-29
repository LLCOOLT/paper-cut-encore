#pragma once
// While a run is recorded or played again (features/replays) the game has to go the same way from the same start, step by step. These
// are the places where it would not: the console's clock, files that are read while the game goes on, scripts on several threads, and
// what a device's speed or its sound decide. While no run is recorded or played, each of them gives back what it got.

#include <time.h>

#include "types.h"

/** Whether a run is recorded or played again. */
bool pce_IsSteady();

/** The console's clock in ticks: `live`, or one that goes on by a step's length in every step. */
s64 pce_GetSteadyTick(s64 live);
/** The same for a clock in milliseconds. */
s64 pce_GetSteadyMilliseconds(s64 live);
/** The time of day; in a run that plays again it is the recording's. */
time_t pce_GetTime();

/** A number for a random row of one's own: `live`, or one of the game's own random numbers. */
u32 pce_GetSeed(u32 live);

/** Whether the frame has time left for more work, `isLeft` as the clock says. */
bool pce_HasTimeLeft(bool isLeft);

/**
 * What a device answers in its own time: whether a sound has loaded or still plays, where a piece of music is. The recording keeps
 * the answer, and a run that plays again gets the recording's. Only for what every run asks in the same order.
 */
s32 pce_KeepAnswer(s32 live);

/** The field's clock and the counters that go on from one file to the next begin anew (sys/time/manager.cpp). */
void pce_ResetClocks();
/** Waits until the files that were asked for are read, and sets them up (fs/manager.cpp). */
void pce_FinishLoads();
