// "Skip repeated scenes" (skip_scenes: seen ones, or always) for what comes again and again, as in Paper Cut
// (port/src/common/gameplus_pc.c, portEvtSceneSkip and portSceneSpeedPct).
//
// Zess T.'s dish, Merlon's rank up, Merlee's charm, the entry into the ring and the trips by train, airship and ship have the
// game's own skip, which leaves everything as the scene would have: it is used without a press of its button. The star's
// fanfare, the map in the pedestal, a win in the ring, a night at an inn and the palace's stands and globe have none: their
// functions run faster, so whatever they give is given as ever. A text is never hurried: some say where to go next.
//
// And after a Game Over the scenes of that room run at four times the speed, until the battle there begins again.
#include <stdio.h>
#include <string.h>

#include <string>
#include <utility>
#include <vector>

#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "fast_forward/fast_forward.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "mode_kit/kit.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/comfort_setting.h"
#include "port/special_places.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"
#include "ui/manager.h"
#include "wld/fld/manager.h"

namespace {

const int SPEED = 8;
const int AGAIN_SPEED = 4;
const pce::paper_cut::Setting s_Setting("skip_scenes");

/** A kind of scene, and the functions of the game's scripts that play it. */
const struct Scene {
    const char* id;  // in the player's notes: was it seen in this file
    const char* functions[4];
} SCENES[] = {
    {"star", {"evt_sub_starstone"}},
    {"pedestal", {"evt_mahojin_move", "evt_starstone_up", "evt_starstone_set", "evt_mapwrite"}},
    {"cooking", {"cooking_act"}},
    {"glitz_opening", {"evt_teki_nyuujyou"}},
    {"glitz_win", {"evt_kime_pose"}},
    {"merlon", {"powerupya_stardust", "powerupya_mario_yokeru"}},
    {"inn", {"evt_50", "bedin_fadeout"}},
    {"globe", {"tenkyugi_evt", "tenkyugi_evt2"}},
    {"stands", {"kagi_8_syutugen"}},
    {"ship", {"gor_muj_ship_SkipMain", "muj_gor_ship_SkipMain"}},  // skipped, not hurried
    {"prologue", {"evt_prologue2"}},                               // the same; kept for all files (pce_SkipsPrologue)
};
const int COUNT = sizeof(SCENES) / sizeof(SCENES[0]);

/** The functions that begin a scene with the game's own skip. The game offers it once the scene was seen, but for the ship. */
const struct Skipped {
    const char* space;
    const char* function;
    const char* note;  // of SCENES, where the game doesn't look
} SKIPPED[] = {
    {"gor_01", "cooking_result", nullptr},          {"gor_02", "powerupya_party_lank_rtn", nullptr},
    {"tik_12", "majinaisi_table_talk", nullptr},    {"tou_03", "evt_default_opening", nullptr},
    {"gor_04", "ekiin_talk_main", nullptr},         {"gor_04", "evt_train2", nullptr},
    {"gor_04", "evt_hikousen", nullptr},            {"gor_04", "evt_hikousen_return", nullptr},
    {"tou_01", "evt_gondora", nullptr},             {"tou_01", "evt_gondora2", nullptr},
    {"hom_00", "evt_train_nidome", nullptr},        {"hom_00", "evt_hom_touchaku_nidome", nullptr},
    {"rsh_02", "evt_nidome", nullptr},              {"rsh_02", "evt_nidome_touchaku", nullptr},
    {"pik_00", "evt_pik_00_arrival", nullptr},      {"gor_00", "korutesu_talk", "ship"},
    {"muj_00", "muj_gor_ship_start", "ship"},
};

/** What the player went to see on a visit is shown as it is. */
bool IsOn() { return s_Setting.Get() != 0 && portStateSyncOn() == 0 && portSpecialVisiting() < 0; }

/** The scene that plays now, -1 for none. */
int FindScene() {
    for (as::Context* list : as::g_Manager->m_ContextLists) {
        for (as::Context* context = list; context != nullptr; context = context->m_Next) {
            asIScriptContext* const script = context->m_State == as::Context::STATE_RUNNING ? context->m_ScriptContext : nullptr;
            for (asUINT level = 0; script != nullptr && level < script->GetCallstackSize(); level++) {
                const asIScriptFunction* const function = script->GetFunction(level);
                const char* const name = function != nullptr ? function->GetName() : nullptr;
                for (int i = 0; name != nullptr && i < COUNT; i++) {
                    for (const char* one : SCENES[i].functions) {
                        if (one != nullptr && strcmp(one, name) == 0) {
                            return i;
                        }
                    }
                }
            }
        }
    }
    return -1;
}

std::string GetNote(const char* scene) { return strcmp(scene, "prologue") == 0 ? "scene.prologue" : "scene." + std::to_string(pouch::g_PouchData->config.saveSlot) + "." + scene; }

/** Seen in this file. What the file itself tells counts too: it may have been played without the notes. */
bool IsSeen(const char* scene) {
    if (pce::modes::GetSavedNumber(GetNote(scene)) != 0) {
        return true;
    }
    if (strcmp(scene, "star") == 0 || strcmp(scene, "pedestal") == 0) {
        int stars = 0;  // (the star of this scene is in the pouch already)
        for (const char* star : {"ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_EMERALDSTAR", "ITEM_KEY_GOLD_STAR", "ITEM_KEY_RUBYSTAR",
                                 "ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_GARNETSTAR", "ITEM_KEY_CRYSTAL_STAR"}) {
            stars += pouch::g_PouchData->checkItem(star) != 0 ? 1 : 0;
        }
        return stars >= 2;
    }
    if (strcmp(scene, "cooking") == 0) {
        return pouch::g_Switch->getGswf("GSWF_GOR_01_NANCY_SKIP");
    }
    if (strcmp(scene, "glitz_win") == 0) {
        return pouch::g_Switch->getGswf("GSWF_TOU_1ST_LEAGU_1ST_MATCH");
    }
    return false;
}

/** The room of the last Game Over, until its battle begins again: the way there was just seen. */
void HurryAfterGameOver() {
    static std::string s_Map, s_Story;
    const scene::Manager* const scenes = scene::g_Manager;
    const char* const now = scenes != nullptr && scenes->m_CurrentEntry != nullptr ? *reinterpret_cast<const char* const*>(scenes->m_CurrentEntry) : "";
    if (strcmp(now, "F_GameOver") == 0) {
        if (s_Map.empty()) {
            s_Map = pouch::g_PouchData->mapName;
            s_Story = pouch::g_PouchData->gswEvent;
            fprintf(stderr, "[scenes] game over in %s: its scenes run faster until the battle\n", s_Map.c_str());
        }
        return;
    }
    if (s_Map.empty() || !pce::features::IsInGame() || wld::fld::g_Manager == nullptr || s_Map != pouch::g_PouchData->mapName) {
        return;
    }
    if (wld::fld::g_Manager->isBattle() || s_Story != pouch::g_PouchData->gswEvent) {
        s_Map.clear();
    } else if (IsOn() && wld::fld::g_Manager->m_CinemaIsOut) {
        pce::features::RequestSpeed(AGAIN_SPEED);
    }
}

pce::features::EachFrame s_Frame([] {
    static int s_Playing = -1;
    static int s_Since = 0;  // frames since its functions were last seen: a scene of several has gaps between them
    static bool s_IsSeen = false;
    if (pouch::g_PouchData != nullptr) {
        HurryAfterGameOver();
    }
    const auto end = [] {
        // (the prologue only when it was played to its end)
        const bool isOver = s_Playing < 0 || strcmp(SCENES[s_Playing].id, "prologue") != 0 || strcmp(pouch::g_PouchData->gswEvent, "STG0_02") == 0;
        if (s_Playing >= 0 && !s_IsSeen && isOver && !pce::features::IsModeOn()) {
            pce::modes::AddNumbers({{GetNote(SCENES[s_Playing].id), 1}});
        }
        s_Playing = -1;
    };
    if (!pce::features::IsInGame() || as::g_Manager == nullptr || wld::fld::g_Manager == nullptr || wld::fld::g_Manager->isBattle()) {
        end();  // (a trip ends in another room)
        return;
    }
    const int scene = FindScene();
    s_Since = scene >= 0 ? 0 : s_Since + 1;
    if (s_Playing >= 0 && scene != s_Playing && (scene >= 0 || s_Since > 90)) {
        end();
    }
    if (scene >= 0 && s_Playing < 0) {
        s_Playing = scene;
        s_IsSeen = IsSeen(SCENES[scene].id);
        fprintf(stderr, "[scenes] %s, %s\n", SCENES[scene].id, s_IsSeen ? "seen before" : "the first time");
    }
    if (scene < 0 || strcmp(SCENES[scene].id, "ship") == 0 || strcmp(SCENES[scene].id, "prologue") == 0 || !IsOn() || (s_Setting.Get() == 1 && !s_IsSeen) ||
        (ui::g_Manager != nullptr && ui::g_Manager->m_Keyboard != nullptr) ||
        (msg::g_Manager != nullptr && !msg::g_Manager->m_Messages.empty())) {
        return;
    }
    pce::features::RequestSpeed(SPEED);
});

}  // namespace

/** A new file begins on the ship: the prologue was seen on this device before (or always, as the player chose). */
bool pce_SkipsPrologue() {
    if (!IsOn() || (s_Setting.Get() != 2 && pce::modes::GetSavedNumber(GetNote("prologue")) == 0)) {
        return false;
    }
    strcpy(pouch::g_PouchData->gswEvent, "STG0_02");
    fprintf(stderr, "[scenes] prologue, seen before: on to the ship\n");
    return true;
}

/** Whether the game's own skip goes ahead by itself for the scene that this script runs (skip_scenes.cpp). */
bool pce_SkipsRepeated(asIScriptContext* context) {
    if (!IsOn() || pouch::g_PouchData == nullptr) {
        return false;
    }
    for (asUINT level = 0; level < context->GetCallstackSize(); level++) {
        const asIScriptFunction* const function = context->GetFunction(level);
        for (const Skipped& one : SKIPPED) {
            if (function != nullptr && strcmp(function->GetName(), one.function) == 0 && strcmp(function->GetNamespace(), one.space) == 0) {
                return one.note == nullptr || s_Setting.Get() == 2 || IsSeen(one.note);
            }
        }
    }
    return false;
}
