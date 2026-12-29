// The walk is the stick, steered by the camera towards the one who was clicked, wherever they go. It ends when Mario stands so that
// the game offers him the A Button for them, when the player takes a stick or a button, when Mario isn't free any more, when he is
// stuck after a few steps aside, and after some seconds at the latest.
#include "field_click.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <string>

#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "collision/hit/hit_place.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "pce/input.h"
#include "port/replay.h"
#include "pouch/pouch.h"
#include "ui/hud/balloon.h"
#include "ui/manager.h"
#include "wld/chr/chr.h"
#include "wld/chr/handle.h"
#include "wld/fld/cases/check_door.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/cases/script_checks.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/npc/state.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace {

using namespace pce;
namespace cases = wld::fld::cases;
namespace npc = wld::fld::npc;

const int MOST_FRAMES = 210;     // seven seconds: across any room that shows
const int LOOK_FRAMES = 10;      // so often it is seen whether he gets on
const int DETOUR_FRAMES = 15, DETOURS = 4;
const int OFFER_FRAMES = 8;      // he stands there, and the game has yet to show its balloon
const float STUCK = 0.4f;        // the way in that time that is none
const float NEAR = 6.0f;         // from here on he goes slower, and stuck here he is close enough
const float FAST = 0.79f, SLOW = 0.36f;
const float LEAST_HALF = 44.0f;  // of the hud's layer: what a click hits at least, to each side
const float MOST_WIDTH = 720.0f, MOST_HEIGHT = 900.0f;  // more than that is a whole wall, and nothing one points at

struct Walk {
    bool isOn = false;
    wld::chr::ChrHandle target;
    std::string map;
    int frames = 0, stuck = 0, detour = 0, detours = 0, there = 0;
    float sideX = 0.0f, sideZ = 0.0f, lastX = 0.0f, lastZ = 0.0f;
    bool isPressing = false;
    bool isPerson = false, isAtFront = false;
};
Walk& s_Walk = *new Walk;

/** Whether `person` has something to say by themselves, as the game asks before it offers Mario the talk. */
bool CanTalk(npc::Npc* person) {
    if (person->m_IsEnemy || !person->isVisible() || person->m_Access == nullptr ||
        person->m_ActionWork.m_Actions[npc::ACTION_TYPE_TALK].m_FuncName.empty() ||
        (person->m_Access->disabledTypes & 1 << wld::fld::ACCESS_TYPE_TALK) != 0 || person->m_StateMachine->m_Current == nullptr) {
        return false;
    }
    const s32 state = person->m_StateMachine->m_Current->m_Id;
    return state == npc::NPC_STATE_NORMAL || state == npc::NPC_STATE_TALKABLE;
}

/** How far a place of the picture is from the middle of the character that it is on, or -1. */
float GetAway(const wld::chr::Chr* chr, float x, float y) {
    const float atX = chr->m_Position.get_x(), atY = chr->m_Position.get_y(), atZ = chr->m_Position.get_z();
    hud::Point feet, head, side;
    if (!hud::Project(math::Vec3(atX, atY, atZ), &feet) || !hud::Project(math::Vec3(atX, atY + std::max(chr->m_HitHeight, 2.0f), atZ), &head) ||
        !hud::Project(math::Vec3(atX + chr->m_HitWidth * 0.5f, atY, atZ), &side)) {
        return -1.0f;
    }
    const float height = fabsf(feet.y - head.y), half = std::max({fabsf(side.x - feet.x), height * 0.5f, LEAST_HALF});
    if (half * 2.0f > MOST_WIDTH || height > MOST_HEIGHT || fabsf(x - feet.x) > half || y > feet.y + 20.0f || y < head.y - 20.0f) {
        return -1.0f;
    }
    return fabsf(x - feet.x) + fabsf(y - (feet.y + head.y) * 0.5f);
}

