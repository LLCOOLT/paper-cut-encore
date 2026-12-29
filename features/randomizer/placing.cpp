// What lies at a place in this folder's own words. The seeds are Paper Cut's (features/paper_cut/world_placing.cpp), which
// reads the places of this folder (places.h) and writes the items into the maps.
#include "placing.h"

#include "places.h"

namespace pce {
namespace randomizer {

std::string GetLying(size_t place) { return GetTable().places[place].item; }

}  // namespace randomizer
}  // namespace pce
