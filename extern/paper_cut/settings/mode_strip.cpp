// The Modes tab's strip (mode_strip.h): one table of every mode's page and its row there. No game here.
#include "mode_strip.h"

#include "port/modes_hub.h"

#include <cstring>

namespace modestrip {

const Page kPages[] = {
    {"Party", "Versus battle", "versus", kNone, false},
    {"Party", "Glitz Pit Showdown", "versus", kNone, false}, // (a night of Versus bouts: Versus battle's switch)
    {"Party", "Raid boss", "raid", kRaid, false},
    {"Party", "Quiz party", "quiz", kNone, false},
    {"Party", "Bingo", "bingo", kNone, false},
    {"Party", "Tattle cards", "cards", kDeck, false},
    {"Party", "Pit of 100 Trials in co-op", "pit_coop", kPit, false},
    {"Party", "Dungeon master", "dungeon_master", kTwoPlayers, false},
    {"Battles", "Boss rush", "boss_rush", kNone, false},
    {"Battles", "Boss refights", "refights", kBoss, false},
    {"Battles", "Endless Glitz Pit", "endless_pit", kGlitz, false},
    {"Battles", "Glitz Pit career", "career", kNone, false},
    {"Battles", "Exhibition matches", "exhibitions", kTeam, false},
    {"Battles", "Battle puzzles", "puzzles", kNone, false},
    {"Battles", "Action-command dojo", "dojo", kNone, false},
    {"Battles", "Pit of 1000", "pit1000", kPit, false},
    {"Runs", "Roguelike", "rogue", kNone, false},
    {"Runs", "The Paper Tower", "paper_tower", kFinished, false},
    {"Runs", "Ghost races", "ghost_races", kGhost, false},
    {"Runs", "Time trials", "time_trials", kNone, false},
    {"Runs", "Leaderboards", "leaderboards", kNone, false},
    {"Story", "Chapter select", "chapters", kFinished, false},
    {"Story", "Trophy room", "trophy_room", kNone, false},
    {"Story", "Curtain call and Wrapped", "curtain_call", kCredits, false},
    {"Story", "Your Troubles", "troubles", kNone, false},
    {"Daily", "Box Office", "box_office", kNone, false},
    {"Daily", "This week", "this_week", kNone, false},
    {"Daily", "This week", "daily_seed", kNone, true},
    {"Daily", "Daily shop specials", nullptr, kNone, false},
};
const int kPageCount = static_cast<int>(sizeof(kPages) / sizeof(kPages[0]));

int pageOfRow(const char* row) {
  for (int i = 0; row != nullptr && i < kPageCount; i++) {
    if (!kPages[i].inside && std::strcmp(kPages[i].row, row) == 0) {
      return i;
    }
  }
  return -1;
}

int pageOfId(const char* id) {
  for (int i = 0; id != nullptr && i < kPageCount; i++) {
    if (kPages[i].id != nullptr && std::strcmp(kPages[i].id, id) == 0) {
      return i;
    }
  }
  return -1;
}

} // namespace modestrip

using namespace modestrip;

extern "C" const char* portModeStripPage(const char* id) {
  const int i = pageOfId(id);
  return i >= 0 ? kPages[i].page : nullptr;
}

extern "C" const char* portModeStripRow(const char* id) {
  const int i = pageOfId(id);
  return i >= 0 ? kPages[i].row : nullptr;
}

extern "C" const char* portModeIdOfRow(const char* row) {
  const int i = pageOfRow(row);
  return i >= 0 ? kPages[i].id : nullptr;
}
