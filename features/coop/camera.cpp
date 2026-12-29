// The field camera with several players: it keeps everybody in the picture (docs/PLAYERS.md).

#include <math.h>

#include <algorithm>

#include "coop.h"
#include "encore/coop.h"
#include "split.h"
#include "gfx/cam/viewproj.h"
#include "math/vector.h"
#include "paper_cut/online_rows.h"
#include "wld/fld/player/player.h"

namespace sys {
extern u32 g_Counter;
}  // namespace sys

namespace pce {
namespace coop {
namespace {

const paper_cut::Row s_CoopCamera("coop_camera", 0);  // 0 fits everyone, 1 follows Mario

const f32 SHIFT_MAX = 15.0f;   // how far the camera may look away from Mario
const f32 ZOOM_MAX = 1.25f;    // and how much farther off it may be
const f32 FIT_SHARE = 0.7f;    // of the picture's half that the players may fill before it moves
const f32 EASE = 0.06f;        // of the way in each frame
const f32 DEGREE = 3.14159265f / 180.0f;

/** What is added to the camera's own view, eased from frame to frame. */
struct Fit {
    f32 shift = 0.0f;  // to the right, in the world's units
    f32 zoom = 1.0f;
    u32 frame = 0;
};
Fit s_Fit;

/** `at` and `eye`: the view without the fit. */
void Update(const f32* at, const f32* eye, f32 fovyDeg, f32 aspect) {
    if (s_Fit.frame == sys::g_Counter) {
        return;  // several cameras may be blended in a frame
    }
    // After a pause, such as a battle or another room, the view starts without it.
    const bool isNew = sys::g_Counter - s_Fit.frame > 2;
    s_Fit.frame = sys::g_Counter;
    const f32 tan = tanf(fovyDeg * 0.5f * DEGREE);
    const f32 kept = fovyDeg > 0.0f ? split::Follow(at, eye, tan * aspect, tan) : 1.0f;
    f32 shift = 0.0f, zoom = 1.0f;
    const f32 depth[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    const f32 flat = hypotf(depth[0], depth[2]);
    const f32 distance = sqrtf(flat * flat + depth[1] * depth[1]);
    if (s_CoopCamera == 0 && flat > 0.001f && fovyDeg > 0.0f && GetMario() != nullptr) {
        const f32 rightX = -depth[2] / flat, rightZ = depth[0] / flat;
        const f32 half = distance * tanf(fovyDeg * 0.5f * DEGREE) * aspect * FIT_SHARE;
        const math::Vec3 mario = GetMario()->m_Position;
        f32 low = (mario.get_x() - at[0]) * rightX + (mario.get_z() - at[2]) * rightZ, high = low;
        bool isAnyone = false;
        for (int player = 1; player < PLAYER_COUNT; player++) {
            f32 place[3];
            if (IsWalking(player) && GetPlace(player, place)) {
                const f32 side = (place[0] - at[0]) * rightX + (place[2] - at[2]) * rightZ;
                low = std::min(low, side);
                high = std::max(high, side);
                isAnyone = true;
            }
        }
        if (isAnyone && half > 0.0f && (low < -half || high > half)) {
            // As little as it takes: the view moves until both ends fit, or to the middle of them and back.
            const bool fits = high - low <= 2.0f * half;
            shift = !fits ? (low + high) * 0.5f : high > half ? high - half : low + half;
            shift = std::clamp(shift, -SHIFT_MAX, SHIFT_MAX);
            zoom = std::clamp((high - low) * 0.5f / half, 1.0f, ZOOM_MAX);
        }
    }
    // As the views part, player 1's goes back to Mario: the other one has the rest.
    shift *= kept;
    zoom = 1.0f + (zoom - 1.0f) * kept;
    s_Fit.shift = isNew ? 0.0f : s_Fit.shift + (shift - s_Fit.shift) * EASE;
    s_Fit.zoom = isNew ? 1.0f : s_Fit.zoom + (zoom - s_Fit.zoom) * EASE;
}

bool IsAtRest() { return fabsf(s_Fit.shift) < 0.001f && fabsf(s_Fit.zoom - 1.0f) < 0.0001f; }

/** Moves `at` by the fit's shift; `depth` is the way the camera looks. */
void Shift(f32* at, f32 depthX, f32 depthZ) {
    const f32 flat = hypotf(depthX, depthZ);
    if (flat > 0.001f) {
        at[0] += -depthZ / flat * s_Fit.shift;
        at[2] += depthX / flat * s_Fit.shift;
    }
}

}  // namespace
}  // namespace coop
}  // namespace pce

void pce_CoopFitView(gfx::cam::View* view, f32 fovyDeg, f32 aspect) {
    using namespace pce::coop;
    if (GetPlayerCount() < 2) {
        return;
    }
    f32 at[3], eye[3], way[3];
    for (int i = 0; i < 3; i++) {
        at[i] = view->m_At._v[i];
        eye[i] = view->m_Eye._v[i];
        way[i] = at[i] - eye[i];
    }
    Update(at, eye, fovyDeg, aspect);
    if (IsAtRest()) {
        return;
    }
    Shift(at, way[0], way[2]);
    for (int i = 0; i < 3; i++) {
        view->m_At._v[i] = at[i];
        view->m_Eye._v[i] = at[i] - way[i] * s_Fit.zoom;
    }
}

f32 pce_CoopFitPoint(const gfx::cam::View* view, f32* at, f32 fovyDeg, f32 aspect) {
    using namespace pce::coop;
    if (GetPlayerCount() < 2) {
        return 1.0f;
    }
    // The way it looks is the last frame's: such a room turns the camera only by a script.
    f32 way[3], eye[3];
    f32 length = 0.0f;
    for (int i = 0; i < 3; i++) {
        way[i] = view->m_At._v[i] - view->m_Eye._v[i];
        length += way[i] * way[i];
    }
    length = sqrtf(length);
    if (length < 0.001f) {
        return 1.0f;
    }
    for (int i = 0; i < 3; i++) {
        eye[i] = at[i] - way[i] / length * view->m_TargetDistance;
    }
    Update(at, eye, fovyDeg, aspect);
    Shift(at, way[0], way[2]);
    return s_Fit.zoom;
}
