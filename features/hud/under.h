#pragma once
// For what belongs to the picture behind the windows: names over figures, arrows at places, notes on the ground.
#include <functional>

#include "hud.h"

namespace pce {
namespace hud {

/** As a Painter, but before all of them, so that every window that a painter draws lies over it. */
class UnderPainter {
public:
    explicit UnderPainter(std::function<void(Canvas&)> paint, const char* file = __builtin_FILE());
};

}  // namespace hud
}  // namespace pce
