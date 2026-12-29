#pragma once
// The badges with a star (favourites.cpp), for the lists that show them.
#include <string>

namespace pce {
namespace badge_sets {

/** Whether there are stars at all: a setting. */
bool HasFavourites();
bool IsFavourite(const std::string& badge);
/** Gives the badge its star or takes it off. */
void SwitchFavourite(const std::string& badge);

}  // namespace badge_sets
}  // namespace pce
