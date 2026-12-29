#pragma once
// Paper Cut's day and night (its rows, hours, rooms and colours: port/daynight.h): outdoor rooms get morning, sunset and a
// starry night. Only the look changes; nothing in the game reads the hour.
//
//   day_night.cpp  this game's side: whether the room takes part now, sleeping, the hour shown on the screen
//   windows.cpp    the sky behind the windows and the shafts of light inside
//   scene_look     hands the colours to the pass over the finished scene (pce/look.h)
//
// For testing: TTYD_DAYNIGHT_HOUR=21.5 holds the look at an hour.

#include "types.h"

namespace pce {
namespace day_night {

/** How everything looks at an hour, in the order of Paper Cut's list (PORT_DAYNIGHT_LOOK). */
struct Colors {
    float light[3], shadow[3], lift[3];
    float saturation;
    float glow[3], glowAmount;
    float sky[3], skyAmount;
    float haze, keep, stars;
};

/** What the scene takes of the time of day now. */
struct Look {
    float weight;    // 0: nothing
    float nearShare; // 0: only what is seen through the windows
    bool isForest;
    Colors colors;
};
Look GetLook();
/**
 * How far the light that comes in through windows has gone with the day (0 to 1), and how far that is dusk's. False: the
 * room has none, or it is day.
 */
bool GetWindowLight(float* fade, float* dusk);
/** The sun's beams, which are effects of the room: those called so grow dim and cool with the hour. */
void DimBeam(const char* effect, float* color);

/** While Mario is on `map` it is this hour there, also with the time of day switched off. "": no longer. */
void HoldHour(const char* map, float hour);

/** A door shows the inside of `house` and blacks out the street, or it is over with that. */
void OnHouse(const char* house, bool isInside);
/** Whether such a door shows an inside now. */
bool IsInHouse();

/** The running script starts the fade `fade` of so many milliseconds on `channel`. */
void OnScriptFade(s32 channel, const char* fade, s32 milliseconds);

}  // namespace day_night
}  // namespace pce
