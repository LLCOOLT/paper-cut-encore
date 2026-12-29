#pragma once
// The Journal's page of quests, and what other features tell it.
#include <string>
#include <vector>

#include "game_ui/game_ui.h"

namespace pce {
namespace journal_quests {
/** Whether the player has "Map pins and quests" on. */
bool IsOn();
/** "Where next: ...", the place where the story goes on; only while a file is played. */
std::string GetNextStep();
/** The page: the story's next step, the Troubles that are held, and what is left to find. */
void Open();
/** The adventure book's rows for the randomizer's places, while a seed is played, and for what was said last. */
std::vector<game_ui::ListRow> MakeMoreRows();
}  // namespace journal_quests

// (weak: null in a program without them)
namespace side_jobs {
/** The area of this week's treasure once its map has been seen, and until it is dug up; "" otherwise. */
std::string GetTreasureArea();
}  // namespace side_jobs
}  // namespace pce
