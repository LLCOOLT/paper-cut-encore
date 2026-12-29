#pragma once
// A place given to a controller on purpose, from a page and not by its plus.

namespace pce {
namespace coop {

/** `player` (1 to 3) plays on the controller `pad` (pce/pads.h), which is nobody else's then. */
void Join(int player, int pad);

}  // namespace coop
}  // namespace pce
