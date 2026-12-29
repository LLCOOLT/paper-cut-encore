#pragma once
// The rooms this file has been in and the ways it took between them. The game keeps no such list, so it is written down here
// from the first time that a feature asks for it, in a file of its own beside the saves.

#include <string>
#include <vector>

#include "math/vector.h"

namespace explore_aids {

/** A way out of the room Mario is in. */
struct Exit {
    std::string name, nextMap;
    math::Vec3 place;
    bool isUsed;
    s32 type;  // wld::fld::maplink::LINK_TYPE_*
    bool isOpen = true;  // it can be gone by now (only FindExits looks)
};

/** A way that was taken: `to` lies in this direction of `from` (one of them -1 or 1, z towards the player). */
struct Way {
    std::string from, to;
    s32 dx, dz;
};

/** The room Mario is in, "" when none is known. */
const std::string& GetRoom();
const std::vector<Exit>& GetExits();
/** The ways out of `room`, the one that is loaded, as they are now; also while nothing is written down. */
std::vector<Exit> FindExits(const std::string& room);
/** Whether the room's way out of this name can be gone by now. */
bool IsOpen(const char* name);
const std::vector<Way>& GetWays();
/** The room's sides as far as its exits and Mario's walks show them. */
struct Bounds {
    f32 left, right, back, front;
};
const Bounds& GetBounds();

/** A room's name as the game's caption has it: "Rogueport, East". "" when it has none. */
std::u16string GetRoomName(const std::string& map);
/** A name for lists of rooms: "Rogueport 02". Rooms next to each other can have the same name, so here they have their number. */
std::u16string GetRoomNameInList(const std::string& map);

}  // namespace explore_aids
