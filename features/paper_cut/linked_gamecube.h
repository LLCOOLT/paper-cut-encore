#pragma once
// The player's own disc of the GameCube game, linked for its music (linked_gamecube.cpp).
#include <string>

namespace linked {

/** The disc image or the folder that is linked, "" for none; it may be gone since. */
std::string GetGameCubeSource();
/** How many of its music files are there now. */
int GetGameCubeTracks();
/** Links a disc image (.iso, .gcm) or a folder with a disc's files. False: `error` says why, and what was linked stays. */
bool LinkGameCube(const std::string& path, std::string* error);
void UnlinkGameCube();

}  // namespace linked
