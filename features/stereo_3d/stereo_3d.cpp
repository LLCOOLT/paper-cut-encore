// The picture drawn twice: for two eyes, for the two views of players who are far apart (features/coop/split.h), or once with and once
// without the Start menu, when that is on a second screen (features/paper_cut/companion.h).
//
// Stereoscopic 3D, Paper Cut's rows of that name: draws each picture twice, once for each eye, and has the two put together before the window shows them.
//
// How far the eyes are apart and what lies at the screen's distance is Paper Cut's (port/stereo_eyes.h).
// The cameras of the world are moved to the side for an eye, and their view is skewed so that what lies at the screen's distance
// stays where it was. Those of the windows, of shadows and of pictures within the picture stay as they are.
//
// Effects over
// several pictures get the matrix of the eye that was drawn before, whose picture is the one they have kept.
#include <math.h>

#include <map>

#include "coop/split.h"
#include "encore/picture_events.h"
#include "framework/kit.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "gfx/manager.h"
#include "math/matrix.h"
#include "mirror/mirror.h"
#include "paper_cut/companion.h"
#include "pce/finish.h"
#include "port/stereo_eyes.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

using gfx::Camera;

namespace {

const f32 GAME_ASPECT = 16.0f / 9.0f;

// Paper Cut's modes and those of the host stand in the same order.
static_assert(static_cast<int>(PORT_STEREO_SBS) == pce::gfx::STEREO_SIDES && static_cast<int>(PORT_STEREO_TB_HALF) == pce::gfx::STEREO_STACKED_HALF &&
              static_cast<int>(PORT_STEREO_GREEN_MAGENTA) == pce::gfx::STEREO_GREEN_MAGENTA);

s32 s_Eye;      // the one being drawn
s32 s_Mode;     // for this picture
pce::split::Kind s_Split = pce::split::KIND_NONE;  // for this picture, without two eyes
bool s_IsMenuAway;                                 // for this picture: the first one has the menu, the second hasn't
math::Mtx43 s_FieldView;                           // the field's own camera while it is split
f32 s_Screen, s_Half;  // the screen's distance and half of what is between the eyes, in the world's units
struct Matrices {
    math::Mtx43 view;
    math::Mtx44 projection, viewProjection;
    gfx::cam::RenderView seen;
};
std::map<Camera*, Matrices> s_Kept;         // of the cameras that were moved, as the game left them
std::map<Camera*, math::Mtx44> s_LastDrawn;

bool IsOfWorld(const Camera* camera) {
    return camera != nullptr && camera->m_Projection != nullptr && camera->m_View != nullptr && camera->m_Projection->m_IsPerspective &&
           fabsf(camera->m_Projection->m_Aspect - GAME_ASPECT) < 0.001f;
}

/** The constants that the shaders see the camera by (Camera::calc). */
void WriteUniform(Camera* camera) {
    const math::Mtx43 view = camera->m_ViewMtx;
    const math::Mtx44 projection = camera->m_ProjMtx, viewProjection = camera->m_ViewProjMtx;
    math::Mtx44 invProjection(projection), invViewProjection(viewProjection);
    invProjection.Inverse();
    invViewProjection.Inverse();
    math::Mtx43 invView(view);
    invView.Inverse();
    auto* uniform = static_cast<Camera::Uniform*>(camera->m_Uniform.m_Buffers[camera->m_Uniform.m_Current].m_Buffer.Map());
    const auto* before = static_cast<const Camera::Uniform*>(camera->m_Uniform.m_Buffers[camera->m_Uniform.m_Current ^ 1].m_Buffer.Map());
    if (s_Eye == 1) {
        *uniform = *before;  // the other buffer, for what is not of the matrices
    }
    nn::util::MatrixStore(&uniform->m_View, view);
    nn::util::MatrixStore(&uniform->m_InvView, invView);
    nn::util::MatrixStore(&uniform->m_ShakeView, view);
    nn::util::MatrixStore(&uniform->m_Proj, projection);
    nn::util::MatrixStore(&uniform->m_InvProj, invProjection);
    nn::util::MatrixStore(&uniform->m_ViewProj, viewProjection);
    nn::util::MatrixStore(&uniform->m_InvViewProj, invViewProjection);
    const auto last = s_LastDrawn.find(camera);
    nn::util::MatrixStore(&uniform->m_PrevViewProj, last != s_LastDrawn.end() ? last->second : viewProjection);
    const math::Vec3 eye = invView.get_axis_w();
    nn::util::VectorStore(&uniform->m_Eye, eye);
    camera->m_Uniform.unmap();
    s_LastDrawn[camera] = viewProjection;
}

/** Mario's distance from the eye when he is about as far away as what the camera looks at; else that distance. */
f32 GetMariosDistance(const Camera& camera, f32 distance) {
    const wld::fld::player::Player* mario = wld::fld::g_Manager != nullptr && !wld::fld::g_Manager->isBattle() ? pce::features::GetPlayer() : nullptr;
    if (mario == nullptr) {
        return distance;
    }
    const float32x4x4_t& view = camera.m_ViewMtx._m;
    const math::Vec3 at = mario->m_Position;
    const f32 away = -(at.get_x() * view.val[0][2] + at.get_y() * view.val[1][2] + at.get_z() * view.val[2][2] + view.val[3][2]);
    return away > distance * 0.5f && away < distance * 1.5f ? away : distance;
}

/**
 * Both eyes' distances: one measure for all the cameras that are moved. The world's own camera looks at a point some way behind
 * Mario, and he is what Paper Cut puts at the screen's depth.
 */
void Measure() {
    const Camera* camera = g_Wld != nullptr && g_Wld->m_GfxObj != nullptr ? g_Wld->m_GfxObj->getCamera3d() : nullptr;
    f32 distance = 0.0f;
    if (IsOfWorld(camera)) {
        const gfx::cam::View* view = camera->m_View;
        distance = hypotf(hypotf(view->m_At.GetX() - view->m_Eye.GetX(), view->m_At.GetY() - view->m_Eye.GetY()),
                          view->m_At.GetZ() - view->m_Eye.GetZ());
        distance = GetMariosDistance(*camera, distance);
    }
    portStereoMeasure(distance, &s_Screen, &s_Half);
}

/** The view that is drawn now: 0 Mario's, 1 the other players'. */
int GetView() { return s_Split == pce::split::KIND_WINDOW ? 1 - s_Eye : s_Eye; }

/**
 * What `camera` draws of the room in this view. The game's own volume was widened to both views (pce_WidenView), for what is chosen
 * once a frame; what each pass leaves out needs only this view's part of the picture.
 */
void NarrowVolume(Camera* camera) {
    const float32x4x4_t& onto = camera->m_ProjMtx._m;
    f32 left = -1.0f, right = 1.0f;
    if (s_Split == pce::split::KIND_HALVES && pce::split::IsSideBySide() && pce::split::GetAmount() >= 1.0f && !pce::mirror::IsMirrored()) {
        const f32 MARGIN = 0.125f;  // (as pce_NarrowToHalf)
        (s_Eye == 0 ? right : left) = s_Eye == 0 ? MARGIN : -MARGIN;
    }
    const f32 near = camera->m_Projection->m_Near, across = near / onto.val[0][0], up = near / onto.val[1][1];
    math::Mtx43 toWorld(camera->m_ViewMtx);
    toWorld.Inverse();
    camera->m_RenderView.SetFrustum((1.0f + onto.val[2][1]) * up, (-1.0f + onto.val[2][1]) * up, (left + onto.val[2][0]) * across,
                                    (right + onto.val[2][0]) * across, near, camera->m_Projection->m_Far, toWorld);
}

void MoveForPlayers(Camera* camera) {
    const Matrices& game = s_Kept.emplace(camera, Matrices{camera->m_ViewMtx, camera->m_ProjMtx, camera->m_ViewProjMtx, camera->m_RenderView}).first->second;
    math::Mtx43 view = game.view;
    math::Mtx44 projection = game.projection;
    pce::split::MoveCamera(*camera, s_FieldView, GetView(), &view, &projection);
    camera->m_ViewMtx = view;
    camera->m_ProjMtx = projection;
    camera->m_ViewProjMtx = math::Mtx44(nn::util::neon::MatrixMultiply4x3(view._m, projection._m));
    NarrowVolume(camera);
}

/** Player 2's window has the world alone: the display and the windows are player 1's. So has the first screen while the menu is on the second. */
void ShowFlatLayers(bool isShown) {
    static bool s_WereHidden[2][2];
    int i = 0;
    for (wld::GfxObj::Scene& scene : g_Wld->m_GfxObj->m_Scenes) {
        int k = 0;
        for (gfx::SceneObj* layer : {scene.m_SceneObj2d, scene.m_Scene2dAfter}) {
            if (layer != nullptr) {
                bool& wasHidden = s_WereHidden[i][k];
                if (!isShown) {
                    wasHidden = !layer->m_IsShown;
                    layer->m_IsShown = false;
                } else {
                    layer->m_IsShown = !wasHidden;
                }
            }
            k++;
        }
        i++;
    }
}

void MoveCamera(Camera* camera) {
    // (the mirror turns the finished picture round, and the eyes with it)
    const f32 aside = (s_Eye == 0) != pce::mirror::IsMirrored() ? -s_Half : s_Half;
    const Matrices& game = s_Kept.emplace(camera, Matrices{camera->m_ViewMtx, camera->m_ProjMtx, camera->m_ViewProjMtx, camera->m_RenderView}).first->second;
    // The eye that far to the right; the view looks along -z, so the skew has to go by -z too.
    math::Vec3 place = game.view.get_axis_w();
    place.set_x(place.get_x() - aside);
    camera->m_ViewMtx = game.view;
    camera->m_ViewMtx.set_axis_w(place);
    math::Vec4 skew = game.projection.get_axis_z();
    skew.set_x(skew.get_x() - game.projection.get_axis_x().get_x() * aside / s_Screen);
    camera->m_ProjMtx = game.projection;
    camera->m_ProjMtx.set_axis_z(skew);
    camera->m_ViewProjMtx = math::Mtx44(nn::util::neon::MatrixMultiply4x3(camera->m_ViewMtx._m, camera->m_ProjMtx._m));
}

}  // namespace

