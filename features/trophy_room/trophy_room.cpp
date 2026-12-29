// Paper Cut's trophy room (port/postgame.h) in this game: the room of the Thousand-Year Door with the Crystal Stars that the
// file has on their pedestals, the bosses it has beaten around them as small figures, and the achievements' plaques while
// Mario stands on the pedestal in the middle (the board is Paper Cut's own, settings/features/postgame.cpp). It is a mode, so
// nothing that happens in it stays, and Mario is back where he was once he leaves by either way or holds the button to stop.
#include <math.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "math/vec3.h"
#include "mode_kit/kit.h"
#include "shared/shared.h"
#include "ui/hud/monosiri.h"
#include "paper_cut/runs_start.h"
#include "port/achievements.h"
#include "port/practice.h"
#include "port/labs.h"
#include "port/modes.h"
#include "port/postgame.h"
#include "port/screening.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

extern "C" int portMapEditsFloor(float p[3]);  // places.cpp

namespace pce {
namespace {

using namespace modes;

const char MODE[] = "trophy_room";
const char MAP[] = "tik_05";
// The part of Chapter 2 in which nothing of the story happens in this room.
const char QUIET[] = "STG2_10";

// Lengths are in this game's units, a tenth of the GameCube version's, whose places these are.
struct Figure {
    const char* model;  // the game's name for the character
    const char* kind;   // whose words of the Tattle Log are read at it; null: it has none
    f32 scale;
    int boss;  // of portModeBossBeaten; -1: `flag`
    f32 x, z;
    const char* flag = nullptr;
};
const Figure FIGURES[] = {
    {"ゲッソー", "GESSO", 0.16f, 1, -20.5f, -11.0f},
    {"ゴールドチョロボン", "GOLD_CHOROBON", 1.0f, 2, -33.0f, -15.0f},
    {"ゴンババ", "GONBABA", 0.16f, 3, -36.0f, -30.0f},
    {"マジョリン", "MAJOLYNE1", 0.55f, 4, -29.0f, -23.5f},
    {"マリリン", "MARILYN1", 0.5f, 4, -21.5f, -34.5f},
    {"ボスロボット", "MAGNUM_BATTENDER", 0.3f, 5, -32.0f, -44.0f},
    {"ガンス", "MACHO_GANCE", 0.45f, 6, -15.0f, -45.0f},
    {"ランペル", "RAMPELL", 0.6f, 7, -24.0f, -54.0f},
    {"コルテス", "CORTEZ", 0.3f, 8, -7.0f, -52.0f},
    {"第三勢力幹部", "KANBU3", 0.55f, 9, 7.0f, -52.0f},
    {"モアモア", "MOAMOA", 0.2f, 10, 24.0f, -54.0f},
    {"バッテンダー２", "MAGNUM_BATTENDER_MKII", 0.3f, 11, 15.0f, -45.0f},
    {"ブンババ", "BUNBABA", 0.16f, 12, 32.0f, -44.0f},
    {"第三勢力総統", "BATTEN_LEADER", 0.55f, 13, 21.5f, -34.5f},
    {"クッパ", "KOOPA", 0.45f, 14, 36.0f, -30.0f},
    {"カメックババ", "KAMEC_OBABA", 0.65f, 14, 29.0f, -23.5f},
    {"影の女王", "BLACK_PEACH", 0.5f, 15, 19.5f, -9.5f},
    {"ゾンババ", "ZONBABA", 0.16f, -1, 33.0f, -15.0f, "GSWF_JON_ZONBABA_DEAD"},
    // The bosses that only this game has.
    {"コブロン", nullptr, 0.6f, -1, -20.0f, -2.0f, "GSWF_JON_KOBURON_KILLED"},
    {"キノシコワ", "CHAMPION", 0.8f, -1, 20.0f, -2.0f, "GSWF_TOU_PRINCE_LAST_WIN"},
};
const int FIGURE_COUNT = sizeof(FIGURES) / sizeof(FIGURES[0]);
const float FROM_ABOVE = 360.0f;  // where the look for a floor begins, in the GameCube version's units
std::vector<const Figure*> s_Shown;

const f32 STAR_PLACES[7][3] = {{0.0f, 5.0f, -39.0f},   {11.2f, 5.0f, -34.0f},  {14.0f, 5.0f, -22.0f}, {6.2f, 5.0f, -12.0f},
                               {-6.2f, 5.0f, -12.0f}, {-14.0f, 5.0f, -22.0f}, {-11.2f, 5.0f, -34.0f}};
const f32 PEDESTAL_X = 0.0f, PEDESTAL_Z = -25.0f, PEDESTAL_RADIUS = 6.0f;

bool s_IsHere = false, s_IsOnPedestal = false, s_WantsWall = false;
int s_Stars = 0;    // the Crystal Stars set out, one bit each
int s_LookStar = -1;  // the one that the camera is at
int s_Figures = 0;  // how many of the bosses are beaten
int s_Frames = 0;

void Look();

void Leave() { s_IsHere = s_IsOnPedestal = s_WantsWall = false; }

/** The whole wall of plaques: those that are earned first. */
void ShowWall() {
    std::string text;
    int count = 0, earned = 0;
    for (const bool isEarned : {true, false}) {
        for (int i = 0; i < portAchievementCount(); i++) {
            if (portAchievementHidden(i) != 0 || (portAchievementEarned(i) != nullptr) != isEarned) {
                continue;
            }
            count++;
            earned += isEarned ? 1 : 0;
            if (isEarned) {
                text += std::string("\n") + portTr(portAchievementName(i));
            }
        }
    }
    Say(FormatLabel("TROPHY_ROOM_PLAQUES", {std::to_string(earned), std::to_string(count)}) + text, Look);
}

/** The poses of a figure's model: every motion's animations that the front of the paper has, each once. */
struct Pose {
    std::string motion, name;
};
std::vector<Pose> GetPoses(wld::chr::Chr* figure) {
    std::vector<Pose> poses;
    std::set<std::string> known;
    for (const auto& motion : figure->m_ModelLoads.m_Motions) {
        for (const auto& entry : motion.styles[0]) {
            if (known.insert(entry.name).second) {
                poses.push_back({motion.name, entry.key});
            }
        }
    }
    return poses;
}

/** The figure's next pose; after the last one it stands as at first. "" when it has only one. */
std::string TurnPose(int at) {
    static int s_Figure = -1, s_Pose = 0;
    static Pose s_First;
    wld::chr::Chr* const figure = wld::fld::npc::g_Manager->find(("trophy_room_" + std::to_string(at)).c_str());
    const std::vector<Pose> poses = figure != nullptr ? GetPoses(figure) : std::vector<Pose>();
    if (poses.size() < 2) {
        return "";
    }
    if (s_Figure != at) {
        s_Figure = at;
        s_Pose = 0;
        const wld::chr::ModelCtrl& model = figure->m_ModelLoads;
        s_First = {model.m_MotionName, model.m_AnimeNames.empty() ? std::string() : model.m_AnimeNames[0]};
    }
    s_Pose = (s_Pose + 1) % static_cast<int>(poses.size() + 1);
    const Pose& pose = s_Pose == 0 ? s_First : poses[static_cast<size_t>(s_Pose - 1)];
    figure->changeMotion(pose.motion.c_str());
    figure->changeAnime(pose.name.c_str(), 0, 0.0f, true, false);
    return " (" + std::to_string(s_Pose + 1) + " / " + std::to_string(poses.size() + 1) + ")";
}

std::string GetFigureName(const Figure& figure, std::string* place = nullptr, std::string* words = nullptr) {
    const ui::hud::MonosiriData* const log =
        figure.kind != nullptr ? ui::hud::GetMonosiriData((std::string("UNITKIND_ENEMY_") + figure.kind).c_str()) : nullptr;
    const auto get = [](const char* label) { return label != nullptr ? shared::ToUtf8(hud::GetGameText(label)) : std::string(); };
    if (place != nullptr && log != nullptr) {
        *place = get(log->place);
        *words = get(log->logText);
    }
    return log != nullptr ? get(log->name) : std::string();
}

/** The Crystal Stars set out, by number from 0. */
std::vector<int> GetStars() {
    std::vector<int> stars;
    for (int i = 0; i < 7; i++) {
        if ((s_Stars >> i & 1) != 0) {
            stars.push_back(i);
        }
    }
    return stars;
}

const wld::fld::data::ItemData* GetStarItem(int star) {
    const char* const STARS[] = {"DIAMOND_STAR", "EMERALDSTAR", "GOLD_STAR", "RUBYSTAR", "SAPPHIRESTAR", "GARNETSTAR", "CRYSTAL_STAR"};
    return wld::fld::data::GetItemData((std::string("ITEM_KEY_") + STARS[star]).c_str());
}

void ShowExhibits();

/** Beside an exhibit, a figure or after them all a star: the camera at it, its name, its place and what is written about it. */
void ShowExhibit(int at, const std::string& pose = "") {
    const int figures = static_cast<int>(s_Shown.size()), count = figures + static_cast<int>(GetStars().size());
    at = (at + count) % count;
    const int star = at >= figures ? GetStars()[static_cast<size_t>(at - figures)] : -1;
    std::string text, place, words;
    if (star >= 0) {
        const wld::fld::data::ItemData* const item = GetStarItem(star);
        if (item != nullptr) {
            text = item->labelName != nullptr ? shared::ToUtf8(hud::GetGameText(item->labelName)) : "";
            words = item->contentsLabel != nullptr ? shared::ToUtf8(hud::GetGameText(item->contentsLabel)) : "";
        }
        place = portTr("A Crystal Star");
        const math::Vec3 spot = ToRoom(MAP, STAR_PLACES[star][0] * 10.0f, STAR_PLACES[star][1] * 10.0f, STAR_PLACES[star][2] * 10.0f);
        SetScriptValue("trophy.look_x", std::to_string(spot.get_x()));
        SetScriptValue("trophy.look_y", std::to_string(spot.get_y()));
        SetScriptValue("trophy.look_z", std::to_string(spot.get_z()));
    } else {
        text = GetFigureName(*s_Shown[static_cast<size_t>(at)], &place, &words);
    }
    SetScriptValue("trophy.look", star >= 0 ? "" : std::to_string(at));
    s_LookStar = star;
    text = (text.empty() ? portTr("Exhibit") + std::string(" ") + std::to_string(at + 1) + " / " + std::to_string(count) : text) + pose;
    text += (place.empty() ? "" : "\n" + place) + (words.empty() ? "" : "\n" + words);
    Call("trophy_room::LookAt", [at, star, text] {
        std::vector<std::string> rows = {portTr("Next"), portTr("Previous"), portTr("Exhibits")};
        if (star < 0) {
            rows.push_back(portTr("Pose"));
        }
        Ask(text, rows, [at](int row) {
            switch (row) {
            case 0: ShowExhibit(at + 1); break;
            case 1: ShowExhibit(at - 1); break;
            case 2: ShowExhibits(); break;
            case 3: ShowExhibit(at, TurnPose(at)); break;
            default: Call("trophy_room::LookBack", Look);
            }
        });
    });
}

/** Every exhibit there can be, "???" for one that is still missing. */
void ShowExhibits() {
    std::vector<std::string> rows;
    std::vector<int> places;  // of the exhibit that a row stands for, -1: missing
    const auto add = [&](const std::string& name, int at) {
        rows.push_back(at >= 0 ? (name.empty() ? portTr("Exhibit") + std::string(" ") + std::to_string(at + 1) : name) : "???");
        places.push_back(at);
    };
    for (const Figure& figure : FIGURES) {
        const auto shown = std::find(s_Shown.begin(), s_Shown.end(), &figure);
        add(GetFigureName(figure), shown != s_Shown.end() ? static_cast<int>(shown - s_Shown.begin()) : -1);
    }
    const std::vector<int> stars = GetStars();
    for (int i = 0; i < 7; i++) {
        const auto shown = std::find(stars.begin(), stars.end(), i);
        const wld::fld::data::ItemData* const item = GetStarItem(i);
        add(item != nullptr && item->labelName != nullptr ? shared::ToUtf8(hud::GetGameText(item->labelName)) : "",
            shown != stars.end() ? static_cast<int>(s_Shown.size()) + static_cast<int>(shown - stars.begin()) : -1);
    }
    const std::string text = std::string(portTr("Exhibits")) + " " + std::to_string(s_Shown.size() + stars.size()) + " / " + std::to_string(rows.size());
    Ask(text, rows, [places](int row) {
        if (row < 0) {
            Call("trophy_room::LookBack", Look);
        } else if (places[static_cast<size_t>(row)] < 0) {
            ShowExhibits();
        } else {
            ShowExhibit(places[static_cast<size_t>(row)]);
        }
    });
}

/** The screening room's usher: Paper Cut's words. */
void TalkUsher() {
    Ask(portTr("The screening room's through here! Any scene you've already seen, played again on a paper stage. Shall I show you in?"),
        {portTr("Go in")}, [](int row) {
            if (row != 0) {
                Look();
                return;
            }
            Say(portTr("Right this way!"), [] { AfterMode([] { features::RequestMode("screening_room"); }); });
        }, "TROPHY_ROOM_NO");
}

/** Mario looks around until he leaves. */
void Look() {
    WaitFor(
        [] {
            if (pouch::g_PouchData->mapName != MAP) {
                return true;
            }
            const wld::fld::player::Player* mario = features::GetPlayer();
            if (mario != nullptr) {
                const math::Vec3 pedestal = ToRoom(MAP, PEDESTAL_X * 10.0f, 0.0f, PEDESTAL_Z * 10.0f);
                s_IsOnPedestal =
                    hypotf(mario->m_Position.get_x() - pedestal.get_x(), mario->m_Position.get_z() - pedestal.get_z()) < PEDESTAL_RADIUS;
            }
            return IsFree() && (s_WantsWall || !GetScriptValue("trophy.talk").empty() || IsStopHeld());
        },
        [] {
            const std::string talk = GetScriptValue("trophy.talk");
            SetScriptValue("trophy.talk", "");
            if (talk == "usher" && pouch::g_PouchData->mapName == MAP) {
                TalkUsher();
            } else if (!talk.empty() && !s_Shown.empty() && pouch::g_PouchData->mapName == MAP) {
                ShowExhibit(atoi(talk.c_str()));
            } else if (s_WantsWall && pouch::g_PouchData->mapName == MAP) {
                s_WantsWall = false;
                ShowWall();
            } else {
                Leave();  // (without a further step the mode ends)
            }
        },
        true);
}

void Begin() {
    // What the player's own story has, before the mode's quiet one takes its place.
    s_Stars = pouch::g_PouchData->starStones >> 1 & 0x7f;
    s_Figures = 0;
    int shown = 0;
    s_Shown.clear();
    for (const Figure& figure : FIGURES) {
        if (figure.boss >= 0 ? portModeBossBeaten(figure.boss) == 0 : !pouch::g_Switch->getGswf(figure.flag)) {
            continue;
        }
        s_Figures++;
        const std::string key = "trophy." + std::to_string(shown++) + ".";
        SetScriptValue(key + "model", figure.model);
        SetScriptValue(key + "scale", std::to_string(figure.scale));
        s_Shown.push_back(&figure);
    }
    SetScriptValue("trophy.count", std::to_string(shown));
    SetScriptValue("trophy.talk", "");
    SetScriptValue("trophy.can_talk", portLabOn("trophy_gallery") != 0 ? "1" : "0");
    SetStory(FindStory(QUIET));
    GoTo(MAP, "w_bero", [](bool isThere) {
        if (!isThere) {
            Say(GetText("TROPHY_ROOM_NO_WAY"));
            return;
        }
        s_IsHere = true;
        s_WantsWall = false;
        for (size_t i = 0; i < s_Shown.size(); i++) {
            // On the floor under his place: the room's ground, or the raised floor before the Door.
            float place[3] = {s_Shown[i]->x * 10.0f, FROM_ABOVE, s_Shown[i]->z * 10.0f};
            if (portMapEditsFloor(place) == 0) {
                place[1] = 0.0f;
            }
            const math::Vec3 at = ToRoom(MAP, place[0], place[1], place[2]);
            const std::string key = "trophy." + std::to_string(i) + ".";
            SetScriptValue(key + "x", std::to_string(at.get_x()));
            SetScriptValue(key + "y", std::to_string(at.get_y()));
            SetScriptValue(key + "z", std::to_string(at.get_z()));
        }
        SetScriptValue("trophy.usher.model", portScreeningOn() != 0 ? "キノピオ" : "");
        float place[3] = {-200.0f, FROM_ABOVE, 300.0f};
        if (portMapEditsFloor(place) == 0) {
            place[1] = 0.0f;
        }
        const math::Vec3 usher = ToRoom(MAP, place[0], place[1], place[2]);
        SetScriptValue("trophy.usher.x", std::to_string(usher.get_x()));
        SetScriptValue("trophy.usher.y", std::to_string(usher.get_y()));
        SetScriptValue("trophy.usher.z", std::to_string(usher.get_z()));
        Call("trophy_room::place", [] {
            ShowNotice(portTr("Stand on the pedestal to read the plaques."));
            Look();
        });
    });
}
Mode s_Mode(MODE, Begin);

FrameFunction s_Watch([](bool) {
    s_Frames++;
    if (s_IsHere && !features::IsModeOn()) {
        Leave();
    }
});

/** The Crystal Stars over their pedestals; the room itself has none while the story isn't at the Door. */
hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (portTrophyRoomHere() == 0) {
        return;
    }
    // This is drawn over the game's windows, so no star shows while somebody speaks, but for the one that is looked at.
    const bool isFree = hud::IsFieldFree();
    s_LookStar = isFree ? -1 : s_LookStar;
    for (int i = 0; i < 7; i++) {
        if ((s_Stars >> i & 1) == 0 || (!isFree && i != s_LookStar)) {
            continue;
        }
        const math::Vec3 place = ToRoom(MAP, STAR_PLACES[i][0] * 10.0f, STAR_PLACES[i][1] * 10.0f, STAR_PLACES[i][2] * 10.0f);
        const f32 height = place.get_y() + 2.5f + 0.4f * sinf(static_cast<f32>(s_Frames) * 0.07f + static_cast<f32>(i));
        hud::Point middle, side;
        if (hud::Project(math::Vec3(place.get_x(), height, place.get_z()), &middle) &&
            hud::Project(math::Vec3(place.get_x() + 2.2f, height, place.get_z()), &side)) {
            // The world map's picture of this star; it has some room around it.
            const std::string star = "menu/Map_StarStone/Map_StraStone_On." + std::to_string(i + 1);
            const f32 size = std::max(30.0f, 2.7f * hypotf(side.x - middle.x, side.y - middle.y));
            canvas.picture(middle.x - size * 0.5f, middle.y - size * 0.5f, size, size, star);
        }
    }
});

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

