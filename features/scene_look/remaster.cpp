// Paper Cut's Remaster in this game's picture (port/remaster.h): Paper Cut says how much of each part there is, from its
// settings and the room's colours; here the room's lamps, its fog and the camera are read for it, and the pass over the
// finished scene draws it. All of it comes on top of what the game does itself: with every part off nothing changes.
//
// The game has soft shade in the corners and blurred backgrounds of its own in many rooms. "Ambient occlusion" adds to the
// first; the second goes before "Depth of field", which only blurs a scene that the game itself leaves sharp.
#include "scene_look/remaster.h"

#include <arm_neon.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "framework/kit.h"
#include "gfx/camera.h"
#include "gfx/exponential_fog.h"
#include "gfx/light_base.h"
#include "gfx/manager.h"
#include "gfx/post/dof.h"
#include "pce/look.h"
#include "pce/testing.h"
#include "port/remaster.h"
#include "port/settings.h"
#include "port/stereo_eyes.h"
#include "sys/time.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace {

const f32 LEAST = 0.01f;  // darker lamps count for nothing

/** The lamps' light is counted evenly; the tints are for colours as they are shown. */
f32 Shown(f32 value) { return powf(std::clamp(value, 0.0f, 1.0f), 1.0f / 2.2f); }

f32 Luma(const f32* c) { return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; }

/** A colour of the renderer's, which may be brighter than white, as it is shown; its brightest part at most 1. */
void SetShown(f32* to, const nn::util::Vector3fType& from) {
    const f32 most = std::max({from._v[0], from._v[1], from._v[2], 1.0f});
    for (int i = 0; i < 3; i++) {
        to[i] = Shown(from._v[i] / most);
    }
}

const gfx::LightData* GetSun() {
    const gfx::Renderer* renderer = gfx::g_Manager->m_Renderer;
    return (renderer->m_ManualSunEnable ? renderer->m_GlobalLight.m_Handle : renderer->m_BakeSunLight.m_Handle).m_Light;
}

bool IsLit(const gfx::LightInfo& lamp) { return lamp.m_Visible && lamp.m_Intensity * lamp.m_AnimIntensity > 0.0f; }

void ReadRoom(PortRemasterRoom* room) {
    memset(room, 0, sizeof(*room));
    f32 weights = 0.0f;
    const auto add = [&](const nn::util::Vector3fType& color) {
        f32 shown[3];
        SetShown(shown, color);
        const f32 weight = Luma(shown);
        if (weight <= LEAST) {
            return;
        }
        for (int i = 0; i < 3; i++) {
            room->key[i] += shown[i] * weight;
        }
        weights += weight;
    };
    const gfx::Renderer* renderer = gfx::g_Manager->m_Renderer;
    if (const gfx::LightData* sun = GetSun()) {
        add(sun->m_Color);
    }
    if (const gfx::LightGroup* lamps = g_Wld->m_GfxObj->getLightGroup()) {
        for (const std::shared_ptr<gfx::LightInfo>& lamp : lamps->m_Lights) {
            if (lamp != nullptr && IsLit(*lamp)) {
                add(lamp->m_Color);
            }
        }
    }
    if (weights <= 0.0f) {
        room->key[0] = room->key[1] = room->key[2] = 1.0f;
    }
    if (const gfx::LightData* ambient = renderer->m_DiffuseAmbientLight.m_Handle.m_Light) {
        SetShown(room->ambient, ambient->m_Color);
    }
    if (Luma(room->ambient) <= LEAST) {
        memcpy(room->ambient, room->key, sizeof(room->ambient));
    }
    const gfx::ExponentialFog* fog = g_Wld->m_GfxObj->m_ExponentialFog;
    if (fog != nullptr && !fog->isHidden() && (fog->m_DistFogEnable || fog->m_HeightFogEnable) && fog->m_Params.m_Intensity > 0.0f) {
        room->hasFog = 1;
        SetShown(room->fog, fog->m_Params.m_Color);
    }
}

/**
 * Mario can't be moved on the field, or isn't there: a scene, or somebody talks. No battle, and not while the room is left. A scene that
 * a room begins with runs while Mario still counts as coming in.
 */
bool IsScene() {
    using wld::fld::maplink::Manager;
    const wld::fld::Manager* field = wld::fld::g_Manager;
    if (field == nullptr || field->m_StateManager == nullptr || field->m_StateManager->m_Current == nullptr || field->isBattle() ||
        field->m_MaplinkManager->m_Step > Manager::STEP_FIELD) {
        return false;
    }
    const s32 state = field->m_StateManager->m_Current->m_Id;
    if (state != wld::fld::STATE_FIELD_MAIN && state != wld::fld::STATE_ENTER_FIELD) {
        return false;
    }
    wld::fld::player::Player* player = pce::features::GetPlayer();
    return player == nullptr || !player->isFree() || field->m_MaplinkManager->m_Step != Manager::STEP_FIELD ||
           (player->m_Flags->event & (wld::fld::player::EVENT_TALK | wld::fld::player::EVENT_PARTY_COMMAND)) != 0;
}