bool pce_IsSecondEye() { return s_Eye == 1; }

bool pce_IsViewSkewed() { return s_Split == pce::split::KIND_HALVES; }

void pce_BeginEye() {
    if (s_Eye == 0) {
        s_Mode = portStereoMode();
        s_IsMenuAway = s_Mode == PORT_STEREO_OFF && pce::companion::IsMenuAway();
        s_Split = s_Mode == PORT_STEREO_OFF && !s_IsMenuAway ? pce::split::GetKind() : pce::split::KIND_NONE;
        if (s_Split != pce::split::KIND_NONE) {
            s_FieldView = g_Wld->m_GfxObj->getCamera3d()->m_ViewMtx;
        } else if (s_Mode == PORT_STEREO_OFF && !s_IsMenuAway) {
            s_LastDrawn.clear();
            pce::gfx::SetEye(pce::gfx::STEREO_OFF, 0);
            return;
        } else if (!s_IsMenuAway) {
            Measure();
        }
    }
    if (s_IsMenuAway) {
        s_LastDrawn.clear();
        pce::gfx::SetEye(pce::gfx::SECOND_SCREEN, s_Eye);
        if (s_Eye == 1) {
            ShowFlatLayers(false);
        }
        return;
    }
    pce::gfx::SetEye(s_Split == pce::split::KIND_NONE     ? static_cast<pce::gfx::Stereo>(s_Mode)
                     : s_Split == pce::split::KIND_WINDOW ? pce::gfx::SECOND_WINDOW
                     : pce::split::IsSideBySide()         ? pce::gfx::SPLIT_SIDES
                                                          : pce::gfx::SPLIT_STACKED,
                     s_Eye);
    if (s_Split == pce::split::KIND_WINDOW && s_Eye == 0) {
        ShowFlatLayers(false);
    }
    for (Camera* camera : gfx::g_Manager->m_Cameras) {
        if (!IsOfWorld(camera)) {
            continue;
        }
        if (s_Split != pce::split::KIND_NONE) {
            MoveForPlayers(camera);
        } else {
            MoveCamera(camera);
        }
        if (s_Eye == 1) {
            camera->m_Uniform.m_Current ^= 1;  // the graphics card may still read the first eye's
        }
        WriteUniform(camera);
    }
}

bool pce_EndEye() {
    if (s_Mode == PORT_STEREO_OFF && s_Split == pce::split::KIND_NONE && !s_IsMenuAway) {
        return false;
    }
    if (s_IsMenuAway ? s_Eye == 1 : s_Split == pce::split::KIND_WINDOW && s_Eye == 0) {
        ShowFlatLayers(true);
    }
    for (auto& [camera, game] : s_Kept) {
        camera->m_ViewMtx = game.view;
        camera->m_ProjMtx = game.projection;
        camera->m_ViewProjMtx = game.viewProjection;
        camera->m_RenderView = game.seen;
    }
    s_Kept.clear();
    s_Eye ^= 1;
    return s_Eye == 1;
}
