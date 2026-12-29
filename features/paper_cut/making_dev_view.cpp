// Paper Cut's developer view and its flight through the room (extern/paper_cut/include/port/dev_view.h) with this game's
// own exits, triggers and characters.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <array>
#include <set>
#include <string>
#include <typeinfo>
#include <vector>

#include "collision/hit/check_c_tree.h"
#include "collision/manager.h"
#include "gfx/camera.h"
#include "global/c_collision_scene.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "port/dev_view.h"
#include "port/labs.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace {

namespace hud = pce::hud;
namespace tools = pce::tools;
using wld::fld::cases::Obj;
using wld::fld::maplink::LinkNode;
using wld::fld::player::Player;

const char NOT_SHOWN[] = "The developer view is in Labs.";
const char NOT_ONLINE[] = "Not while playing online.";
const char NOT_IN_REPLAY[] = "Not in a replay.";

// The colours the page shows beside the names.
const hud::Color TRIGGER = 0x40ff60e0, EXIT = 0xff40ffe0, MARIO = 0xffffffe0, ENEMY = 0xff6060e0, OTHER = 0xffc080e0, WALL = 0x60e0ffb0;

const float TWO_PI = 6.2831853f;
const float FLIGHT_SPEED = 36.0f;  // a second: 6 of the GameCube game's units in each of its 60 frames, ten to one of these
const float FLIGHT_FAST = 3.0f;
const float STICK_REST = 0.18f;
const float WALLS_WIDTH = 16.0f, WALLS_HEIGHT = 8.0f;  // half the box in which the walls are drawn
const u32 WALLS_MAX = 512;
const float FAR_AWAY = 240.0f;  // nothing past this from Mario is drawn

// ---------------------------------------------------------------------------------------------------------------------
// The room
// ---------------------------------------------------------------------------------------------------------------------

/** Mario on the field with a map around him, or null. */
Player* GetMario() {
    return tools::IsInGame() && !tools::IsInBattle() && !tools::IsLoadingMap() ? tools::GetMario() : nullptr;
}

wld::fld::maplink::Manager* GetLinks() { return wld::fld::g_Manager != nullptr ? wld::fld::g_Manager->m_MaplinkManager : nullptr; }

/** "Access" of a case that waits for Mario's look at a thing (wld::fld::cases::Check_Access): the game's own names. */
std::string GetCondition(const Obj& trigger) {
    if (trigger.m_Check == nullptr) {
        return "?";
    }
    const char START[] = "Check_";
    const char* const name = strstr(typeid(*trigger.m_Check).name(), START);
    std::string condition = name != nullptr ? name + strlen(START) : "?";
    if (condition.size() > 1 && condition.back() == 'E') {
        condition.pop_back();  // the end of a name in namespaces, as the compiler writes it
    }
    return condition;
}

/** The enabled cases, without those that are the ways out: the list of exits has them. */
std::vector<const Obj*> GetTriggers() {
    std::vector<const Obj*> triggers;
    const wld::fld::cases::Manager* const cases = wld::fld::cases::g_Manager;
    for (u32 i = 0; cases != nullptr && i < wld::fld::cases::Manager::OBJ_NUM; i++) {
        const Obj* const trigger = cases->m_Active[i];
        if (trigger == nullptr || (trigger->m_Flags & Obj::FLAG_ENABLED) == 0 || trigger->m_Name[0] == '\0') {
            continue;
        }
        const std::string condition = GetCondition(*trigger);
        if (condition != "Bero" && condition != "Dokan" && condition != "Door") {
            triggers.push_back(trigger);
        }
    }
    return triggers;
}

bool IsPlace(const math::Vec3& place) {
    return isfinite(place.get_x()) && isfinite(place.get_y()) && isfinite(place.get_z()) && place.Length() > 0.001f;
}

