#pragma once
// A file of the GameCube version made into one of this version.

#include <string>

#include "gamecube_save.h"

namespace pce {
namespace import_saves {

/** The name of the story's event with this number in the GameCube version, such as "STG1_00" for the first of chapter 1. */
const char* FindEvent(int story);

/** Whether this version has the map the file was saved on. */
bool HasMap(const GameCubeFile& file);

/**
 * The text of a save file (save::EncodeFile makes the file of it); empty when it can't be made. It borrows the game's
 * pouch for the moment of the call, so it is for the main thread, while nothing is being saved.
 * `map` and `place`: where it begins, as the pouch names them.
 */
std::string ConvertFile(const GameCubeFile& file, std::string* map = nullptr, std::string* place = nullptr);

/** The other way round (export_gamecube.cpp): the file that is played now, as the GameCube version keeps one. */
GameCubeFile MakeGameCubeFile();

/** Where Paper Cut keeps the memory cards on this system, or nothing. */
std::string GetPaperCutFolder();
/** "File 2: Chapter 3, level 12, 10:33", or that it is empty or damaged. */
std::u16string DescribeFile(const std::u16string& name, const GameCubeFile& file);

}  // namespace import_saves
}  // namespace pce