int portTrophyRoomHere(void) { return s_IsHere && features::IsModeOn() && pouch::g_PouchData->mapName == MAP ? 1 : 0; }
int portTrophyRoomOnPedestal(void) { return portTrophyRoomHere() != 0 && s_IsOnPedestal ? 1 : 0; }
int portTrophyRoomFull(void) { return portTrophyRoomHere() != 0 && s_Stars == 0x7f && s_Figures == FIGURE_COUNT ? 1 : 0; }

int portTrophyRoomVisit(const char** why) {
    *why = portTrophyRoomHere() != 0 ? "Mario is in the trophy room." : runs::GetStartRefusal(MODE);
    if (*why != nullptr) {
        return 0;
    }
    runs::AskStart(MODE);
    return 1;
}

/** The wall can be asked for from anywhere in the room; on the pedestal Paper Cut's board is up instead. */
int portTrophyGalleryOn(void) { return portTrophyRoomHere() != 0 && !s_IsOnPedestal && portLabOn("trophy_gallery") != 0 ? 1 : 0; }
int portTrophyGalleryUp(void) { return 0; }
int portTrophyGalleryAsk(const char** why) {
    if (portTrophyGalleryOn() == 0) {
        *why = "Mario is not in the trophy room.";
        return 0;
    }
    s_WantsWall = true;
    return 1;
}

}  // extern "C"