/** Whether a wall stands between two places. One that shows its back is no wall from there: the camera looks into a room through it. */
bool HasWallBetween(const math::Vec3& from, const math::Vec3& to) {
    const math::Vec3 way = to - from;
    const float length = way.Length();
    math::Vec3 start = from;
    for (int i = 0; i < 6 && g_CollisionScene != nullptr && length > 1.0f; i++) {
        CollisionResult hit;
        if (!g_CollisionScene->checkSegment(&hit, CollisionSegment(start, to), nullptr, 0) || (hit.m_Hit.m_Pos - from).Length() >= length - 1.0f) {
            return false;
        }
        const math::Vec3& normal = hit.m_Hit.m_Normal;
        if (normal.get_x() * way.get_x() + normal.get_y() * way.get_y() + normal.get_z() * way.get_z() < 0.0f) {
            return true;
        }
        start = hit.m_Hit.m_Pos + way * (0.05f / length);
    }
    return false;
}

/** Whether a wall is between Mario and them, as for those inside of a house whose front is closed: the game has them there all the same. */
bool IsBehindWall(const wld::chr::Chr* target) {
    const wld::fld::player::Player* const mario = wld::fld::player::GetMario();
    const math::Vec3 up(0.0f, 2.5f, 0.0f);
    return mario != nullptr && HasWallBetween(mario->m_Position + up, target->m_Position + up);
}

/** Calls `use` with everybody and everything that the A Button is for now. */
template <class Use>
void ForEachTarget(Use use) {
    if (npc::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : npc::g_Manager->m_ChrList) {
            if (CanTalk(static_cast<npc::Npc*>(&chr))) {
                use(&chr);
            }
        }
    }
    // The doors of the houses, the signs, the switches: things that answer the A Button by themselves.
    if (wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_MobjManager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::g_Manager->m_MobjManager->m_ChrList) {
            if (chr.isVisible() && chr.m_Access != nullptr && (chr.m_ReactionFlags & collision::hit::HIT_PLACE_FLAG_BUTTON) != 0) {
                use(&chr);
            }
        }
    }
    if (cases::g_Manager == nullptr) {
        return;
    }
    for (cases::Obj* obj : cases::g_Manager->m_Active) {
        if (obj == nullptr || (obj->m_Flags & cases::Obj::FLAG_ENABLED) == 0 ||
            (obj->m_Check != cases::Check_Access::instance() && dynamic_cast<cases::Check_Door*>(obj->m_Check) == nullptr)) {
            continue;
        }
        wld::chr::ChrHandle handle = wld::chr::GetFieldHandle(obj->m_Locate, wld::chr::ChrHandle());
        if (wld::chr::Chr* chr = handle.get()) {
            if (chr->isVisible() && chr->m_Access != nullptr) {
                use(chr);
            }
        }
    }
}

bool IsStillThere(const wld::chr::Chr* target) {
    bool isThere = false;
    ForEachTarget([&](const wld::chr::Chr* chr) { isThere = isThere || chr == target; });
    return isThere;
}

/** Whether the game offers Mario the A Button, by the balloon over him. */
bool IsOffered() {
    const ui::hud::Balloon* const balloon = ui::g_Manager != nullptr ? ui::g_Manager->m_Balloon : nullptr;
    return balloon != nullptr && balloon->m_State == ui::hud::BALLOON_STATE_OPEN && balloon->m_Button == "Balloon_A";
}

/** Whether Mario stands where he can get at it and looks that way: the game's own question. */
bool IsInReach(wld::fld::player::Player* mario, wld::chr::Chr* target) {
    wld::fld::player::PlayerParam* const param = wld::fld::player::g_Manager->m_Param.get();
    return param != nullptr && target->m_HitShape != nullptr && mario->m_HitShape != nullptr && target->m_HitShape->FindShape("access") != nullptr &&
           mario->m_HitShape->FindShape(".") != nullptr && param->isAccessHit(mario, target);
}

/**
 * Where Mario has to stand for a thing. A door, a sign or a block is used from its front, which its own box has at +Z (the game's
 * IsInAccessShape); its place alone may be inside of a wall. True: he has to go there first.
 */
