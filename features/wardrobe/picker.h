#pragma once
// The Wardrobe's colour picker: sliders and the named colours, on the Wardrobe's own page (features/pause_tabs/wardrobe_page.cpp).

namespace pce {
namespace wardrobe {

/** Opens the page with the picker on one of Paper Cut's slots (PORT_COSMETIC_*); -1: on the first of the Wardrobe's rows. */
void OpenColourPicker(int slot = -1);

}  // namespace wardrobe
}  // namespace pce
