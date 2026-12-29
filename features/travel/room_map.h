#pragma once
// The rooms of an area as a map, for travelling: where they lie to each other, as Paper Cut's own maps have them.

#include <functional>
#include <string>
#include <vector>

namespace pce {
namespace travel {

struct MapRoom {
    std::string room;
    std::u16string name;
    bool isHere = false;             // Mario is in it
    bool isUnseen = false;           // he hasn't been to it: dark, without a name
    std::function<void()> choose;    // none: he can't go there
};

/** False: the area has no map, or a room that Mario can go to isn't on it. `openList`: what the Y Button shows instead. */
bool OpenRoomMap(const std::u16string& title, const std::vector<MapRoom>& rooms, std::function<void()> openList);

/** The path of the small picture that was taken in the room; "": there is none (thumbs.cpp). */
std::string GetThumb(const std::string& room);

}  // namespace travel
}  // namespace pce
