#pragma once
// Icons that the game hasn't got, for its own menus, its battle lists and the items that lie about: a new item can show a picture
// of its own instead of its look-alike's.
#include <functional>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace new_items {

/** Side of the pictures, in pixels. */
const int ICON_SIZE = 128;

/**
 * Makes the icon `name` ("ICON_PCE_..") known, or changes it. `like`: the game's icon that shows while there is no picture and where
 * none can be put. `read`: straight RGBA, ICON_SIZE by ICON_SIZE, rows from the top; false: there is none. It is asked when the
 * icon shows first. Returns the name, to be kept in a row of the item table.
 */
const char* PutIcon(const std::string& name, const char* like, std::function<bool(u8* rgba)> read);
/** The pixels of such an icon, null when the name isn't one of them or it has no picture. */
const std::vector<u8>* GetIconPixels(const char* name);

}  // namespace new_items
}  // namespace pce