/** From a point to the lamp that lights it most: the sun and the lamps near it, each by its brightness there. */
void FindMainLight(const math::Vec3& at, f32* way) {
    way[0] = way[1] = way[2] = 0.0f;
    const auto add = [&](f32 x, f32 y, f32 z, f32 weight) {
        const f32 length = sqrtf(x * x + y * y + z * z);
        if (length > 1e-3f) {
            way[0] += x / length * weight;
            way[1] += y / length * weight;
            way[2] += z / length * weight;
        }
    };
    if (const gfx::LightData* sun = GetSun()) {
        f32 shown[3];
        SetShown(shown, sun->m_Color);
        add(-sun->m_Direction._v[0], -sun->m_Direction._v[1], -sun->m_Direction._v[2], Luma(shown));
    }
    if (const gfx::LightGroup* lamps = g_Wld->m_GfxObj->getLightGroup()) {
        for (const std::shared_ptr<gfx::LightInfo>& lamp : lamps->m_Lights) {
            if (lamp == nullptr || !IsLit(*lamp) || lamp->m_OuterRadius <= 0.0f) {
                continue;
            }
            const f32 x = lamp->m_Position._v[0] - at.get_x(), y = lamp->m_Position._v[1] - at.get_y(),
                      z = lamp->m_Position._v[2] - at.get_z();
            const f32 near = 1.0f - sqrtf(x * x + y * y + z * z) / lamp->m_OuterRadius;
            if (near > 0.0f) {
                f32 shown[3];
                SetShown(shown, lamp->m_Color);
                add(x, y, z, near * Luma(shown));
            }
        }
    }
    const f32 length = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (length < 1e-3f) {
        way[0] = way[2] = 0.0f;
        way[1] = 1.0f;  // from above
        return;
    }
    for (int i = 0; i < 3; i++) {
        way[i] /= length;
    }
}

int* s_Soft;

pce::features::EachFrame s_Frame([] {
    if (s_Soft == nullptr) {
        s_Soft = portSettingsDeclare("rt_lighting", 0, 0, 2);
    }
    // While photo mode or a menu stands everything still, so does the easing.
    if (!portRemasterPassOn() || g_Wld == nullptr || g_Wld->m_GfxObj == nullptr || gfx::g_Manager == nullptr ||
        sys::time::g_TimeManager->m_Timers[sys::time::TIMER_BASE].m_IsPaused) {
        return;
    }
    PortRemasterRoom room;
    ReadRoom(&room);
    room.scene = IsScene();
    portRemasterStep(&room, 2);  // the game has 30 steps a second, Paper Cut's amounts are for 60
});

}  // namespace

namespace pce {
namespace scene_look {

bool AddRemaster(const ::gfx::Camera& camera, gfx::Look* look) {
    const int soft = s_Soft != nullptr && portStereoMode() == PORT_STEREO_OFF ? *s_Soft : 0;
    const bool isOn = portRemasterPassOn();
    const float32x4x4_t& onto = camera.m_ViewProjMtx._m;
    // Without perspective there is no distance from the eye to go by.
    if ((!isOn && soft <= 0) || (onto.val[0][3] == 0.0f && onto.val[1][3] == 0.0f && onto.val[2][3] == 0.0f)) {
        return false;
    }
    gfx::Remaster& to = look->remaster;
    for (int i = 0; i < 4; i++) {
        vst1q_f32(look->onto[i], onto.val[i]);
    }
    FindMainLight(math::Vec3(camera.m_View->m_At), to.toLamp);
    to.softLight = soft;
    PortRemasterParams part;
    PortRemasterView view = {};
    view.stereo = portStereoMode() != PORT_STEREO_OFF;
    const float32x4x4_t& eyes = camera.m_ViewMtx._m;
    for (int i = 0; i < 3; i++) {
        view.light2d[0] += eyes.val[i][0] * to.toLamp[i];
        view.light2d[1] -= eyes.val[i][1] * to.toLamp[i];
    }
    const ::gfx::post::EventDof* own = ::g_Wld->m_GfxObj->m_EventDof;
    view.targetDistance = own != nullptr && !own->isHidden() ? 0.0f : look->focus;
    const bool hasPart = isOn && portRemasterFill(&view, &part);
    if (pce::testing::IsOn()) {
        const bool isBlurred = hasPart && part.dof > 0.0f, isScene = IsScene(), isOwn = own != nullptr && !own->isHidden();
        const int now = isBlurred | isScene << 1 | isOwn << 2;
        static int s_Said = -1;
        if (now != s_Said) {
            s_Said = now;
            printf("[scene look] scene %d, the game's own blur %d, blurred %d, sharp at %.1f\n", isScene, isOwn, isBlurred, static_cast<double>(look->focus));
        }
    }
    if (hasPart) {
        to.corners = part.ao;
        to.cornersReach = part.aoRadius * 0.1f;  // Paper Cut's lengths are ten times this game's
        to.rim = part.rim;
        to.rimWay[0] = part.light2d[0];
        to.rimWay[1] = -part.light2d[1];  // up is up here
        memcpy(to.rimColor, part.rimColor, sizeof(to.rimColor));
        to.blur = part.dof;
        to.sharpAt = part.focusDepth;
        to.grade = part.grade;
        to.saturation = part.saturation;
        to.contrast = part.contrast;
        memcpy(to.darkTint, part.shadowTint, sizeof(to.darkTint));
        memcpy(to.lightTint, part.lightTint, sizeof(to.lightTint));
    }
    return !to.IsEmpty();
}

}  // namespace scene_look
}  // namespace pce

/** Paper Cut's rows ask these: the pass can always be drawn, and photo mode's blur always goes by the scene's depth. */
extern "C" int portRemasterAvailable(void) { return 1; }
extern "C" int portRemasterHasDepth(void) { return 1; }
extern "C" int portRemasterRowsShown(void) { return 1; }
extern "C" int portRemasterPhotoIsAChoice(void) { return 0; }
extern "C" int portRtLightingAvailable(void) { return 1; }
