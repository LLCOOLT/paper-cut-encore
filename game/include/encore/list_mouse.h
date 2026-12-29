#pragma once
// The mouse and the finger in the lists that open outside the Start menu (features/menu_mouse/lists.cpp).

#include "types.h"

namespace ui {
class BindModel;
class Layer;
namespace hud {
struct SelectWork;
class UseItem;
}  // namespace hud
}  // namespace ui

/** The entry the pointer is on in a window of goods, or the one the cursor is on; `finger` is the layer of its hand. */
s32 pce_PointSelectWindow(const ui::hud::SelectWork* work, const ui::Layer& finger);
/** The same for whom an item is used on: Mario is 0. */
s32 pce_PointUseItem(ui::hud::UseItem* window);
/** A list has set its scroll bar: it can be dragged (features/menu_mouse/start_menu.cpp). */
void pce_NoteScrollBar(const ui::BindModel* bar, s32 count, s32 visible);
