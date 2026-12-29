// What Paper Cut's pages ask about its runs (port/modes.h, rogue.h, playmodes.h) that no feature of its own answers.
// The runs themselves are in the folders roguelike, pit_1000, boss_rush, chapter_select, curtain_call, paper_tower and so on.
#include <string.h>

#include <algorithm>

#include "adventure_core/core.h"
#include "evt/evt_story.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "paper_cut/online_versus.h"
#include "port/playmodes.h"
#include "port/rogue.h"
#include "port/versus.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"

namespace {

bool IsStoryAt(int story) {
    return pce::adventure::IsInGame() && pouch::g_PouchData != nullptr && pce::modes::HasReached(story);
}

}  // namespace

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// The roguelike
// ---------------------------------------------------------------------------------------------------------------------

// The runs are features/roguelike's.

// (and those against the others of a room: roguelike/together.cpp)

// (the notice of a revive waits for the battle to show, which it does once its turns have begun)
int portBattleRingRect(float out[4]) {
    std::fill(out, out + 4, 0.0f);
    return pce::hud::IsInBattle() && wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_SeqStage == wld::btl::BATTLE_STAGE_TURN ? 1 : 0;
}

// (still pictures for Paper Cut's own test runs; this game's tests take theirs themselves)
void portShotRequestIn(const char*, int) {}

// ---------------------------------------------------------------------------------------------------------------------
// Chapter select
// ---------------------------------------------------------------------------------------------------------------------

// The file is back in Rogueport after the credits.
int portChapterSelectUnlocked(void) { return IsStoryAt(STORY_STG9_02_RETURN_TO_ROGUEPORT) ? 1 : 0; }

// The chapters played again are features/chapter_select's.

// ---------------------------------------------------------------------------------------------------------------------
// The rest
// ---------------------------------------------------------------------------------------------------------------------

// This game's own hardcore files (features/hardcore): their number is in the save.
int portHardcoreActive(void) { return pce::adventure::IsInGame() && pce::adventure::GetRecord("HARDCORE_ID") != 0 ? 1 : 0; }

// A versus fight is a mode of this game (features/versus), so leaving it is leaving the mode.
__attribute__((weak)) int portVersusBusy(void) { return pce::paper_cut::IsVersusOn() ? 1 : 0; }
__attribute__((weak)) int portVersusAbort(void) {
    if (!pce::paper_cut::IsVersusOn()) {
        return 0;
    }
    pce::features::LeaveMode();
    return 2;
}

}  // extern "C"
