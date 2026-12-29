#pragma once
// The seed a file is played with. The save itself carries it, in number switches with names of their own, so it stays with
// the file wherever that goes; the game passes over switches it doesn't know. The next new file's seed is a line in
// randomizer_seed.txt, and plans and logs are files next to it.

#include <string>

#include "generator.h"

namespace pce {
namespace randomizer {

/** What the open file is played with. */
struct Game {
    Options options;
    Result result;
    bool isFromServer = false;  // another feature filled the places (SetSource), so there is no seed's text
};
/** Null when no file is open, or it isn't randomized. Made again only when another file is opened. */
const Game* GetGame();

/** Another way to fill the places of the open file. It is asked first, and returns null for a file that isn't its own. */
void SetSource(const Game* (*source)());

/** Whether the story hasn't left the ship yet, where nothing can be found. */
bool IsNewFile();

/**
 * Randomizes the open file with the options and the next seed. Places that were found already keep their item, and with
 * `isRoomMade` those of the room Mario is in too, since their items are there already.
 */
Error StartGame(bool isRoomMade);

/** What the next file gets: the player's choices, the seed (made now if there is none) and its plan. */
Options GetNextOptions();
void SetNextSeed(const std::string& seed);
void SetNextPlan(const Plan& plan);
/** Takes over everything of a shared link. False: it isn't one. */
bool UseLink(const std::string& link);

/** The label of the text that explains the error. */
const char* GetErrorLabel(Error error);

/** Whether the save says that the place's item has been taken. */
bool IsFound(size_t place);
int CountFound(const Game& game);

}  // namespace randomizer
}  // namespace pce
