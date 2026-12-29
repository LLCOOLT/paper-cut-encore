#pragma once
#include <string>

#include "types.h"

namespace pce {
namespace side_jobs {

/** The point `part` of the way from one entrance of the map Mario is on to another. False: it has no such entrances. */
bool FindPlace(const char* from, const char* to, f32 part, f32* x, f32* y, f32* z);

/** The place of a map by the game's own caption of it, such as "Shhwonk Fortress". */
std::string GetPlaceName(const char* map);

/** Whether the battle with this name begins by walking into an enemy. */
bool IsFieldBattle(const char* name);

const int CHAPTER_COUNT = 8;
/** The events that end the chapters 1 to 8. */
extern const char* const CHAPTER_ENDS[CHAPTER_COUNT];

}  // namespace side_jobs
}  // namespace pce
