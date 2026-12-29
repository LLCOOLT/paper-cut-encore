#pragma once
// Where the player is in the story, in English, and what the game itself calls its areas.

#include <string>

namespace pce {
namespace shared {

/** The area of a map, such as "Glitzville" for "tou_03"; empty for a map without one. */
std::string GetAreaName(const std::string& map);
/**
 * The area of a map as the game writes it on its own map and beside a kept save, in its language; empty for an area without a name
 * there and before the game's texts are loaded.
 */
std::u16string GetGameAreaName(const std::string& map);
/** "Prologue", "Chapter 3" or "Post-game", by the file being played; empty when that isn't known. */
std::string GetChapterName();

}  // namespace shared
}  // namespace pce
