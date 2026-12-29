#pragma once
// Puts the things of a level into the map that is loaded, and knows what became of them.

#include <string>
#include <vector>

#include "level.h"

namespace pce {
namespace levels {

/** What a level can have of the map that is loaded: the kinds of its objects, and its enemies. Each once, in order. */
std::vector<std::string> ListObjects();
std::vector<std::string> ListEnemies();
/** Such a name for the player: what the game calls the enemy in battle, and an object's own name in words. */
std::u16string GetShownName(ThingType type, const std::string& name);

/**
 * Puts the thing into the map; `number` is its own in the level. A start and a spot are only places. False: the map or the
 * game doesn't have what it names. `isLasting`: it stands in the player's own game, so what the game notes about it (an
 * opened chest) is found again at the next visit. The model of an object or enemy loads by itself, over the next frames.
 */
bool Place(const Thing& thing, int number, bool isLasting = false);
/** Whether it was placed and is still there: an item that wasn't taken, an enemy that wasn't beaten. */
bool IsThere(int number);
/** Takes it out of the map. */
void TakeAway(int number);
/** Another map was loaded: what was placed went with the one before. Before the first Place on a map, and only then. */
void BeginMap();

}  // namespace levels
}  // namespace pce
