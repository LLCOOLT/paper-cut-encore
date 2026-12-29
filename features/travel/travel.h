#pragma once
// The rooms Mario has been to, for travelling. The game itself doesn't keep them, so they are written
// to travel.txt in the save folder as he goes, for each file on its own.

#include <map>
#include <string>
#include <vector>

namespace pce {
namespace travel {

/** A way out of a room, by the game's name for it, and the room behind it. */
struct Way {
    std::string name, room;
    bool isUsed = false;  // Mario has come or gone by it
};
struct Room {
    std::string entrance;  // a way in that starts no scene
    std::vector<Way> ways;
};

/** By the game's names for the rooms, such as "gor_01". */
const std::map<std::string, Room>& GetRooms();
/** Where Mario is, or nothing. */
std::string GetRoom();
/** What is before the '_' of a room's name. */
std::string GetArea(const std::string& room);
std::u16string GetAreaName(const std::string& room);

/** Whether the story lets Mario out of where he is, for a mode. */
bool CanLeave();
/** Why no trip can begin here now, in English, or null. A trip goes from more places than a mode. */
const char* GetRefusal();
bool IsKnownTown(const std::string& room);
void RequestTravel(const std::string& room, const std::string& entrance);
/** The list of the rooms that Mario has been to in a place of the Journal's map ("gor"). False: he can go to none there. */
bool OpenPlace(const std::string& place);
/** Whether Mario is in this place of the Journal's map. */
bool IsIn(const std::string& place);
bool HasRooms(const std::string& place);
/** Whether Mario can get to the room now: he has been there and the story lets him walk there. */
bool CanReach(const std::string& room);

}  // namespace travel
}  // namespace pce
