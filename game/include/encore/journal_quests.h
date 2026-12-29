#pragma once
// Paper Cut's map pins, quests and "where next" in the Journal (features/paper_cut/journal_quests.cpp).
#include "types.h"

namespace ui {
namespace hud {
struct WinWork;
}  // namespace hud
}  // namespace ui

/** One frame of the Journal's map with these keys pressed; returns those that are left for the map. */
u32 pce_JournalPins(ui::hud::WinWork* wp, u32 trigger);

/** One frame of the choice of the Journal's pages: its key for the hint. */
void pce_JournalHint(ui::hud::WinWork* wp);
