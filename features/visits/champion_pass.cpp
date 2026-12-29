// The guards in the hall of the Glitz Pit step aside for the champion. The rooms are the game's own; only the terminal of a
// league Mario isn't in refuses, because it would book a match of the wrong league.
#include <string>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "port/gameplus.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "script/tou_main.h"
#include "story_extras/people.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/mobj.h"

namespace pce {
namespace {

// Set while the hall has a scene or a match has been booked: then the guards have their own business.
const char* const BUSY[] = {"GSWF_TOU_MATCH_MAKE",         "GSWF_TOU_GARDMAN_TRG3",       "GSWF_TOU_KINOSHIKOWA_TRG",
                            "GSWF_TOU_KINOSHIKOWA_TRG2",   "GSWF_TOU_KINOSHIKOWA_TRG3",   "GSWF_TOU_SENSYU_TRG",
                            "GSWF_TOU_CHAMPION_TRG",       "GSWF_TOU_TOIRE_TRG",          "GSWF_TOU_TOIRE_TRG2",
                            "GSWF_TOU_RE_UP_LEAGUE_JUST_AFTER"};

bool IsOpen() {
    if (portGameplus("glitz_champ_pass") == 0 || !people::IsStoryAt("STG3_34") || pouch::g_PouchData->side != pouch::SIDE_MARIO) {
        return false;
    }
    for (const char* flag : BUSY) {
        if (pouch::g_Switch->getGswf(flag)) {
            return false;
        }
    }
    return true;
}

// The league by Mario's rank: 0 is the champion, 1 to 10 the major league. Before he may fight again he is in none.
enum League { LEAGUE_CHAMPION, LEAGUE_MAJOR, LEAGUE_MINOR, LEAGUE_NONE };
League GetLeague() {
    if (!pouch::g_Switch->getGswf("GSWF_TOU_05_RE_REENTRY")) {
        return LEAGUE_NONE;
    }
    const s32 rank = tou_main::GetPlayerRank();
    return rank < 1 ? LEAGUE_CHAMPION : rank <= 10 ? LEAGUE_MAJOR : LEAGUE_MINOR;
}

/** Whether the guard of the league's room has to be moved. The one of Mario's own room moves by himself. */
bool IsGuardWanted(s32 league) {
    as::Context::current()->done();
    const s32 rank = tou_main::GetPlayerRank();
    if (league == LEAGUE_CHAMPION) {
        return rank >= 1;
    }
    if (league == LEAGUE_MAJOR) {
        return rank < 1 || rank > 10;
    }
    return GetLeague() != LEAGUE_MINOR;
}

bool IsSignedUp() {
    as::Context::current()->done();
    return GetLeague() != LEAGUE_NONE;
}

/** In two of the rooms the terminal itself starts the booking, not one of the room's cases: it no longer answers. */
void SilenceTerminal() {
    as::Context::current()->done();
    if (wld::fld::mobj::Mobj* const terminal = wld::fld::mobj::GetHandle("Mobj_GBAG", wld::fld::mobj::MobjHandle()).get()) {
        terminal->m_ReactionMask = 0;
        terminal->m_ExtraReactionMask = 0;
    }
}

void Run(const char* function) {
    static bool s_IsLoaded = false;
    static as::ScriptHandle s_Script;
    if (!s_IsLoaded) {
        s_IsLoaded = true;
        s_Script = features::LoadScript("visits/champion_pass.as");
    }
    if (s_Script.get() != nullptr) {
        as::g_Manager->createNamedContext("visits", s_Script, function, 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

void Update() {
    static std::string s_Map;
    static bool s_IsDone = false;
    if (!features::IsInGame()) {
        s_Map.clear();
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    const wld::fld::Manager* field = wld::fld::g_Manager;
    if (s_Map != map || (field->m_MaplinkManager != nullptr && field->m_MaplinkManager->m_Step != wld::fld::maplink::Manager::STEP_FIELD)) {
        s_Map = map;
        s_IsDone = false;
        return;
    }
    if (s_IsDone || map.compare(0, 4, "tou_") != 0 || !features::IsFieldFree() || features::IsModeOn() || !IsOpen()) {
        return;
    }
    s_IsDone = true;
    if (map == "tou_04") {
        Run("void visits::OpenDoors()");
    } else if ((map == "tou_07" && GetLeague() != LEAGUE_MINOR) || (map == "tou_08" && GetLeague() != LEAGUE_MAJOR) ||
               (map == "tou_10" && GetLeague() != LEAGUE_CHAMPION)) {
        Run("void visits::ShutTerminal()");
    }
}
features::EachFrame s_Frame(Update);

as::RegisterNamespace s_Namespace("visits");
as::RegisterGlobalFunction s_IsGuardWanted("visits", asFUNCTION(IsGuardWanted), "bool IsGuardWanted(int league)");
as::RegisterGlobalFunction s_SilenceTerminal("visits", asFUNCTION(SilenceTerminal), "void SilenceTerminal()");
as::RegisterGlobalFunction s_IsSignedUp("visits", asFUNCTION(IsSignedUp), "bool IsSignedUp()");

}  // namespace
}  // namespace pce
