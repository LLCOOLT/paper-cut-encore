#pragma once
// The game's state in the hands of a tool: the player's file as a text, a new start on any map, the random numbers, and a
// number that tells whether two games are in step. Everything is for the main thread.

#include <functional>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace tools {

/** Runs `work` as soon as Mario stands on the field and every menu is closed. The title screen forgets it. */
void WhenFree(std::function<void()> work);

/** Where Mario stands, as the game names an entrance: "*x,y,z,angle". Empty when he is not on the field. */
std::string GetPlace();

/**
 * The player's file (the pouch and all story flags) as the save has it. A game started from it begins on the map and the
 * place Mario is at now.
 */
std::string KeepFile();
/** Whether the text is such a file. */
bool IsFile(const std::string& file);
/** Takes over a file that KeepFile or the game's save wrote. False: it is none, and nothing changed. */
bool PutFile(const std::string& file);
/** Reads a save file of the game (as on the console, encrypted) at `path`; empty when it can't be read. */
std::string ReadSaveFile(const std::string& path);

/**
 * Ends the map or the battle and starts the game's scene again, as after loading a file. `change` runs in between, when
 * nothing of the old map is left; then the map and the entrance are read from the file. False: not now.
 */
bool Restart(std::function<void()> change);
/** Whether a new start is asked for and has not come yet. */
bool IsRestarting();

/** The entrances of a map by their names; none when there is no such map. */
std::vector<std::string> GetEntrances(const std::string& map);
/** The names of all maps. */
std::vector<std::string> GetMaps();

/** The game's random numbers from here on follow from `seed`. The sounds have their own. */
void SeedRandom(u32 seed);
/** The next random number, without using it up. */
u32 PeekRandom();

/** A number made of Mario's place, the map, the story and what he has: two games in step have the same. */
u32 GetFingerprint();

}  // namespace tools
}  // namespace pce
