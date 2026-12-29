#pragma once
// A Trouble that a player has written, and its code. The codes are the GameCube version's, so that friends with either
// version can pass them to each other.

#include <string>
#include <vector>

namespace pce {
namespace troubles {

struct Requester {
    const char* label;
    const char* model;
    const char* map;
    int x, y, z;  // in the GameCube version's units
};
struct Place {
    const char* label;
    const char* map;
    bool hasSpot;  // a place of its own for a hidden item
    int x, y, z;
};

// A code holds places in these lists, so that they only grow at their ends.
extern const std::vector<Requester> REQUESTERS;
extern const std::vector<Place> PLACES;
extern const std::vector<const char*> ITEMS;
extern const std::vector<const char*> BADGES;
extern const std::vector<const char*> ENEMIES;
const int LINE_COUNT = 8;  // greetings, reasons and thanks each

enum Goal { GOAL_DELIVER, GOAL_DEFEAT, GOAL_REACH, GOAL_FIND, GOAL_COUNT };
enum Reward { REWARD_COINS, REWARD_ITEM, REWARD_BADGE, REWARD_COUNT };

struct Trouble {
    int requester = 0;
    int goal = GOAL_DELIVER;
    int target = 0;  // the item, the enemy or the place
    int count = 1;   // of enemies
    int place = 0;   // of a hidden item
    bool isOwnSpot = false;
    int x = 0, y = 0, z = 0;
    int reward = REWARD_COINS;
    int value = 20;  // coins, or the place in the list
    int greeting = 0, reason = 0, thanks = 0;
};
const int MAX_COUNT = 20, MAX_COINS = 100;

/** False when the Trouble can't be: something isn't in its list. */
bool IsSound(const Trouble& trouble);
std::string Encode(const Trouble& trouble);
/** Finds a code in the text. False: there is none, or it has a mistake. */
bool Decode(const std::string& text, Trouble* trouble);

/** The list of the players' Troubles, once Mario can walk; nothing while Player Troubles is off or there is none. */
void OpenBoardSoon();

}  // namespace troubles
}  // namespace pce