bool GetFront(const wld::fld::player::Player* mario, wld::chr::Chr* target, math::Vec3* place) {
    collision::hit::ShapeObj* const shape = target->m_HitShape != nullptr ? target->m_HitShape->FindShape(".") : nullptr;
    if (shape == nullptr || !shape->m_Active || shape->m_ShapeKind != collision::hit::SHAPE_KIND_YAOBB || target->m_AccessDirType == wld::fld::ACCESS_DIR_TYPE_AROUND) {
        return false;
    }
    shape->MarkChanged();
    const collision::shape::YAOBB& box = shape->GetShape<collision::shape::YAOBB>();
    const math::Mtx43 matrix = target->m_HitShape->m_Matrix * box.matrix;
    const float out = box.extent.get_z() + 1.2f, down = -box.extent.get_y();
    const math::Vec3 front = matrix.Transform(math::Vec3(0.0f, down, out)), back = matrix.Transform(math::Vec3(0.0f, down, -out));
    const auto far = [mario](const math::Vec3& at) {
        return hypotf(at.get_x() - mario->m_Position.get_x(), at.get_z() - mario->m_Position.get_z());
    };
    const bool isBack = target->m_AccessDirType == wld::fld::ACCESS_DIR_TYPE_BACK ||
                        (target->m_AccessDirType == wld::fld::ACCESS_DIR_TYPE_FRONT_BACK && far(back) < far(front));
    *place = isBack ? back : front;
    return true;
}

void End(const char* why) {
    fprintf(stderr, "[field click] over: %s, after %d frames\n", why, s_Walk.frames);
    s_Walk = Walk();
}

/** The stick for a way over the ground; the camera looks up the stick. */
void Steer(input::PlayerState& pad, float x, float z, float tilt) {
    const ::gfx::Camera* const camera = ::g_Wld != nullptr && ::g_Wld->m_GfxObj != nullptr ? ::g_Wld->m_GfxObj->getCamera3d() : nullptr;
    float upX = 0.0f, upZ = -1.0f;
    if (camera != nullptr) {
        const float awayX = camera->m_View->m_At._v[0] - camera->m_View->m_Eye._v[0], awayZ = camera->m_View->m_At._v[2] - camera->m_View->m_Eye._v[2];
        const float away = hypotf(awayX, awayZ);
        upX = away > 0.001f ? awayX / away : upX;
        upZ = away > 0.001f ? awayZ / away : upZ;
    }
    const float way = std::max(hypotf(x, z), 0.001f);
    pad.leftX = static_cast<int32_t>((-x * upZ + z * upX) / way * tilt * input::STICK_MAX);
    pad.leftY = static_cast<int32_t>((x * upX + z * upZ) / way * tilt * input::STICK_MAX);
}

/** A step aside, mostly, away from whoever stands in the way; with nobody there each side in turn. */
bool StepAside(const wld::chr::Chr* mario, const wld::chr::Chr* target, float x, float z) {
    if (s_Walk.detours >= DETOURS) {
        return false;
    }
    const float way = std::max(hypotf(x, z), 0.001f), leftX = -z / way, leftZ = x / way;
    float side = s_Walk.detours % 2 != 0 ? -1.0f : 1.0f, nearest = 7.0f;
    bool isSomebody = false;
    for (wld::chr::Chr& chr : npc::g_Manager->m_ChrList) {
        const float toX = chr.m_Position.get_x() - mario->m_Position.get_x(), toZ = chr.m_Position.get_z() - mario->m_Position.get_z();
        const float distance = hypotf(toX, toZ);
        if (&chr != target && chr.isVisible() && toX * x + toZ * z > 0.0f && distance < nearest) {
            nearest = distance;
            isSomebody = true;
            side = toX * leftX + toZ * leftZ > 0.0f ? -1.0f : 1.0f;
        }
    }
    if (s_Walk.detours > 0 && isSomebody) {
        side = s_Walk.sideX * leftX + s_Walk.sideZ * leftZ >= 0.0f ? 1.0f : -1.0f;  // (the same side again: further round)
    }
    s_Walk.sideX = leftX * side + 0.25f * x / way;
    s_Walk.sideZ = leftZ * side + 0.25f * z / way;
    s_Walk.detour = DETOUR_FRAMES;
    s_Walk.detours++;
    s_Walk.stuck = 0;
    return true;
}

