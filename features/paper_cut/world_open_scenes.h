#pragma once
// The open world's single scenes (world_open_scenes.cpp).

namespace pce {
namespace paper_cut {

/** Who speaks now says this next, in place of the line that the scene has for a "no". */
void SayNext(const char* text);
/** The same with a line of the game's own. */
void SayNextLine(const char* label);
/** Whether Doopliss's first fight may begin. If not, the player is asked. */
bool MayFightDoopliss();
/** Before the scripts of a room begin. */
void PrepareRoom();
/** Archipelago counts what lies in Grubba's office as open after the first match. */
bool IsOfficeOpen();

}  // namespace paper_cut
}  // namespace pce
