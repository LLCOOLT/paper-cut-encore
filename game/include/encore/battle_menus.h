#pragma once
// The size of a battle's menus (features/hud_size/battle_menus.cpp): Paper Cut's "HUD size" and "Large text".
#include "types.h"

namespace wld {
namespace btl {
namespace ui {
class UICommandList;
class UIRingCommand;
class UIEnemyName;
class UILayer;
}  // namespace ui
}  // namespace btl
}  // namespace wld

/** The list's rows, their cursor and arrow and what cuts them off are in place for this frame: makes them larger or smaller. */
void pce_SizeCommandList(wld::btl::ui::UICommandList* list);

/** The same for the `count` commands of the ring. */
void pce_SizeCommandRing(wld::btl::ui::UIRingCommand* ring, s32 count);

/** The strips while a target is chosen: the move's on the left, and the places of the names on the right. */
void pce_SizeTargets(wld::btl::ui::UIEnemyName* names);

/** One of those names, which has its place for this frame. */
void pce_SizeTargetName(wld::btl::ui::UILayer* name);