void Go(input::PlayerState& pad) {
    if (s_Walk.isPressing) {
        pad.buttons |= input::Button_A;
        End("there");
        return;
    }
    wld::chr::Chr* const target = s_Walk.target.get();
    wld::fld::player::Player* const mario = hud::IsFieldFree() ? wld::fld::player::GetMario() : nullptr;
    const int32_t touched = input::STICK_MAX / 6;
    if (mario == nullptr || pouch::g_PouchData->mapName.c_str() != s_Walk.map) {
        return End("Mario is not free");
    }
    if (pad.buttons != 0 || abs(pad.leftX) > touched || abs(pad.leftY) > touched) {
        return End("the player goes himself");
    }
    if (target == nullptr || !IsStillThere(target)) {
        return End("gone");
    }
    if (++s_Walk.frames > MOST_FRAMES) {
        return End("too long");
    }
    float x = target->m_Position.get_x() - mario->m_Position.get_x(), z = target->m_Position.get_z() - mario->m_Position.get_z();
    math::Vec3 front;
    if (!s_Walk.isPerson && !s_Walk.isAtFront && GetFront(mario, target, &front)) {
        const float toX = front.get_x() - mario->m_Position.get_x(), toZ = front.get_z() - mario->m_Position.get_z();
        s_Walk.isAtFront = hypotf(toX, toZ) < 0.8f;  // (then on towards the thing itself: he has to look at it)
        x = s_Walk.isAtFront ? x : toX;
        z = s_Walk.isAtFront ? z : toZ;
    }
    const float way = hypotf(x, z);
    if (IsInReach(mario, target)) {
        if (IsOffered()) {
            s_Walk.isPressing = true;  // (with the stick at rest)
            return;
        }
        if (++s_Walk.there <= OFFER_FRAMES) {
            return;
        }
    }
    if (s_Walk.frames % LOOK_FRAMES == 0) {
        const float gone = hypotf(mario->m_Position.get_x() - s_Walk.lastX, mario->m_Position.get_z() - s_Walk.lastZ);
        s_Walk.stuck = gone < STUCK ? s_Walk.stuck + 1 : 0;
        s_Walk.lastX = mario->m_Position.get_x();
        s_Walk.lastZ = mario->m_Position.get_z();
        if (s_Walk.stuck >= 2) {
            if (way < NEAR && IsOffered()) {  // (across a counter)
                s_Walk.isPressing = true;
                return;
            }
            if (!StepAside(mario, target, x, z)) {
                return End("stuck");
            }
        }
    }
    if (s_Walk.detour > 0) {
        s_Walk.detour--;
        Steer(pad, s_Walk.sideX, s_Walk.sideZ, FAST);
    } else {
        Steer(pad, x, z, way < NEAR ? SLOW : FAST);
    }
}

keys::Filter s_Keys([] { return s_Walk.isOn; }, Go);

}  // namespace

bool pce::field_click::Start(float x, float y) {
    if (!hud::IsFieldFree() || portReplayActive() != 0) {
        return false;
    }
    wld::chr::Chr* best = nullptr;
    float least = 1.0e9f;
    bool isApart = true;  // (somebody behind a wall is meant only when nobody and nothing else is there: the door before him is)
    ForEachTarget([&](wld::chr::Chr* chr) {
        const float away = GetAway(chr, x, y);
        if (away < 0.0f) {
            return;
        }
        bool isPerson = false;
        for (const wld::chr::Chr& person : npc::g_Manager->m_ChrList) {
            isPerson = isPerson || &person == chr;
        }
        const bool isBehind = isPerson && IsBehindWall(chr);
        if (isBehind != isApart ? isApart : away < least) {
            least = away;
            isApart = isBehind;
            best = chr;
        }
    });
    if (best == nullptr) {
        return false;
    }
    s_Walk = Walk();
    s_Walk.isOn = true;
    s_Walk.target = wld::chr::ChrHandle(best);
    s_Walk.map = pouch::g_PouchData->mapName.c_str();
    for (const wld::chr::Chr& chr : npc::g_Manager->m_ChrList) {
        s_Walk.isPerson = s_Walk.isPerson || &chr == best;
    }
    math::Vec3 front = best->m_Position;
    const bool hasFront = !s_Walk.isPerson && GetFront(wld::fld::player::GetMario(), best, &front);
    fprintf(stderr, "[field click] a walk begins to %s at %.1f, %.1f%s %.1f, %.1f\n", best->m_Name, best->m_Position.get_x(), best->m_Position.get_z(),
            hasFront ? ", from its front at" : ":", front.get_x(), front.get_z());
    return true;
}
