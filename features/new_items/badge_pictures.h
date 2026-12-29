#pragma once
// Pictures for badges that the game hasn't got, made of the game's own ones as they are asked for.

#include <string>

namespace pce {
namespace new_items {

/** The badge `id` shows the first badge's picture above the diagonal and the second one's below, with the light line of a fold between. */
void ShowFolded(const std::string& id, const std::string& first, const std::string& second);

/** The badge `id` shows the picture of `like` with its colours turned by so many degrees; grey and white stay. */
void ShowTurned(const std::string& id, const std::string& like, float degrees);

}  // namespace new_items
}  // namespace pce
