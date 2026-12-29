#pragma once
// Star Haven's room as files of this game's kind, made on the player's device: the geometry is Paper Cut's own
// (haven_room_map.inc, a map of the GameCube game), everything around it comes from the player's copy of the game.

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace star_haven {

/** The room's name: that of its files, its entry in the game's map table and its place in the player's file. */
extern const char* const ROOM;

/** Reads a file of the game, unpacked: "map/field/hei_06.bfres". */
typedef std::function<bool(const std::string& name, std::vector<u8>* bytes)> ReadFile;

/** Makes the files in the folder; true if they are there. It takes a second or two, and nothing if they were made before. */
bool MakeFiles(const std::filesystem::path& folder, const ReadFile& read);
/** Whether they have been made by this version. */
bool HasFiles(const std::filesystem::path& folder);

/** The game's texture in the room's model file whose place each picture ("floor.picture" and so on) takes. */
struct PicturePlace {
    const char* texture;
    const char* file;
};
const std::vector<PicturePlace>& GetPictures();
/** A picture as it lies in the folder: its size, and rows of red, green, blue and alpha. */
bool ReadPictureFile(const std::filesystem::path& file, u32* width, u32* height, std::vector<u8>* pixels);

}  // namespace star_haven
}  // namespace pce
