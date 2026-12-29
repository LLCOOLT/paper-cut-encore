#pragma once
// Paper Cut's wheel of the partners in the place of the game's (features/partner_wheel/paper_wheel.cpp).

#include "ui/hud/items.h"

/**
 * One frame of the open wheel, before the game looks at the buttons. True while Paper Cut's wheel is the chosen one: it moves the
 * cursor to the partner pointed at, and the game does with him what it always does as L is let go.
 */
bool pce_PaperWheel(ui::hud::PartySelect& wheel);