/** Where a trigger is, as far as the game says. */
bool GetPlace(const Obj& trigger, math::Vec3* place) {
    *place = trigger.m_HasPos ? trigger.m_Pos : trigger.m_HitPos;
    if (!IsPlace(*place) && trigger.m_Locate[0] != '\0') {
        if (wld::chr::Chr* const chr = wld::chr::GetManagerHandle(trigger.m_Locate, wld::chr::ChrHandle()).get()) {
            *place = chr->m_Position;
        }
    }
    return IsPlace(*place);
}

// ---------------------------------------------------------------------------------------------------------------------
// The flight
// ---------------------------------------------------------------------------------------------------------------------

struct Flight {
    bool isOn = false;
    Player* mario = nullptr;  // whom it has taken over, null while a scene has him
    std::string map;
    bool hadTests = true;  // he ran against walls before
    math::Vec3 place;
    Uint64 time = 0;
} s_Flight;

std::string GetMap() { return pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName : std::string(); }

/** Gives Mario back to the game, where he is. */
void Land(Player* mario) {
    if (mario != nullptr && mario == s_Flight.mario && s_Flight.map == GetMap()) {
        mario->setCheckToHitMap(s_Flight.hadTests);
    }
    s_Flight.mario = nullptr;
}

float ReadStick(int axis) {
    const float value = hid::g_Manager->m_Sticks[axis];
    return fabsf(value) < STICK_REST ? 0.0f : value;
}

bool s_IsRising = false, s_IsSinking = false;  // the buttons A and B, which the game doesn't get meanwhile

