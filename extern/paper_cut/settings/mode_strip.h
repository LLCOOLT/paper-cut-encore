// The Modes tab's strip: every mode's page and row there and what it needs (mode_strip.cpp). For mode_pages.cpp, which
// makes the pages' rows; everybody else asks port/modes_hub.h's portModeStripPage and its like.
#pragma once

namespace modestrip {

// what a mode needs: the value on the row's right, and the help box's sentence (each start's own standing check,
// in its own file: a story point, a finished file, players; never what only holds for a moment, as "not indoors")
enum NeedKind {
  kNone,
  kTwoPlayers, // (dungeon_master.cpp: the enemies' side is another player's)
  kRaid,       // (raid_aurora.c: two players or more, unless Raid boss 2.0 is on)
  kDeck,       // (cards_aurora.c: five enemies tattled make a deck)
  kPit,        // (pit_coop_aurora.c's portPitCoopUnlocked: the Pit found, or chapter 2 done)
  kBoss,       // (modes_aurora.c's portModeBossBeaten: each boss once it is beaten in the story)
  kGlitz,      // (modes_aurora.c's portModePitUnlocked: the story's Glitz Pit done)
  kTeam,       // (exhibition_aurora.c: a team ranked below Mario)
  kFinished,   // (chapters_aurora.c's portChapterSelectUnlocked, postgame.h's portTowerUnlocked)
  kCredits,    // (curtain_call_aurora.c's portCurtainOpen)
  kGhost,      // (replay.cpp: a replay with a ghost to race)
  kNeedCount
};

// Every row of the strip's five pages of modes, in the strip's order (the sixth page, Shown, holds the checklist
// and Modes in the world). id: the mode's (settings_layout.cpp's kModes), or nullptr for a row with a page but no
// switch on the Modes shown list. inside: the mode has no row of its own; it is on this row's page.
struct Page {
  const char* page;
  const char* row;
  const char* id;
  NeedKind need;
  bool inside;
};
extern const Page kPages[];
extern const int kPageCount;

// the place in kPages of a row by its label, or of a mode by its id; -1: none
int pageOfRow(const char* row);
int pageOfId(const char* id);

} // namespace modestrip
