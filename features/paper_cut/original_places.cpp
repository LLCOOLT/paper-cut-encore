// The original's rooms: what this game has put into them is taken away while its rule is on, from the next room on.
#include <string.h>

#include <algorithm>
#include <iterator>

#include "as/string.h"
#include "encore/original_places.h"
#include "framework/kit.h"
#include "original_calls.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/state.h"

using namespace wld;
using pce::original::Call;
using pce::original::OnCall;

namespace {

const char SAVE_BLOCK[] = "セーブブロック", HEART_BLOCK[] = "回復ブロック";

/** A thing or somebody in a room, by the name there or by the kind; the whole word, or the start of it. */
struct Extra {
    pce_OriginalRule rule;
    const char* map;   // the room, or the start of its name
    const char* word;
};
const Extra THINGS[] = {
    {PCE_ORIGINAL_BLOCKS, "dou_08", SAVE_BLOCK}, {PCE_ORIGINAL_BLOCKS, "gra_02", SAVE_BLOCK}, {PCE_ORIGINAL_BLOCKS, "las_01", SAVE_BLOCK},
    {PCE_ORIGINAL_BLOCKS, "las_07", SAVE_BLOCK}, {PCE_ORIGINAL_BLOCKS, "rsh_04", SAVE_BLOCK}, {PCE_ORIGINAL_BLOCKS, "tik_06", SAVE_BLOCK},
    {PCE_ORIGINAL_BLOCKS, "tik_06", HEART_BLOCK}, {PCE_ORIGINAL_BLOCKS, "dou_05", HEART_BLOCK}, {PCE_ORIGINAL_BLOCKS, "gon_05", HEART_BLOCK},
    {PCE_ORIGINAL_BLOCKS, "las_04", HEART_BLOCK}, {PCE_ORIGINAL_BLOCKS, "win_03", HEART_BLOCK}, {PCE_ORIGINAL_BLOCKS, "aji_01", SAVE_BLOCK},
    {PCE_ORIGINAL_BLOCKS, "bom_00", SAVE_BLOCK}, {PCE_ORIGINAL_BLOCKS, "eki_03", SAVE_BLOCK},
    // The pipes between Creepy Steeple and Twilight Town, and between the Palace's gate and its last hall.
    {PCE_ORIGINAL_SHORTCUTS, "jin_07", "Mobj_Dokan"}, {PCE_ORIGINAL_SHORTCUTS, "usu_01", "Mobj_Dokan_usuGreen"},
    {PCE_ORIGINAL_SHORTCUTS, "las_00", "Mobj_Dokan"}, {PCE_ORIGINAL_SHORTCUTS, "las_30", "Mobj_Dokan"},
    // The towns' pipes to the pipe room.
    {PCE_ORIGINAL_PIPE_ROOM, "", "Mobj_Dokan_tikNum"},
    {PCE_ORIGINAL_KEELHAUL, "muj_03", "jumpstand_blue"},
};
const Extra PEOPLE[] = {
    {PCE_ORIGINAL_PIT_MOVER, "tik_06", "移動屋"}, {PCE_ORIGINAL_PIT_MOVER, "jon_", "移動屋"}, {PCE_ORIGINAL_WHACKA, "jon_", "コブロン"},
    {PCE_ORIGINAL_MERCHANTS, "win_01", "ダマス"},  {PCE_ORIGINAL_MERCHANTS, "muj_10", "行商人"}, {PCE_ORIGINAL_MERCHANTS, "dou_11", "行商人"},
};

bool IsStart(const char* text, const char* start) { return text != nullptr && strncmp(text, start, strlen(start)) == 0; }

/** It is neither seen nor touched, and its room's script may still speak of it. */
void TakeAway(chr::Chr& chr) {
    chr.hide();
    if (chr.m_HitShape != nullptr) {
        chr.m_HitShape->m_Enabled = false;
    }
    chr.setCheckToHitMap(false);
}

template <class List, size_t N>
void TakeAwayFrom(List& list, const Extra (&extras)[N], const char* map, const char* (*getKind)(chr::Chr&)) {
    for (const Extra& extra : extras) {
        if (!pce_IsOriginal(extra.rule) || !IsStart(map, extra.map)) {
            continue;
        }
        for (chr::Chr& chr : list) {
            if (IsStart(chr.m_Name, "pce_")) {
                continue;  // one that a setting put there (own_places.cpp), of the same kind
            }
            if (IsStart(chr.m_Name, extra.word) || IsStart(getKind(chr), extra.word)) {
                TakeAway(chr);
            }
        }
    }
}

pce::features::EachFrame s_Frame([] {
    if (fld::g_IsInBattle || pouch::g_PouchData == nullptr || fld::mobj::g_Manager == nullptr || fld::npc::g_Manager == nullptr) {
        return;
    }
    const char* const map = pouch::g_PouchData->mapName.c_str();
    TakeAwayFrom(fld::mobj::g_Manager->m_ChrList, THINGS, map, [](chr::Chr& chr) {
        const auto* const dispos = static_cast<fld::mobj::Mobj&>(chr).m_Dispos;
        return dispos != nullptr ? dispos->kind : nullptr;
    });
    TakeAwayFrom(fld::npc::g_Manager->m_ChrList, PEOPLE, map, [](chr::Chr& chr) {
        return static_cast<const char*>(static_cast<fld::npc::Npc&>(chr).m_Dispos.npcId);
    });
});

/** Two rooms that a pipe of this game joins, in either order; one of them alone if the other is null. */
struct Way {
    pce_OriginalRule rule;
    const char *map, *other;
};
const Way WAYS[] = {
    {PCE_ORIGINAL_SHORTCUTS, "jin_07", "usu_01"},
    {PCE_ORIGINAL_SHORTCUTS, "las_00", "las_30"},
    // The two in Hooktail Castle's staircase are parts of the room, and the wall has a hole behind them: they stay in sight, and
    // nobody goes in.
    {PCE_ORIGINAL_SHORTCUTS, "gon_05", "gon_05"},
    {PCE_ORIGINAL_PIPE_ROOM, "tik_22", nullptr},
};

}  // namespace