void Fly() {
    if (!s_Flight.isOn && s_Flight.mario == nullptr) {
        return;
    }
    if (!tools::IsInGame() || tools::IsLoadingMap()) {
        s_Flight.mario = nullptr;  // he is gone with his room
        return;
    }
    if (tools::IsInBattle()) {
        return;
    }
    Player* const mario = tools::GetMario();
    if (s_Flight.isOn && portDevViewRefusal(1) != nullptr) {
        portNoclipSet(0);  // a session began, or a replay
    }
    if (!s_Flight.isOn || mario == nullptr || !tools::IsFieldFree() || hid::g_Manager == nullptr) {
        Land(mario);  // a scene moves him its own way
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    if (s_Flight.mario != mario || s_Flight.map != GetMap()) {
        s_Flight.mario = mario;
        s_Flight.map = GetMap();
        s_Flight.hadTests = mario->isCheckToHitMap();
        s_Flight.place = mario->getPos();
        s_Flight.time = now;
        mario->setCheckToHitMap(false);
    }
    const float seconds = std::min(static_cast<float>(now - s_Flight.time) * 1e-9f, 0.1f);
    s_Flight.time = now;
    const float way = seconds * FLIGHT_SPEED * ((hid::g_Manager->m_PadHold & hid::PAD_R) != 0 ? FLIGHT_FAST : 1.0f);
    // The stick is turned over already in mirror mode.
    const float right = ReadStick(0) * way, away = ReadStick(1) * way;
    const float rise = (s_IsRising ? way : 0.0f) - (s_IsSinking ? way : 0.0f);
    const float yaw = g_Wld->m_GfxObj->getCamera3d()->m_View->m_TargetRotDeg.GetY() * (TWO_PI / 360.0f);
    s_Flight.place = math::Vec3(s_Flight.place.get_x() + right * cosf(yaw) - away * sinf(yaw), s_Flight.place.get_y() + rise,
                                s_Flight.place.get_z() - right * sinf(yaw) - away * cosf(yaw));
    mario->setPos(s_Flight.place.get_x(), s_Flight.place.get_y(), s_Flight.place.get_z());
}
tools::Task s_Task(Fly);

pce::keys::Filter s_Filter([] { return s_Flight.isOn && s_Flight.mario != nullptr && !tools::IsInBattle() && tools::IsFieldFree(); },
                           [](pce::input::PlayerState& pad) {
                               s_IsRising = (pad.buttons & pce::input::Button_A) != 0;
                               s_IsSinking = (pad.buttons & pce::input::Button_B) != 0;
                               pad.buttons &= ~static_cast<uint32_t>(pce::input::Button_A | pce::input::Button_B);
                           });

// ---------------------------------------------------------------------------------------------------------------------
// The view
// ---------------------------------------------------------------------------------------------------------------------

void DrawLine(hud::Canvas& canvas, const math::Vec3& from, const math::Vec3& to, hud::Color color) {
    hud::Point a, b;
    if (hud::Project(from, &a) && hud::Project(to, &b)) {
        canvas.line(a, b, 2.0f, color);
    }
}

/** A place in hundredths, to tell whether two are the same. */
std::array<int, 3> GetSpot(const math::Vec3& at) {
    return {static_cast<int>(at.get_x() * 100.0f), static_cast<int>(at.get_y() * 100.0f), static_cast<int>(at.get_z() * 100.0f)};
}

/** A standing cylinder: two rings and four uprights. */
void DrawCylinder(hud::Canvas& canvas, const math::Vec3& at, float width, float depth, float height, hud::Color color) {
    const int PARTS = 12;
    const auto point = [&](int i, float y) {
        const float angle = static_cast<float>(i) * (TWO_PI / PARTS);
        return math::Vec3(at.get_x() + cosf(angle) * width * 0.5f, at.get_y() + y, at.get_z() + sinf(angle) * depth * 0.5f);
    };
    for (int i = 0; i < PARTS; i++) {
        DrawLine(canvas, point(i, 0.0f), point(i + 1, 0.0f), color);
        DrawLine(canvas, point(i, height), point(i + 1, height), color);
        if (i % 3 == 0) {
            DrawLine(canvas, point(i, 0.0f), point(i, height), color);
        }
    }
}

const int* GetParts() {
    static const int* const s_Parts = portSettingsDeclare("dev_view_parts", 15, 0, 15);
    return s_Parts;
}
bool IsShown() {
    static const int* const s_IsOn = portSettingsDeclare("dev_view", 0, 0, 1);
    return *s_IsOn != 0 && portDevViewRefusal(0) == nullptr;
}

/** The walls and floors round Mario as lines, those at his height or near it: a room has thousands, too many for one picture. */
void DrawFaces(hud::Canvas& canvas, const math::Vec3& around) {
    const math::Vec3 half(WALLS_WIDTH, WALLS_HEIGHT, WALLS_WIDTH);
    const auto found = g_CollisionScene != nullptr && g_CollisionScene->m_Scene != nullptr && g_CollisionScene->m_Scene->m_Tree != nullptr
                           ? g_CollisionScene->m_Scene->m_Tree->collectFaces(around + math::Vec3(0.0f, WALLS_HEIGHT * 0.5f, 0.0f), half, 0, WALLS_MAX)
                           : nullptr;
    if (found == nullptr) {
        return;
    }
    // Two faces share most of the lines: each once.
    std::set<std::array<int, 6>> drawn;
    for (u32 i = 0; i < found->m_FaceCount; i++) {
        const CFaceHitQuery::Face& face = found->m_Faces[i];
        if (face.m_Info.m_Reversed) {
            continue;
        }
        for (int corner = 0; corner < 3; corner++) {
            const math::Vec3 from(face.m_Vertices[corner]._v), to(face.m_Vertices[(corner + 1) % 3]._v);
            std::array<int, 3> a = GetSpot(from), b = GetSpot(to);
            if (b < a) {
                std::swap(a, b);
            }
            if (drawn.insert({a[0], a[1], a[2], b[0], b[1], b[2]}).second) {
                DrawLine(canvas, from, to, WALL);
            }
        }
    }
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    Player* const mario = GetMario();
    if (mario == nullptr || !IsShown()) {
        return;
    }
    const int parts = *GetParts();
    const math::Vec3 around = mario->m_Position;
    const auto isNear = [&around](const math::Vec3& place) { return (place - around).Length() < FAR_AWAY; };
    if ((parts & PORT_DEV_VIEW_COLLISION) != 0) {
        DrawFaces(canvas, around);
    }
    if ((parts & PORT_DEV_VIEW_EXITS) != 0 && GetLinks() != nullptr) {
        for (size_t i = 0; i < GetLinks()->m_Count; i++) {
            LinkNode* const link = GetLinks()->m_Links[i];
            f32 x = 0.0f, y = 0.0f, z = 0.0f;
            // One without a place in the room has nothing to be asked for.
            if (link == nullptr || link->nameOrNull() == nullptr || link->nextMapOrNull() == nullptr ||
                (link->locateOrNull() == nullptr && link->enterLocateOrNull() == nullptr) ||
                (link->getType() == wld::fld::maplink::LINK_TYPE_DOOR &&
                 (link->locateOrNull() == nullptr ||
                  wld::chr::GetManagerHandle(link->locateOrNull(), wld::chr::ChrHandle()).get() == nullptr)) ||
                !GetLinks()->getPos(static_cast<s32>(i), x, y, z, false)) {
                continue;
            }
            const math::Vec3 place(x, y, z);
            if (IsPlace(place) && isNear(place)) {
                DrawCylinder(canvas, place, 4.4f, 4.4f, 3.8f, EXIT);
            }
        }
    }
    if ((parts & PORT_DEV_VIEW_TRIGGERS) != 0) {
        for (const Obj* trigger : GetTriggers()) {
            math::Vec3 place;
            if (GetPlace(*trigger, &place) && isNear(place)) {
                // The game knows a point of it, not its size.
                DrawLine(canvas, place, math::Vec3(place.get_x(), place.get_y() + 3.0f, place.get_z()), TRIGGER);
                DrawCylinder(canvas, place, 1.6f, 1.6f, 0.0f, TRIGGER);
            }
        }
    }
    if ((parts & PORT_DEV_VIEW_HITBOXES) != 0) {
        DrawCylinder(canvas, around, mario->m_HitWidth, mario->m_HitDepth, mario->m_HitHeight, MARIO);
        if (wld::fld::npc::g_Manager != nullptr) {
            for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
                const auto& npc = static_cast<const wld::fld::npc::Npc&>(chr);
                if (chr.isVisible() && !npc.m_Dead && isNear(chr.m_Position)) {
                    DrawCylinder(canvas, chr.m_Position, chr.m_HitWidth, chr.m_HitDepth, chr.m_HitHeight, npc.m_IsEnemy ? ENEMY : OTHER);
                }
            }
        }
    }
});

}  // namespace

