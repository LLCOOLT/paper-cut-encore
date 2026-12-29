// Each mode's own page (0.6.0: the Start menu's Modes tab, a strip of six pages, each mode one row that opens its
// page; port/include/port/modes_hub.h). One table for every mode: the strip page it is on, its row there and what
// it needs to start. From it come the three rows every mode's page ends with, after its own start buttons and
// options:
//   Needs           what the mode needs before it can start (its own start's standing checks), or nothing
//   Also at         its host in the world (port/src/aurora/world_entrances_aurora.c's table), when one offers it
//   Hide this mode  the mode's own on/off turned off: the key the Modes shown checklist sets (mode_switches.cpp)
// The rows are a form's rows (port/include/port/pause_forms.h), so the pad's A, a key, a click and a tap reach
// them as they reach any form row; the page's builder (port/src/aurora/pause_settings_aurora.c) asks for them by
// the page's row (portModePageRows) and gives them this file's form (portModePageForm).
#include "../mode_strip.h"
#include "port/labs.h"
#include "port/modes_hub.h"
#include "port/pause_forms.h"
#include "port/raid.h"

#include <cstdio>
#include <cstring>

// the game's half (port/include/port/world_entrances.h): who offers a mode in the world and where, NULL no one
extern "C" const char* portWorldEntranceHostOf(const char* modeId);

using namespace modestrip; // (the strip: mode_strip.cpp)

namespace {

struct Need {
  const char* value;
  const char* note;
};
const Need kNeeds[kNeedCount] = {
    {"nothing", "It needs nothing: it can start on any file."},
    {"2 players", "It needs a second player: another controller here, or a guest online."},
    {"2 players or more", "It needs two players or more: online, a second controller, or Brothers mode's Luigi."},
    {"5 enemies tattled", "It needs a deck: Tattle at least five enemies first."},
    {"The Pit found", "It opens once this file has found the Pit of 100 Trials, or after chapter 2."},
    {"A boss beaten", "Each boss can be fought again once this file has beaten it in the story."},
    {"Chapter 3 done", "It opens once the story's Glitz Pit is done (chapter 3)."},
    {"A team beaten", "It needs a Glitz Pit team ranked below Mario: beat one in the story's Glitz Pit first."},
    {"A finished file", "It opens once this file has finished the game."},
    {"A finished file", "It opens once this file has seen the credits."},
    {"A ghost to race", "It needs a replay with a ghost: record one, or watch a leaderboard run to its end."},
};


constexpr const char* kAlsoNote = "Its host in the world offers it too, while Modes in the world is on.";
constexpr const char* kHideNote = "Takes this mode off the Modes tab, and away from its host in the world. What you've "
                                  "done in it is kept. Modes > Shown turns it back on.";
constexpr const char* kHidden = "Hidden. Turn it back on in Modes > Shown.";

// a row's id: its line of kPages and which of the three rows it is
enum RowKind { kRowNeeds, kRowAlso, kRowHide, kRowKinds };
constexpr int kIdBase = 0x5300;
int rowId(int page, RowKind kind) {
  return kIdBase + page * kRowKinds + kind;
}

const Need& needOf(const Page& p) {
  if (p.need == kRaid && portRaidV2On()) {
    return kNeeds[kNone]; // (Raid boss 2.0: a raid of one is allowed)
  }
  return kNeeds[p.need];
}

bool sClose; // (Hide this mode was chosen: portModePageTakeClose)

// the form itself has no rows of its own on any page: a mode's page asks for its rows by name (portModePageRows)
int noRows(PortPauseRow* out, int max) {
  (void)out;
  (void)max;
  return 0;
}

const char* act(int id, int dir) {
  const int at = id - kIdBase;
  if (dir != 0 || at < 0 || at >= kPageCount * kRowKinds) {
    return nullptr;
  }
  const Page& p = kPages[at / kRowKinds];
  switch (at % kRowKinds) {
  case kRowNeeds: return needOf(p).note;
  case kRowAlso: return kAlsoNote;
  default:
    if (p.id == nullptr || !portModeShownSet(p.id, 0, nullptr)) {
      return nullptr;
    }
    sClose = true;
    return kHidden;
  }
}

// (its section is no row of the layout: nothing is drawn for the form by itself)
const PortPauseForm kForm = {"Modes", "About this mode", noRows, act, 0};

struct Register {
  Register() { portPauseAddForm(&kForm); }
} sRegister;

} // namespace

extern "C" int portModePageRows(const char* row, PortPauseRow* out, int max) {
  const int i = pageOfRow(row);
  int n = 0;
  if (i < 0 || out == nullptr) {
    return 0;
  }
  const Page& p = kPages[i];
  const char* at = p.id != nullptr ? portWorldEntranceHostOf(p.id) : nullptr;
  static int sShown = -1; // (the page last asked for: said once as it opens)
  if (sShown != i) {
    sShown = i;
    std::printf("[s3] modes: page %s (needs: %s; also at: %s)\n", p.row, needOf(p).value, at != nullptr ? at : "-");
    std::fflush(stdout);
  }
  if (n < max) {
    const Need& need = needOf(p);
    out[n++] = portPauseRow("Needs", need.note, need.value, rowId(i, kRowNeeds));
  }
  if (n < max && p.id != nullptr) {
    if (at != nullptr) {
      out[n++] = portPauseRow("Also at", kAlsoNote, at, rowId(i, kRowAlso));
    }
  }
  if (n < max && p.id != nullptr && portModeOn(p.id)) {
    out[n++] = portPauseRow("Hide this mode", kHideNote, nullptr, rowId(i, kRowHide));
  }
  return n;
}

extern "C" const PortPauseForm* portModePageForm(void) {
  return &kForm;
}

extern "C" int portModePageTakeClose(void) {
  const bool was = sClose;
  sClose = false;
  return was ? 1 : 0;
}
