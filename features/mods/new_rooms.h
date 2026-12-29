#pragma once
#include <string>

namespace fs {
class Elf;
}

namespace wld {
namespace fld {
namespace gmap {
struct MapData;
}
}  // namespace fld
}  // namespace wld

namespace pce {
namespace mods {

/** Gives the game a room of ours, whose texts have to stay. False: the game's table isn't there yet. */
bool AddRoom(const wld::fld::gmap::MapData& row);

/** Called for each file with tables, when it was loaded and when its memory goes (new_rooms.cpp). */
void AddNewRooms(const fs::Elf* elf, const char* path);
void ForgetNewRooms(const fs::Elf* elf);

/** The game's room whose model a room of a mod has; any other name is given back. Any thread. */
std::string GetModelRoom(const std::string& name);

}  // namespace mods
}  // namespace pce

/** The table that stands in the place of the file's own (fs::Elf::getSymbol), or null. Any thread. */
void* pce_FindMadeTable(const fs::Elf* elf, const char* name);
