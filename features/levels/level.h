#pragma once
// A level of the player's own as data and as the text of a file. Nothing here knows this game: names of rooms, objects,
// enemies and items are only names, and whoever places them looks whether they exist.
//
// The text, one thing in each line (x, y, z, the angle in degrees, then the name, which may hold blanks):
//
//     ENCORELEVEL1
//     name=My level
//     story=STG1_10            the story's event it is played at
//     goal=reach               free, reach, coins, items, defeat or survive
//     count=0                  how many coins or items
//     time=0                   the limit in seconds, 0 for none; how long to last for "survive"
//     room=gor_01              what follows is in this room
//     start=0.00 0.00 0.00 90.0
//     object=1.50 0.00 2.00 0.0 NAME       and so on: enemy, item, coin, spot (the goal)

#include <string>
#include <vector>

namespace pce {
namespace levels {

enum ThingType { THING_START, THING_SPOT, THING_COIN, THING_ITEM, THING_OBJECT, THING_ENEMY, THING_TYPE_COUNT };

struct Thing {
    ThingType type = THING_COIN;
    float x = 0.0f, y = 0.0f, z = 0.0f, angle = 0.0f;
    std::string name;  // of the item, the object's kind or the enemy; empty for the other types
};

struct Room {
    std::string map;
    std::vector<Thing> things;
};

enum Goal { GOAL_FREE, GOAL_REACH, GOAL_COINS, GOAL_ITEMS, GOAL_DEFEAT, GOAL_SURVIVE, GOAL_COUNT };

const size_t ROOMS_MAX = 8;
const size_t THINGS_MAX = 96;  // in one room
const int COUNT_MAX = 999;
const int TIME_MAX = 3600;
#ifdef NAME_MAX
#undef NAME_MAX
#endif
const size_t NAME_MAX = 31;  // in bytes

struct Level {
    std::string name;
    std::string story;
    Goal goal = GOAL_REACH;
    int count = 0;
    int time = 0;
    std::vector<Room> rooms;

    Room* findRoom(const std::string& map);
    const Room* findRoom(const std::string& map) const { return const_cast<Level*>(this)->findRoom(map); }
    /** The start and its room; null when there is none yet. */
    const Thing* findStart(const Room** room) const;
    int countThings(ThingType type) const;
};

/** What keeps the level from being played, or null: "start", "spot", "coins", "items", "enemies" or "time". */
const char* FindLack(const Level& level);

std::string Write(const Level& level);
/** False when that is no level, is damaged, or holds more than a level may. `level` is only changed by a whole one. */
bool Read(const std::string& text, Level* level);

}  // namespace levels
}  // namespace pce
