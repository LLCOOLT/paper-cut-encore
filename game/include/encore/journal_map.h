#pragma once
// The keys on the Journal's map (features/paper_cut/world_journal_map.cpp): fast travel, the special places, the way home.
#include "types.h"

/** The keys pressed there (ui/hud/win_root.h), as the map shall take them: those that close the menu where a trip begins. */
u32 pce_JournalMapKeys(u32 trigger);

/** The place under the map's cursor, by its area ("gor"), or null. */
void pce_JournalMapPlace(const char* area);
