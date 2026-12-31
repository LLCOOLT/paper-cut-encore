#define PORT_MODE_HOLDS_TEST 1  // port/mode_lending.h: this game has modes, so it is asked and doesn't answer itself
#include "runs_start.h"

#include <string>

#include "battle_kit/battle_kit.h"
#include "fights_recap.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "online/room_mode.h"
#include "port/boards.h"
#include "port/battlex.h"
#include "port/mode_leave.h"
#include "port/stats.h"
#include "port/modes.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/statesync.h"
#include "port/ui_kit_draw.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"

namespace pce {
namespace runs {
namespace {

std::string s_Asked;

/** What the game counts in a battle, as it stood in the last frame of it. */
struct Watched {
    int taken = 0, turns = 0, items = 0, specials = 0, fp = 0;
} s_Watched;

features::EachFrame s_Frame([] {
    if (s_Asked.empty()) {
        return;
    }
    if (!features::IsInGame()) {
        s_Asked.clear();  // the file it was asked in is gone
        return;
    }
    if (features::IsFieldFree() && !features::IsModeOn() && !features::IsPageOpen() && portKitSettingsUp() == 0) {
        const std::string mode = s_Asked;
        s_Asked.clear();
        features::RequestMode(mode);
    }
});

}  // namespace

const char* const NO_FIELD = "Start it in the field, with a file loaded.";
const char* const NOT_HERE = "It isn't in this game yet.";

const char* GetStartRefusal(const char* mode, bool isOwnInRoom) {
    const features::Package* const package = features::FindPackage(mode);
    if (package == nullptr || package->modeScript.empty()) {
        return NOT_HERE;
    }
    // (a run would put one player's file aside while the other plays on)
    if (isOwnInRoom) {
        // (nobody plays on in the file that is put aside: features/online/world.cpp waits for the end of the mode)
    } else if (portStateSyncOn() != 0 && online::IsRoomMode(mode)) {
        if (const char* const refusal = online::GetRoomModeRefusal()) {
            return refusal;
        }
    } else if (portStateSyncOn() != 0) {
        return "Leave the room first.";
    }
    if (!hud::IsInGame() || hud::IsInBattle() || (portReplayActive() != 0 && portBoardRunState() == PORT_BOARD_RUN_NONE)) {
        return NO_FIELD;
    }
    return portModeStartRefusal();
}

void AskStart(const char* mode) { s_Asked = mode; }
bool IsAsked(const char* mode) { return s_Asked == mode; }
void CancelStart(const char* mode) {
    if (s_Asked == mode) {
        s_Asked.clear();
    }
}

void TellBattle(const kit::Result& result, int dealt) {
    int guards = 0;
    portBattlexStyleCounts(nullptr, nullptr, &guards);
    // (the star points aren't told of)
    portRunStatsBattleOver(result.isWon ? 1 : result.isFled ? 4 : 3, dealt, result.damageTaken, result.bestHit, result.rounds, result.stylish,
                           result.superguards, guards, result.items, result.specials, result.fp, static_cast<int>(result.fallen.size()), 0);
}

void WatchBattle() {
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    if (work == nullptr || !hud::IsInBattle()) {
        return;
    }
    s_Watched.taken = static_cast<int>(work->m_MarioDamageTaken + work->m_PartyDamageTaken);
    s_Watched.turns = static_cast<int>(work->m_TurnCount);
    s_Watched.items = static_cast<int>(work->m_MarioAtItemUseCount + work->m_MarioSpItemUseCount + work->m_PartyAtItemUseCount +
                                       work->m_PartySpItemUseCount);
    s_Watched.specials = static_cast<int>(work->m_MarioSpecialAttacks + work->m_MarioSpecialSupports);
    s_Watched.fp = static_cast<int>(work->m_MarioFpSpent + work->m_PartyFpSpent);
}

void TellWatched(int result) {
    // (a battle that was lost or fled from has no recap, so what our side dealt in it isn't told of)
    const PortBattleRecap* const recap = result == wld::btl::BATTLERESULT_WIN ? fights::GetWonRecap() : nullptr;
    const Watched& w = s_Watched;
    portRunStatsBattleOver(result == wld::btl::BATTLERESULT_WIN ? 1 : result == wld::btl::BATTLERESULT_ESCAPE ? 4 : 3,
                           recap != nullptr ? recap->damageDealt : 0, w.taken, recap != nullptr ? recap->bestHit : 0, w.turns,
                           recap != nullptr ? recap->stylish : 0, recap != nullptr ? recap->superguards : 0,
                           recap != nullptr ? recap->guards : 0, w.items, w.specials, w.fp, recap != nullptr ? recap->enemies : 0,
                           recap != nullptr ? recap->starPoints : 0);
    s_Watched = Watched();
}

}  // namespace runs
}  // namespace pce

extern "C" {

const char* portModeStartRefusal(void) {
    using namespace pce;
    if (!features::IsInGame() || hud::IsInBattle()) {
        return runs::NO_FIELD;
    }
    if (features::IsModeOn() || features::IsModeWanted() || !runs::s_Asked.empty() || portModeLeaveName() != nullptr) {
        return "Another mode is running: finish it first.";
    }
    return portModeSceneRefusal();
}

// (a scene that has Mario only delays a start here: it begins once he can walk)
const char* portModeSceneRefusal(void) { return nullptr; }
int portModeStartWaits(void) { return pce::features::IsFieldFree() ? 0 : 1; }

int portModeLending(void) { return pce::features::IsModeOn() ? PORT_LEND_POUCH | PORT_LEND_MAP | PORT_LEND_WORDS : 0; }

int portModeHoldingBlack(void) { return 0; }  // (between two fights this game shows the room, with Mario waiting in it)

}  // extern "C"