bool pce_IsWayClosed(const char* map, const char* next) {
    return std::any_of(std::begin(WAYS), std::end(WAYS), [map, next](const Way& way) {
        if (map == nullptr || next == nullptr || !pce_IsOriginal(way.rule)) {
            return false;
        }
        const bool isHere = strcmp(map, way.map) == 0, isNext = strcmp(next, way.map) == 0;
        return way.other == nullptr ? isNext && !isHere
                                    : (isHere && strcmp(next, way.other) == 0) || (isNext && strcmp(map, way.other) == 0);
    });
}

namespace {

// --- The two ambushes: they are over before they have begun ---

OnCall s_Ambush(PCE_ORIGINAL_AMBUSHES, "sw::gswf::get_v", [](const Call& call) {
    const char* const space = call.getCallerSpace();
    if (strcmp(space, "hei_02") == 0 && call.isBy("nokonoko_init")) {
        return call.answer(true);
    }
    if (strcmp(space, "dou_13") == 0 && call.isBy("dou_13_init_evt")) {
        return call.answer(false);  // the chest beyond counts as shut here
    }
    return call.isBy("start") && *space == '\0' && pouch::g_PouchData->mapName == "hei_02" ? call.answer(true) : PCE_CALL_RUN;
});

// --- The train never passes Riverside Station by ---

/** Told that it isn't day, the bed only asks whether he wants to rest; the night then ends at Riverside as ever. */
OnCall s_Express(PCE_ORIGINAL_EXPRESS, "sw::gsw::get_v", [](const Call& call) {
    return call.isBy("evt_nidome_bed") ? call.answer(1) : PCE_CALL_RUN;
});

// --- The X-Nauts' crane game has one batch of prizes, and no other once they are gone ---

OnCall s_Crane(PCE_ORIGINAL_CRANE, "sw::gswf::get_v", [](const Call& call) {
    return call.isBy("setup_prize") ? call.answer(true) : PCE_CALL_RUN;
});

// --- Keelhaul Key: no spring falls from the west ledge ---

OnCall s_Ledge(PCE_ORIGINAL_KEELHAUL, "sw::gswf::get_v", [](const Call& call) {
    return strcmp(call.getCallerSpace(), "muj_03") == 0 && call.isBy("muj_03_init_evt") ? call.answer(false) : PCE_CALL_RUN;
});

// --- The Great Tree keeps the Punies' music ---

OnCall s_Music(PCE_ORIGINAL_MUSIC, "snd::bgm::PlayOrResume", [](const Call& call) {
    if (call.isBy("playFLDBGM") && strcmp(call.getText(0), "BGM_FLD_Big_Tree_S2") == 0 && pouch::g_Switch->getGswf("GSWF_MRI_STG2CLEAR_TIK")) {
        *call.get<as::string*>(0) = as::string("BGM_EVT_Puni_2_A");  // the first of its four parts
    }
    return PCE_CALL_RUN;
});

// --- The Shadow Queen's servant isn't shown ---

OnCall s_ServantShown(PCE_ORIGINAL_BAD_ENDING, "chr::Show", [](const Call& call) {
    return call.isBy("evt_simobeninaru") ? PCE_CALL_LEAVE_OUT : PCE_CALL_RUN;
});
OnCall s_ServantHides(PCE_ORIGINAL_BAD_ENDING, "chr::Hide", [](const Call& call) {
    return call.isBy("evt_simobeninaru") ? PCE_CALL_LEAVE_OUT : PCE_CALL_RUN;
});

}  // namespace
