#pragma once
#include <string>

namespace pce {
namespace kit {

/**
 * The text `label` of the game's message file `file` ("tou") in its language, without tags; empty: there is none. For the texts of
 * an area that Mario isn't in: hud::GetGameText only finds those that the game has loaded. The file stays open.
 */
std::u16string GetAreaText(const char* file, const char* label);

}  // namespace kit
}  // namespace pce
