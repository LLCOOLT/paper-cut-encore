#pragma once
// The game's own picture of an item on the icon of a list's row (ListRow::icon).

namespace gfx {
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx

namespace pce {
namespace game_ui {

/** `item`: "ITEM_...". False: the item has no picture. */
bool PutItemOnIcon(::gfx::models::DefaultObj* icon, const char* item);

}  // namespace game_ui
}  // namespace pce
