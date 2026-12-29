// Scenes of the story once more. A scene plays when the story stands right before it and Mario is on its map, so that is
// what this sets up; the framework puts the player's file back afterwards. Where the story goes on to another map the scene is
// cut, so that the next one doesn't begin. It is Paper Cut's screening room (port/screening.h),
// whose page asks for it and shows how many scenes were watched. The room is the one west of the Thousand-Year Door, with a projectionist
// who has the programme and an audience; its ways out end the visit. An usher in the trophy room shows Mario in, too.
#include <stdio.h>

#include <iterator>

#include "screening_room.h"

#include "encore/open_world.h"
#include "fade/fade.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "mode_kit/kit.h"
#include "paper_cut/runs_start.h"
#include "port/labs.h"
#include "port/playbill.h"
#include "port/screening.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

extern "C" int portMapEditsFloor(float p[3]);  // features/paper_cut/places.cpp

namespace pce {
namespace {

using namespace modes;
namespace maplink = wld::fld::maplink;

struct Scene {
    const char* id;
    int chapter;         // 0: the prologue
    const char* before;  // the last story event before it
    const char* map;
    bool isAhead;  // it doesn't begin on arrival: Mario has to go up to it first
    const char* entrance = "";  // where he comes in; "": by the map's first entrance
    bool isCut = false;         // it ends as the map is left; the story's step stays the same meanwhile
};

// Chapters 0-8: main story. Chapter 9: Peach's interludes. Chapter 10: Bowser's interludes. Chapter 11: Epilogue.
const Scene SCENES[] = {
    {"pro_arrival", 0, "STG0_02", "gor_00", false, "from_prologue"},
    {"pro_goombella", 0, "STG0_03", "gor_00", true},
    {"pro_crump", 0, "STG0_04", "gor_00", true},
    {"pro_charge", 0, "STG0_05", "gor_00", true, "dbg_afterbattle"},
    {"pro_stairs", 0, "STG0_13", "tik_05", true},
    {"pro_pedestal", 0, "STG0_14", "tik_05", true},
    {"pro_frankly", 0, "STG0_15", "gor_02", true},
    {"ch1_shadow", 1, "STG1_00", "hei_00", true},
    {"ch1_hooktail", 1, "STG1_15_04", "gon_11", false},
    {"ch1_frankly", 1, "STG1_30", "gor_02", true},
    {"ch1_puni", 1, "STG1_31", "tik_04", true},
    {"ch1_puni_plea", 1, "STG1_32", "tik_03", true},
    {"ch1_puni_passage", 1, "STG1_33", "tik_03", true},
    {"ch1_puni_joins", 1, "STG1_34", "tik_03", true},
    {"ch2_ambush", 2, "STG2_10", "mri_01", true},
    {"ch2_crump", 2, "STG2_21_06", "mri_14", false},
    {"ch2_magnus", 2, "STG2_23_01", "mri_01", true},
    {"ch2_punies", 2, "STG2_25_05", "mri_00", false, "mario_see_you"},
    {"ch2_mail", 2, "STG2_26", "win_01", true},
    {"ch2_frankly", 2, "STG2_40", "gor_02", true},
    {"ch3_mail", 3, "STG3_34", "gor_03", true},
    {"ch3_frankly", 3, "STG3_50", "gor_02", true},
    {"ch4_doopliss", 4, "STG4_09_05", "jin_04", true},
    {"ch4_fake", 4, "STG4_14", "jin_04", true},
    {"ch4_leaving", 4, "STG4_15_08", "usu_00", false, "after_peach"},
    {"ch4_mail", 4, "STG4_16", "tik_07", false},
    {"ch4_frankly", 4, "STG4_30", "gor_02", true},
    {"ch5_cortez", 5, "STG5_31", "muj_11", false},
    {"ch5_pirates", 5, "STG5_41_01", "muj_00", false, "kaizoku_vs_dai3"},
    {"ch5_mail", 5, "STG5_59", "gor_00", true},
    {"ch5_frankly", 5, "STG5_60", "gor_02", true},
    {"ch6_day1", 6, "STG6_19", "rsh_02", true},
    {"ch6_smorg", 6, "STG6_38", "eki_00", true},
    {"ch6_day2", 6, "STG6_43", "rsh_02", true},
    {"ch6_mail", 6, "STG6_56", "gor_04", true},
    {"ch6_frankly", 6, "STG6_70", "gor_02", true},
    {"ch7_mail", 7, "STG7_25_00_1", "aji_17", false, "evt_last2"},
    {"ch7_teleporter", 7, "STG7_25", "aji_07", true},
    {"ch7_frankly", 7, "STG7_26", "tik_00", false},
    {"ch7_pedestal", 7, "STG7_51", "tik_05", true},
    {"ch8_gloomtail", 8, "STG8_03", "las_26", false},
    {"ch8_chamber", 8, "STG8_14", "las_28", false},
    {"ch8_grodus", 8, "STG8_14_01", "las_28", true},
    {"ch8_rises", 8, "STG8_15", "las_29", false},
    {"ch8_after", 8, "STG8_16", "las_29", false, "dbg_lastbattle_win"},
    {"ch8_return", 8, "STG9_01", "gor_00", false, "return"},
    // Peach's interludes (verified in extern/core/story/ and extern/core/include/pcc/story_events.h).
    {"peach_ch1_room", 9, "STG1_18", "aji_16", true},
    {"peach_ch1_tec", 9, "STG1_18_01", "aji_17", false},
    {"peach_ch2_waltz", 9, "STG2_25_01", "aji_17", false},
    {"peach_ch3_tec", 9, "STG3_33", "aji_17", false},
    {"peach_ch3_disguise", 9, "STG3_33_01", "aji_09", true},
    {"peach_ch3_grodus", 9, "STG3_33_02", "aji_10", true},
    {"peach_ch4_quiz", 9, "STG4_15_04", "aji_17", false, "peach_evt_stg4"},
    {"peach_ch5_lab", 9, "STG5_44", "aji_06", true},
    {"peach_ch5_disk", 9, "STG5_45", "aji_11", true},
    {"peach_ch6_tec", 9, "STG6_55", "aji_17", false},
    // Bowser's interludes: each begins by a link of its own, most of them among those that every map has (data/map/cmn).
    {"bowser_ch1_castle", 10, "STG1_19", "kpa_00", false, "STG1_KoopaFirst_Phase1_enter"},
    {"bowser_ch1_kammy", 10, "STG1_19_01", "kpa_01", true, "*65,0,0,90"},
    {"bowser_ch2_meadows", 10, "STG2_25_02", "hei_00", false, "STG2_Koopa_Phase_1_enter"},
    {"bowser_ch2_stage", 10, "STG2_25_03", "kpa_02", false, "STG2_Koopa_Phase_2_enter"},
    {"bowser_ch2_petalburg", 10, "STG2_25_04", "nok_00", false, "STG2_Koopa_Phase_3_enter"},
    {"bowser_ch3_tree", 10, "STG3_33_04", "mri_01", false, "STG3_Koopa_Phase_1_enter"},
    {"bowser_ch4_sea", 10, "STG4_15_06", "kpa_03", false},
    {"bowser_ch5_twilight", 10, "STG5_47", "usu_00", false, "STG5_Koopa_Phase_1_enter"},
    {"bowser_ch6_rogueport", 10, "STG6_55_01", "gor_01", false, "STG6_Koopa_Phase1_enter"},
    {"bowser_ch6_stage", 10, "STG6_55_02", "kpa_05", false, "STG6_Koopa_Phase2_enter"},
    {"bowser_ch6_rawk", 10, "STG6_55_03", "kpa_07", false, "STG6_Koopa_Phase3_enter"},
    {"bowser_ch7_poshley", 10, "STG7_20", "pik_01", false, "STG7_Koopa_Phase1_enter"},
    // The epilogue, one map after another at the same step of the story; only the credits come a step later.
    {"epi_sea_view", 11, "STG8_END", "gor_12", false, "epilogue", true},
    {"epi_farewell", 11, "STG8_END", "gor_00", false, "epilogue", true},
    {"epi_sailing", 11, "STG8_END", "muj_21", false, "epilogue", true},
    {"epi_home", 11, "STG8_END", "aaa_00", false, "epilogue", true},
    {"epi_credits", 11, "STG9_00", "end_00", false, "staff_credit"},
};
const int SCENE_COUNT = sizeof(SCENES) / sizeof(SCENES[0]);
const int CHAPTER_COUNT = 12;

std::string GetLabel(const Scene& scene) {
    std::string label = "SCREENING_ROOM_";
    for (const char* c = scene.id; *c != '\0'; c++) {
        label += static_cast<char>(toupper(*c));
    }
    return label;
}
bool IsWatched(const Scene& scene) { return GetSavedNumber(std::string("scene.") + scene.id) != 0; }
/** The player's own story is past it. */
int s_OwnStory = 0;  // (in the room a quiet step of the story takes its place)
bool IsKnown(const Scene& scene) { return s_OwnStory > FindStory(scene.before); }

int CountWatched(int chapter) {
    int count = 0;
    for (const Scene& scene : SCENES) {
        count += (chapter < 0 || scene.chapter == chapter) && IsWatched(scene) ? 1 : 0;
    }
    return count;
}
int CountScenes(int chapter) {
    int count = 0;
    for (const Scene& scene : SCENES) {
        count += scene.chapter == chapter ? 1 : 0;
    }
    return count;
}

/** The scene that is on. */
const Scene* s_Scene = nullptr;
int s_FreeFrames = 0;
/** The map before it is gone, and the scene's own is there. */
bool s_HasLeft = false, s_IsThere = false;
/** The mode is to end at once, in the middle of whatever the game shows. */
bool s_IsCut = false;

/** What is said once Mario is back. */
void SayAtEnd(const std::string& text) {
    AfterMode([text] { Talk([text] { Say(text); }); });
}

void Finish(const Scene& scene, bool isSeen) {
    if (!isSeen) {
        SayAtEnd(GetText("SCREENING_ROOM_STOPPED"));
        return;
    }
    SaveNumber(std::string("scene.") + scene.id, 1);
    portDiscoverUsed("screening_room");
    portModeGoal(PB_CHAPTERS, "screen_first");
    if (CountWatched(scene.chapter) == CountScenes(scene.chapter)) {
        portModeGoal(PB_CHAPTERS, "screen_card");
    }
    if (CountWatched(-1) == SCENE_COUNT) {
        portModeGoal(PB_CHAPTERS, "screen_all");
    }
    SayAtEnd(FormatLabel("SCREENING_ROOM_SEEN", {GetText(GetLabel(scene)), std::to_string(CountWatched(-1)), std::to_string(SCENE_COUNT)}));
}

/** The map is being left, by the story or by a door. */
bool IsLeavingMap() {
    const maplink::Manager* links = maplink::g_Instance;
    return links != nullptr && links->m_Step >= maplink::Manager::STEP_FIELD && links->m_Step <= maplink::Manager::STEP_EXIT_END &&
           (links->m_Step >= maplink::Manager::STEP_EXIT_START || (links->m_Flags & maplink::Manager::FLAG_EXIT) != 0);
}

/**
 * The scene is over when the story has gone on and the player has been free for a moment, or when the map is left. Watched
 * from the first frame on its map, as many scenes are over before anybody could walk.
 */
void WatchScene() {
    const maplink::Manager* links = maplink::g_Instance;
    const bool isLoaded = links != nullptr && wld::fld::g_Manager->m_MapLoaded && links->m_Step >= maplink::Manager::STEP_ENTER;
    const bool isStopped = IsStopHeld();
    if (!s_IsThere) {
        s_HasLeft = s_HasLeft || !isLoaded || links->m_Step >= maplink::Manager::STEP_EXIT_START;
        s_IsThere = s_HasLeft && isLoaded && links->m_Step < maplink::Manager::STEP_EXIT_START && pouch::g_PouchData->mapName == s_Scene->map;
        if (s_IsThere) {
            fprintf(stderr, "[screening] %s: begins\n", s_Scene->id);
        }
    }
    bool isOver = false;
    if (s_IsThere && isLoaded) {
        const bool isPast = GetStory() != FindStory(s_Scene->before);
        s_FreeFrames = IsFree() ? s_FreeFrames + 1 : 0;
        // (the credits would end on the title)
        isOver = (isPast && (s_FreeFrames > 45 || pouch::g_PouchData->mapName == "end_00")) || (IsLeavingMap() && (isPast || s_Scene->isCut));
    }
    if (isLoaded && (isStopped || isOver)) {
        fprintf(stderr, "[screening] %s: %s\n", s_Scene->id, isOver ? "seen" : "stopped");
        Finish(*s_Scene, isOver);
        s_Scene = nullptr;
        s_IsCut = true;
        features::LeaveMode();
    }
}

/** A cut ends the map as a game over does; the framework then starts the player's own game again. */
FrameFunction s_Cut([](bool) {
    wld::fld::Manager* const field = wld::fld::g_Manager;
    if (!features::IsModeOn() || field == nullptr) {
        s_IsCut = false;
        s_Scene = nullptr;
        return;
    }
    if (s_Scene != nullptr) {
        WatchScene();
        return;
    }
    const maplink::Manager* links = maplink::g_Instance;
    fade::Fade* const fade = fade::g_Manager->getFade(fade::CH_Field);
    if (s_IsCut && (fade == nullptr || fade->isEnd()) && field->m_MapLoaded && links != nullptr && links->m_Step >= maplink::Manager::STEP_ENTER) {
        field->m_ExitRequest = true;
    }
});

void Watch(const Scene& scene) {
    SetStory(FindStory(scene.before));
    // Peach's and Bowser's scenes begin with them, whatever entrance they come by.
    pouch::g_PouchData->requestSide = scene.chapter == 9 ? pouch::SIDE_PEACH : scene.chapter == 10 ? pouch::SIDE_KOOPA : pouch::SIDE_MARIO;
    // The scenes after the prologue lead somebody by the hand who walks behind Mario.
    if (scene.chapter >= 1 && scene.chapter <= 8 && pouch::g_PouchData->followingParty == 0) {
        pouch::g_PouchData->party[pouch::PARTY_CHRISTINE].joined = true;
        pouch::g_PouchData->followingParty = pouch::g_PouchData->followerPartyId = pouch::PARTY_CHRISTINE;
    }
    s_Scene = &scene;
    s_FreeFrames = 0;
    s_HasLeft = s_IsThere = false;
    GoTo(scene.map, scene.entrance, [](bool isThere) {
        if (!isThere) {
            s_Scene = nullptr;
            Say(GetText("SCREENING_ROOM_NO_WAY"));
            return;
        }
        WaitFor([] { return false; }, nullptr, true);  // Mario may walk; the frame function above ends it
    });
}

const char ROOM[] = "tik_06";
bool s_IsRoomOpen = false;  // the people of the picture sit in it
const char QUIET[] = "STG2_10";  // nothing of the story happens in this room then

/** Who is in the room, by Paper Cut's places: the projectionist first, then the audience, turned to the picture. */
// (The model is a kind from the character table; the names that rooms give their people are not in it, and end the game.
// This game has a sign where two of the audience stood in the original; they stand beside it.)
const struct {
    const char* model;
    f32 x, z, angle;
} PEOPLE[] = {
    {"キノピオ", -175.0f, -150.0f, 90.0f}, {"情開キノピコ", -50.0f, 100.0f, 270.0f}, {"水夫", 20.0f, -170.0f, 270.0f}, {"キノピオ", 90.0f, -70.0f, 270.0f},
};

features::EachFrame s_Leave([] { s_IsRoomOpen = s_IsRoomOpen && features::IsModeOn(); });

void Open();

/** Mario walks about in the room until he talks to somebody or goes. */
void Look() {
    WaitFor(
        [] { return pouch::g_PouchData->mapName != ROOM || (IsFree() && (!GetScriptValue("screening.talk").empty() || IsStopHeld())); },
        [] {
            const std::string talk = GetScriptValue("screening.talk");
            SetScriptValue("screening.talk", "");
            if (talk.empty() || pouch::g_PouchData->mapName != ROOM) {
                return;  // (without a further step the mode ends)
            }
            if (talk == "0") {
                Open();
            } else {
                Say(portTr("Shh! The picture's about to start."), Look);
            }
        },
        true);
}

void Enter() {
    SetStory(FindStory(QUIET));
    pouch::g_Switch->setGsw("GSW_IRI_NUM", 0);  // (a Trouble has its client in here)
    SetScriptValue("screening.talk", "");
    GoTo(ROOM, "e_bero", [](bool isThere) {
        if (!isThere) {
            Say(GetText("SCREENING_ROOM_NO_WAY"));
            return;
        }
        for (size_t i = 0; i < std::size(PEOPLE); i++) {
            float place[3] = {PEOPLE[i].x, 200.0f, PEOPLE[i].z};
            if (portMapEditsFloor(place) == 0) {
                place[1] = 0.0f;
            }
            const math::Vec3 at = ToRoom(ROOM, place[0], place[1], place[2]);
            const std::string key = "screening." + std::to_string(i) + ".";
            SetScriptValue(key + "model", PEOPLE[i].model);
            SetScriptValue(key + "x", std::to_string(at.get_x()));
            SetScriptValue(key + "y", std::to_string(at.get_y()));
            SetScriptValue(key + "z", std::to_string(at.get_z()));
            SetScriptValue(key + "angle", std::to_string(PEOPLE[i].angle));
        }
        SetScriptValue("screening.count", std::to_string(std::size(PEOPLE)));
        s_IsRoomOpen = true;
        Call("screening_room::place", Look);
    });
}

void OpenChapter(int chapter) {
    std::vector<const Scene*> scenes;
    std::vector<std::string> rows;
    for (const Scene& scene : SCENES) {
        if (scene.chapter == chapter && IsKnown(scene)) {
            scenes.push_back(&scene);
            rows.push_back(FormatLabel(IsWatched(scene) ? "SCREENING_ROOM_ROW_SEEN" : "SCREENING_ROOM_ROW", {GetText(GetLabel(scene))}));
        }
    }
    if (rows.empty()) {
        Say(GetText("SCREENING_ROOM_LATER"), Open);
        return;
    }
    Ask(GetText("SCREENING_ROOM_WHICH"), rows, [scenes](int row) {
        if (row < 0) {
            Open();
            return;
        }
        const Scene& scene = *scenes[row];
        Say(GetText(scene.isAhead ? "SCREENING_ROOM_GO" : "SCREENING_ROOM_STARTS"), [&scene] { Watch(scene); });
    });
}

void Open() {
    std::vector<std::string> rows = {GetText("SCREENING_ROOM_PROLOGUE")};
    for (int i = 1; i <= 8; i++) {
        rows.push_back(FormatLabel("SCREENING_ROOM_CHAPTER", {std::to_string(i), std::to_string(CountWatched(i)), std::to_string(CountScenes(i))}));
    }
    rows.push_back(FormatLabel("SCREENING_ROOM_PEACH", {std::to_string(CountWatched(9)), std::to_string(CountScenes(9))}));
    rows.push_back(FormatLabel("SCREENING_ROOM_BOWSER", {std::to_string(CountWatched(10)), std::to_string(CountScenes(10))}));
    rows.push_back(FormatLabel("SCREENING_ROOM_EPILOGUE", {std::to_string(CountWatched(11)), std::to_string(CountScenes(11))}));
    Ask(FormatLabel("SCREENING_ROOM_OPEN", {std::to_string(CountWatched(-1)), std::to_string(SCENE_COUNT)}), rows, [](int row) {
        if (row >= 0) {
            OpenChapter(row);
        } else {
            Look();
        }
    });
}

bool s_IsOpen = false;
const Scene* s_Asked = nullptr;  // shown at once, without the room
Mode s_Mode("screening_room", [] {
    s_IsOpen = true;
    s_OwnStory = GetStory();
    if (s_Asked != nullptr) {
        Watch(*s_Asked);
        s_Asked = nullptr;
        return;
    }
    Enter();
});
FrameFunction s_Watch([](bool) { s_IsOpen = s_IsOpen && features::IsModeOn(); });

}  // namespace

bool screening_room::IsHere() { return s_IsRoomOpen && features::IsModeOn() && pouch::g_PouchData->mapName == ROOM; }
}  // namespace pce

