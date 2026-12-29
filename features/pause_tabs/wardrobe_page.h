#pragma once
// The Wardrobe, on the sheet of the game's own page for the partners: whoever is dressed stands between its curtains, and Paper
// Cut's rows (port/wardrobe_rows.h) are the game's own buttons below. Its colour picker is a part of it: three of the menu's
// sliders with the named colours under them.

namespace pce {
namespace wardrobe_page {

/** Opens it at the rows under this heading (English), or null: at the first. */
void Open(const char* section);
bool IsOpen();

}  // namespace wardrobe_page
}  // namespace pce
