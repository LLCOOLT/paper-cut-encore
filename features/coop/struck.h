#pragma once
// A block or a switch that somebody other than this game's Mario has struck.

#include "types.h"

namespace wld {
namespace chr {
class Chr;
}
}  // namespace wld

namespace pce {
namespace coop {

/**
 * `thing` counts as touched at `place` (HIT_PLACE_FLAG_...) for a few frames. The scripts of save blocks, chests and switches ask who
 * touched them, and would only let them wobble without that.
 */
void SetStruck(wld::chr::Chr* thing, u32 place);

}  // namespace coop
}  // namespace pce
