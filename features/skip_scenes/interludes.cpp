// Skips what Peach and Bowser do between two chapters. Each interlude begins with a change of the map at one point of the
// story and ends with another back to Mario; the skip goes from the first straight to where the second leads.

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/world_slot.h"
#include "port/ap_native.h"
#include "port/statesync.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "snd/gogo_s.h"
#include "wld/fld/maplink/manager.h"

static const pce::paper_cut::Setting s_InterludesSetting("skip_interludes"), s_TripsSetting("pace_trims");

namespace {

using wld::fld::maplink::LinkNode;

struct Interlude {
    const char* storyIn;  // where the story stands as it begins, and the way into it
    const char* mapIn;
    const char* linkIn;
    const char* storyOut;  // the same for its end
    const char* mapOut;
    const char* linkOut;
    std::vector<const char*> flags;  // what Peach did there that the game asks about later
};

const Interlude INTERLUDES[] = {
    {"STG1_17", "aji_10", "start_peach", "STG1_19_02", "nok_01", "nokotarou",
     {"GSWF_AJI_15_USE_SYAWA", "GSWF_AJI_16_HITORIGOTO", "GSWF_AJI_01_TEC_DOOR"}},
    {"STG2_25", "aji_10", "start_peach", "STG2_25_05", "mri_00", "mario_see_you", {}},
    {"STG3_32", "aji_10", "start_peach", "STG3_33_06", "tou_02", "after_peach",
     {"GSWF_AJI_09_GUNDAN_FUKU", "GSWF_AJI_09_FUKU_MODOSU", "GSWF_AJI_09_USE_KOUISITU1"}},
    {"STG4_15_04", "aji_10", "start_peach", "STG4_15_08", "usu_00", "after_peach", {}},
    {"STG5_43", "aji_10", "start_peach", "STG5_49", "muj_00", "from_usu_00",
     {"GSWF_AJI_11_1ST_TIME", "GSWF_AJI_11_DISK", "GSWF_AJI_11_USE_DISK", "GSWF_AJI_06_KUSURI_SET",
      "GSWF_AJI_06_DRINKED"}},
    {"STG6_54", "aji_10", "start_peach", "STG6_55_04", "gor_04", "resha_return", {}},
    {"STG7_20", "pik_01", "STG7_Koopa_Phase1_enter", "STG7_25_00_1", "aji_18", "koopa_after", {}},
};

const char* const SEEN_FILE = "skip_scenes_interludes.txt";

bool IsSeen(const Interlude& interlude) {
    const std::vector<std::string> lines = pce::features::ReadLines(SEEN_FILE);
    return std::find(lines.begin(), lines.end(), interlude.storyIn) != lines.end();
}

/** Any file's; the players of this program share it. */
void SetSeen(const Interlude& interlude) {
    if (!IsSeen(interlude)) {
        std::vector<std::string> lines = pce::features::ReadLines(SEEN_FILE);
        lines.push_back(interlude.storyIn);
        pce::features::WriteLines(SEEN_FILE, lines);
    }
}

bool IsStory(const char* name) { return pouch::GswEvent().get_v() == name; }

// Before an interlude the game turns all sound down to Peach's loudness, and up again at its end.
bool s_HasQuietSound = false;

pce::features::EachFrame s_Frame([] {
    if (s_HasQuietSound && snd::g_GogoS != nullptr) {
        snd::g_GogoS->m_MasterVolume = 1.0f;
        s_HasQuietSound = !pce::features::IsFieldFree();
    }
});

/** The Excess Express after chapter 6: who boards it gets off at the other end, without the compartment and its beds. */
bool ChangeTrip(LinkNode* link) {
    const char* const name = link->nameOrNull();
    if (name == nullptr || !s_TripsSetting.IsOn() || portStateSyncOn() || pouch::g_Switch == nullptr ||
        pouch::GswEvent().CompareNo("STG6_57") < 0) {
        return false;
    }
    const bool isReturn = strcmp(name, "to_rsh_02_a_nidome_return_start") == 0;
    if (!isReturn && strcmp(name, "to_rsh_02_a_nidome_start") != 0) {
        return false;
    }
    // As the game leaves them after the second night on the train.
    pouch::Switch* const flags = pouch::g_Switch;
    flags->setGswf("GSWF_HOM_TRAIN_RETURN", isReturn);
    flags->setGswf("GSWF_RSH_GOR_TOUCHAKU", isReturn);
    flags->setGswf("GSWF_RSH_PIK_TOUCHAKU", !isReturn);
    flags->setGswf("GSWF_HOM_TRAIN_STOP_GOROTUKI", isReturn);
    flags->setGswf("GSWF_HOM_TRAIN_STOP_PIKARY", !isReturn);
    flags->setGsw("GSW_RSH_TIME_ZONE", 0);
    link->m_NextMap = isReturn ? "gor_04" : "pik_00";
    link->m_NextName = "n_bero";  // the train's door
    return true;
}

}  // namespace

/** For the map links: the player leaves the map by `link`, which may be changed to lead somewhere else. */
void pce_ChangeExit(LinkNode* link) {
    if (pouch::g_PouchData == nullptr) {
        return;
    }
    if (pce::paper_cut::ChangeSlotExit(link) || ChangeTrip(link)) {
        return;
    }
    for (const Interlude& interlude : INTERLUDES) {
        if (IsStory(interlude.storyOut) && link->m_NextMap == interlude.mapOut && link->m_NextName == interlude.linkOut) {
            SetSeen(interlude);
            return;
        }
        if (!IsStory(interlude.storyIn) || link->m_NextMap != interlude.mapIn || link->m_NextName != interlude.linkIn) {
            continue;
        }
        const s32 choice = portApNativeSkipInterludes() ? 2 : portStateSyncOn() ? 0 : s_InterludesSetting.Get();
        if (choice == 0 || (choice == 1 && !IsSeen(interlude))) {
            return;
        }
        if (pouch::g_Switch != nullptr) {
            for (const char* flag : interlude.flags) {
                pouch::g_Switch->setGswf(flag, true);
            }
        }
        pouch::GswEvent().set_v(interlude.storyOut);
        pouch::g_PouchData->requestSide = pouch::SIDE_MARIO;
        link->m_NextMap = interlude.mapOut;
        link->m_NextName = interlude.linkOut;
        s_HasQuietSound = true;
        return;
    }
}