using namespace pce;

extern "C" {

int portScreeningOn(void) { return portLabOn("screening_room") != 0 && portModeOn("screening") != 0 ? 1 : 0; }
int portScreeningCount(void) { return SCENE_COUNT; }
int portScreeningWatchedCount(void) { return CountWatched(-1); }
/** The scene being watched, -1: none. */
int portScreeningActive(void) { return s_Scene != nullptr ? static_cast<int>(s_Scene - SCENES) : -1; }
int portScreeningRoomHere(void) { return s_IsOpen && features::IsModeOn() ? 1 : 0; }

int portScreeningRoomVisit(const char** why) {
    *why = portScreeningOn() == 0           ? "The screening room is off (Settings, Modes)."
           : portScreeningRoomHere() != 0 ? "Mario is in the screening room."
                                          : runs::GetStartRefusal("screening_room");
    if (*why != nullptr) {
        return 0;
    }
    s_Asked = nullptr;  // (a scene that was asked for before and never began)
    runs::AskStart("screening_room");
    return 1;
}

const char* portScreeningRefusal(int i) {
    if (i < 0 || i >= SCENE_COUNT) {
        return "No such scene.";
    }
    if (portScreeningOn() == 0) {
        return "The screening room is off (Settings, Modes).";
    }
    if (portScreeningActive() >= 0) {
        return "A scene is showing.";
    }
    if (portScreeningRoomHere() != 0) {
        return "Mario is in the screening room.";  // (the projectionist has the programme there)
    }
    if (const char* const why = runs::GetStartRefusal("screening_room")) {
        return why;
    }
    if (pce_IsOpenWorld()) {
        return "Not on an open-world randomizer file.";
    }
    return GetStory() > FindStory(SCENES[i].before) ? nullptr : "Not seen in the story yet.";
}

const char* portScreeningRequest(int i) {
    const char* const why = portScreeningRefusal(i);
    if (why != nullptr) {
        fprintf(stderr, "[screening] refused: %d: %s\n", i, why);
        return why;
    }
    s_Asked = &SCENES[i];
    runs::AskStart("screening_room");
    fprintf(stderr, "[screening] asked: %s\n", s_Asked->id);
    return nullptr;
}

}  // extern "C"

/** For the tests: shows the scene at once. False: there is none of that name. */
bool pce_ShowScene(const std::string& id) {
    for (const Scene& scene : SCENES) {
        if (id == scene.id) {
            s_Asked = &scene;
            features::RequestMode("screening_room");
            return true;
        }
    }
    return false;
}
