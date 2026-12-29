#pragma once
// Paper Cut's roguelike (extern/paper_cut/include/port/rogue.h) in this game: the rules of its tour that need nothing of the
// game, with the numbers of the GameCube version (port/src/aurora/rogue_*.c). Its page, codes, unlocks, profile and history
// are Paper Cut's own code.
//
// How the mode is put together:
//   rules.cpp       this
//   run.cpp         the run: Mario's things for it, its floors, the run that is kept to go on another day, and what Paper
//                   Cut's pages ask about it
//   stops.cpp       what happens between the battles: rewards, shops, events, inns, the way ahead, Mario's badges
//   roguelike.as    walks through the floors, shows the windows that stops.cpp opens, and fights the battles
// The battles, the questions with a list and the kept belongings come from features/runs.
//
// A run is a tour. Each floor is a column of one to three stops in three lanes, and from a stop Mario can go on to those of
// the next column that are in the same lane or the one beside it.

#include <stdint.h>

#include <vector>

namespace pce {
namespace rogue {

enum Difficulty { EASY, NORMAL, HARD, OWN_RULES, DIFFICULTIES };  // ROGUE_*
enum Result { RESULT_LEFT, RESULT_WON, RESULT_LOST };                // ROGUE_LEFT..
enum Stop { STOP_NONE, STOP_FIGHT, STOP_TOUGH, STOP_SHOP, STOP_INN, STOP_EVENT, STOP_TREASURE, STOP_AREA, STOP_BOSS };
enum Event {
    EVENT_FOUNTAIN,
    EVENT_CHANCE,
    EVENT_MERCHANT,
    EVENT_TROUBLE,
    EVENT_CURSED,
    EVENT_FRIEND,
    EVENT_DOJO,     // these two need an unlock
    EVENT_BARGAIN,
    EVENTS
};
enum Unlock {  // ROGUE_UNLOCK_*
    UNLOCK_COINS,
    UNLOCK_BADGE,
    UNLOCK_BADGE_2,
    UNLOCK_PARTNER,
    UNLOCK_REVIVE,
    UNLOCK_REVIVE_2,
    UNLOCK_CHOICE,
    UNLOCK_EVENTS
};
/** The encores: each has its own rule and those of all before it. */
enum Encore {
    ENCORE_MORE_TOUGH = 1,
    ENCORE_MORE_HP,
    ENCORE_HALF_INNS,
    ENCORE_DEAR_SHOPS,
    ENCORE_BOSSES,
    ENCORE_FEWER_COINS,
    ENCORE_FEWER_CHOICES,
    ENCORE_NO_PARTNER,
    ENCORE_MORE_ATTACK,
    ENCORE_NO_LAST_INN,
    ENCORES = ENCORE_NO_LAST_INN
};

const int LANES = 3;
const int FLOORS_MAX = 30;
/** Draws that are the same for the same seed on every machine; never the game's own, which would change its battles. */
class Random {
public:
    explicit Random(uint32_t seed);
    /** From 0 to `count` - 1. */
    int next(int count);

private:
    uint32_t m_State;
};
/** For what belongs to one floor: `kind` keeps the draws of different things apart. */
Random MakeRandom(uint32_t seed, int floor, uint32_t kind);

/** One floor of the tour. */
struct Floor {
    int set = 0;      // how deep in the Pit of 100 Trials its enemies are, 0 to 9: its floors 10 * set + 1 to 10 * set + 9
    int battle = 0;   // a number to choose one of them with
    int boss = -1;    // on a boss's floor, its place in the list of bosses
    int area = -1;    // on location, its place in the list of areas
    int stops[LANES] = {STOP_NONE, STOP_NONE, STOP_NONE};
    int events[LANES] = {0, 0, 0};  // of the stops that are events
};
/** What there is to choose from: how strong each boss is (0 to 4), and at which depths each area can come. */
struct Choices {
    struct Depths {
        int from, to;
    };
    std::vector<int> bosses;
    std::vector<Depths> areas;
};
/** The floors from 1 on; place 0 is empty. */
std::vector<Floor> PlanTour(uint32_t seed, int floors, int difficulty, int encore, bool hasMoreEvents, const Choices& choices);
/** Whether a stop in `lane` can be reached from the one in `from` on the floor before. */
bool IsReachable(int from, int lane);
/** Whether `floor` uses Paper Mario 64 enemies for `mode` (0 off, 1 some, 2 every). */
bool IsPm64Floor(uint32_t seed, int floor, int floors, int mode);

/** The HP and the attack of the enemies, in percent. */
int GetHpPercent(int difficulty, int encore);
int GetAttackPercent(int difficulty, int encore);
/** How good the rewards of a floor are, 0 to 2. */
int GetTier(int floor);
/** A tier up to `highest`; the highest is the most likely. */
int DrawTier(Random* random, int highest);
/** The coins for a battle won. */
int GetCoins(uint32_t seed, int floor, int stop, int encore);
int GetSkipCoins(int floor);
int GetPrice(int price, int encore);
}  // namespace rogue
}  // namespace pce
