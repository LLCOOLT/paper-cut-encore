#pragma once
// The map of all rooms, for the warp of the Practice page (features/paper_cut/world_practice.cpp).
#include <string>

namespace pce {
namespace warps {

/** The name of the area a room is in. */
std::u16string GetAreaName(const std::string& map);
bool HasAreaName(const std::string& map);
void OpenMap();

}  // namespace warps
}  // namespace pce
