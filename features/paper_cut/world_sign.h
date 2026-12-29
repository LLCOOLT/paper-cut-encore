#pragma once
// Pictures for the things of an open world that are no items of the game (world_sign.cpp).

namespace pce {
namespace paper_cut {

/** The thing `id` (new_items/items.h) shows the sign of another world. */
void PutSign(const char* id);
/** It shows the game's icon of this name. */
void PutPicture(const char* id, const char* icon);

}  // namespace paper_cut
}  // namespace pce
