// The battle camera goes only half the way from its usual place to a close look, and never faster than its normal glide.
#include "encore/feature_events.h"
#include "paper_cut/comfort_setting.h"
#include "wld/btl/camera.h"
#include "wld/btl/camera/constants.h"

namespace {

const pce::paper_cut::Setting s_IsCalm("calm_camera");

/** The fast levels become the normal one. The level that jumps to the place at once stays: that is a cut, not a swoop. */
void SlowDown(s32* level) {
    if (*level == wld::btl::camera::CAMERA_SPEEDLV_FASTEST || *level == wld::btl::camera::CAMERA_SPEEDLV_FAST) {
        *level = wld::btl::camera::CAMERA_SPEEDLV_NORMAL;
    }
}

}  // namespace

void pce_BattleCameraAims(wld::btl::BattleCamera* camera, f32* eye, f32* at) {
    // An eye that is not in front of what it looks at sees the stage from behind: half the way there would be inside it.
    if (!s_IsCalm.IsOn() || eye[2] <= at[2]) {
        return;
    }
    for (s32 i = 0; i < 3; i++) {
        eye[i] = (eye[i] + camera->m_DefaultPos[i]) * 0.5f;
        at[i] = (at[i] + camera->m_DefaultAt[i]) * 0.5f;
    }
    SlowDown(&camera->m_MoveSpeedLv);
    SlowDown(&camera->m_ZoomSpeedLv);
}
