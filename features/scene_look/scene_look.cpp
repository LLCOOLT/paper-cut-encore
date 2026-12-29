#include "scene_look/scene_look.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "day_night/day_night.h"
#include "encore/features.h"
#include "gfx/camera.h"
#include "gfx/command_buffer.h"
#include "gfx/frame_buffer.h"
#include "gfx/manager.h"
#include "paper_cut/world_map_things.h"
#include "paper_pose/paper_pose.h"
#include "pce/look.h"
#include "scene_look/remaster.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace scene_look {

namespace {

/** The sunglasses' height by their width. */
const f32 GLASSES_SHAPE = 32.0f / 72.0f;

void Copy(f32* to, const math::Vec3& from) {
    to[0] = from.get_x();
    to[1] = from.get_y();
    to[2] = from.get_z();
}

/** Glasses that reach a bit over the eyes at both sides. */
gfx::Glasses MakeGlasses(const pose::Eyes& eyes) {
    const f32 width = sqrtf(vaddvq_f32(vmulq_f32(eyes.right._v, eyes.right._v)));
    const f32 height = sqrtf(vaddvq_f32(vmulq_f32(eyes.up._v, eyes.up._v)));
    gfx::Glasses glasses = {};
    if (width < 1e-4f || height < 1e-4f) {
        return glasses;
    }
    // A character seen from the side may show one narrow eye only: the glasses still have a size that fits it.
    const f32 half = std::max(width * 1.25f, height * 1.25f);
    Copy(glasses.center, eyes.center);
    Copy(glasses.right, eyes.right * (half / width));
    Copy(glasses.up, eyes.up * (half * GLASSES_SHAPE / height));
    return glasses;
}

}  // namespace

void Draw(::gfx::CommandBuffer& buffer) {
    day_night::Look time = day_night::GetLook();
    // A room of the map editor's may have a light of its own, over that of the hour.
    float tint[3];
    if (paper_cut::map_things::GetTint(tint)) {
        if (time.weight <= 0.0f) {
            time = {};
            time.weight = time.nearShare = time.colors.saturation = 1.0f;
            for (int i = 0; i < 3; i++) {
                time.colors.light[i] = time.colors.shadow[i] = 1.0f;
            }
        }
        for (int i = 0; i < 3; i++) {
            time.colors.light[i] *= tint[i];
        }
    }
    const bool isCool = pce_GetOption("fun.cool_mode") != 0;
    if (::g_Wld == nullptr || ::g_Wld->m_GfxObj == nullptr) {
        return;
    }
    const ::gfx::Camera* camera = ::g_Wld->m_GfxObj->getCamera3d();
    const ::gfx::Manager* manager = ::gfx::g_Manager;
    if (camera == nullptr || manager->m_SharedFrameBuffer == nullptr || manager->m_FrameBuffer == nullptr) {
        return;
    }
    gfx::Look look = {};
    if (isCool) {
        for (const pose::Eyes& eyes : pose::GetEyes()) {
            const gfx::Glasses glasses = MakeGlasses(eyes);
            if (glasses.right[0] != 0.0f || glasses.right[1] != 0.0f || glasses.right[2] != 0.0f) {
                look.glasses.push_back(glasses);
            }
        }
    }
    math::Mtx44 inverse(camera->m_ViewProjMtx);
    inverse.Inverse();
    for (int i = 0; i < 4; i++) {
        vst1q_f32(look.inverse[i], inverse._m.val[i]);
    }
    const math::Vec3 eye(camera->m_View->m_Eye), at(camera->m_View->m_At);
    Copy(look.eye, eye);
    // The camera looks along its own negative z axis.
    const float32x4x4_t& view = camera->m_ViewMtx._m;
    math::Vec3 forward(-view.val[0][2], -view.val[1][2], -view.val[2][2]);
    Copy(look.forward, forward);
    const float32x4_t away = vmulq_f32(vsubq_f32(at._v, eye._v), forward._v);
    look.focus = std::max(away[0] + away[1] + away[2], 5.0f);  // Paper Cut's 50, in this game's units
    if (!AddRemaster(*camera, &look) && look.glasses.empty() && time.weight <= 0.0f) {
        return;
    }
    look.width = manager->m_Width;
    look.height = manager->m_Height;

    const day_night::Colors& colors = time.colors;
    look.weight = time.weight;
    memcpy(look.light, colors.light, sizeof(look.light));
    memcpy(look.shadow, colors.shadow, sizeof(look.shadow));
    memcpy(look.lift, colors.lift, sizeof(look.lift));
    look.saturation = colors.saturation;
    memcpy(look.glow, colors.glow, sizeof(look.glow));
    look.glowAmount = colors.glowAmount;
    memcpy(look.sky, colors.sky, sizeof(look.sky));
    look.skyAmount = colors.skyAmount;
    look.haze = colors.haze;
    look.keep = colors.keep;
    look.stars = colors.stars;
    look.nearShare = time.nearShare;
    look.isForest = time.isForest;
    gfx::DrawLook(&buffer.current(), manager->m_SharedFrameBuffer->m_ColorTargets[0], manager->m_FrameBuffer->getDepthTarget(), look);
}

}  // namespace scene_look
}  // namespace pce