extern "C" {

const char* portDevViewRefusal(int noclip) {
    if (!portLabOn("dev_tools")) {
        return NOT_SHOWN;
    }
    if (portStateSyncOn() || portStateSyncLinked()) {
        return NOT_ONLINE;
    }
    return noclip && portReplayActive() ? NOT_IN_REPLAY : nullptr;
}

int portNoclipSet(int on) {
    if (on && portDevViewRefusal(1) != nullptr) {
        return 0;
    }
    s_Flight.isOn = on != 0;
    if (on) {
        portPracticeTaint();  // (it is practice: no achievement comes from it)
    }
    s_IsRising = s_IsSinking = false;
    printf("[devview] noclip %s\n", s_Flight.isOn ? "on" : "off");
    fflush(stdout);
    return 1;
}

int portNoclipOn(void) { return s_Flight.isOn; }

int portDevViewList(char* out, int size) {
    std::string text;
    if (GetMario() != nullptr && IsShown()) {
        for (size_t i = 0; GetLinks() != nullptr && i < GetLinks()->m_Count; i++) {
            const LinkNode* const link = GetLinks()->m_Links[i];
            if (link != nullptr && link->nameOrNull() != nullptr && link->nextMapOrNull() != nullptr) {
                text += "exit " + link->m_Name + " -> " + link->m_NextMap + " " + link->m_NextName + "\n";
            }
        }
        for (const Obj* trigger : GetTriggers()) {
            text += std::string("trigger ") + trigger->m_Name + " (" + GetCondition(*trigger) + ")\n";
        }
    }
    if (out == nullptr || size <= 0) {
        return 0;
    }
    snprintf(out, static_cast<size_t>(size), "%s", text.c_str());
    return static_cast<int>(std::count(out, out + strlen(out), '\n'));
}

}  // extern "C"
