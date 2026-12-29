#pragma once
// Where the places of Paper Cut's randomizer (archipelago/ttyd_ap_data.h) are in this game, and what the seed of this run
// has there. Paper Cut writes a seed into the words of the GameCube game's scripts and shops. This game has no such words;
// it is given some of its own, by the same names, and what the seed leaves in them is read here.

#include <string>
#include <vector>

#include "randomizer/places.h"

namespace pce {
namespace paper_cut {

/** Whether a seed was applied as the program began. */
bool HasSeed();

/** Reads the seed's items for the maps of the area `area` ("gor"); once for each map that is loaded. */
void ReadArea(const std::string& area);

/** The item the seed has at a spot of the area read last; null: the game's own, or no place of the seed's. */
const char* GetSeedItem(const std::string& map, const std::string& name, randomizer::Spot::Table table);

/** The seed's item and price for the shelf of the shop in `map` that sells `own`, and the flag of this game to set when it is
 * sold for the first time, "" for none; `isSoldOut`: the shelf is empty then. False: it stays as it is. */
bool GetSeedShelf(const std::string& map, const std::string& own, std::string* item, int* price, std::string* flag, bool* isSoldOut);

/** What the seed has in place of the item `own` that a scene hands over in `map`, or `own` itself, and the flag of this game to
 * set when Mario has it; null: no place, or emptied already. `isSold`: the scene gives its own thing again after that. */
const char* GetSceneItem(const std::string& map, const std::string& own, std::string* flag, bool* isSold);

/** Whether something else than its Crystal Star waits at the end of the chapter. */
bool KeepsStar(int chapter);
/** The words of a chapter's end for what was there ("You got ..!"), or the same label. */
const char* GetStarLine(const char* label);
/** Mario takes `id`: true when it was a Crystal Star that came without its scene, with its Star Power. */
bool TakeStar(const char* id);

/** What the seed has where the partner joins, a thing or another partner, and the flag to set for it; null: himself. */
const char* GetPartnerGift(int partner, std::string* flag);

/** Whether the place with this index in the seeds' table was emptied, and its English name ("Petalburg Eastside: Mega Rush P"). */
bool IsPlaceFound(int index);
std::string GetPlaceName(int index);

/** Every spot that is a place of Paper Cut's. */
const std::vector<const randomizer::AnySpot*>& GetSeedSpots();

/** Whether the place with this saved flag of the GameCube game was emptied; false too when it isn't one of this game's. */
bool IsPlaceEmptied(int flag);
/** Notes that it was, or wasn't. */
void SetPlaceEmptied(int flag, bool isEmptied);
/** The largest value the emptied places give this word of the GameCube game; 0: none. */
int GetPlaceWord(int word);

/** What lies in place of an item in all of the seed's items: the name of the coin for the coins' own numbers, or an item's. */
const char* FindSeedItemName(int number, long long place = -1);

}  // namespace paper_cut
}  // namespace pce
