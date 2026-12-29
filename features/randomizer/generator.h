#pragma once
// Makes a seed: which item lies at which place. It knows no game, no files and no settings, so the same text and the same
// choices give the same result everywhere; tests can run it alone.
//
// The places and their own items come from the game's data (places.h). Only things the story never asks for take part:
// badges, items, Star Pieces and Shine Sprites. So every result can be finished, and no logic is needed.

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

namespace pce {
namespace randomizer {

/** What takes part, a bit each. A place belongs to the pool of the item the game itself has there. */
enum Pool : unsigned {
    POOL_BADGES = 1,
    POOL_ITEMS = 2,
    POOL_STAR_PIECES = 4,
    POOL_SHINE_SPRITES = 8,
    POOL_PIT = 16,  // the chests of the Pit of 100 Trials too; with it, their badges need POOL_BADGES as well
    POOL_ALL = 31,
};

struct Place {
    std::string flag;  // the flag the save keeps once its item is taken; there is one place for each
    std::string map;
    std::string item;  // the game's own
    unsigned pools;    // all of these have to be chosen for the place to take part
};

/** Places given their item by the player: the numbers (GetNumber) of a place's flag and of an item. */
typedef std::vector<std::pair<uint32_t, uint32_t>> Plan;

/** A new way of making seeds gets a new number; a file keeps the one it was made with. */
const int VERSION = 1;

struct Options {
    std::string seed;
    unsigned pools = POOL_BADGES | POOL_ITEMS | POOL_STAR_PIECES | POOL_SHINE_SPRITES;
    Plan plan;
    /** For each place, whether it keeps the game's own item in this file; empty: none does. No part of a link. */
    std::vector<bool> kept;
};

enum Error {
    ERROR_NONE,
    ERROR_EMPTY,       // nothing takes part
    ERROR_PLAN_PLACE,  // the plan names a place that takes no part
    ERROR_PLAN_ITEM,   // the plan wants an item more often than there is one
};

struct Result {
    Error error = ERROR_NONE;
    std::vector<std::string> items;  // for each place; the game's own where nothing is shuffled
    std::vector<bool> isShuffled;
    int shuffled = 0;  // the places that took part
    int moved = 0;     // of those, the ones that have another item now
};

/** `places` has to be in the same order each time (sorted by their flags). */
Result Generate(const std::vector<Place>& places, const Options& options);

/** FNV-1a: the number a name has in plans and in an Archipelago world. */
uint32_t GetNumber(const std::string& name);

/** A seed's text as it is kept: capitals, digits, '-' and '~', at most SEED_LENGTH characters. */
const size_t SEED_LENGTH = 32;
std::string CleanSeed(const std::string& text);
std::string MakeSeed(uint64_t chance);

/** "PLACE.ITEM,PLACE.ITEM" with the numbers in base 36. */
std::string WritePlan(const Plan& plan);
bool ReadPlan(const std::string& text, Plan* plan);
/** A seed with a plan ends in "~" and this: 8 digits made from the plan's text. */
std::string GetPlanId(const Plan& plan);
/** The parts of a seed's text before and after the "~". */
std::string GetSeedBase(const std::string& seed);
std::string GetSeedPlanId(const std::string& seed);

/** Everything that makes a seed, to share: "PCE1-POOLS-SEED", and with a plan "|" and its text. */
std::string WriteLink(const Options& options);
bool ReadLink(const std::string& text, Options* options);

}  // namespace randomizer
}  // namespace pce
