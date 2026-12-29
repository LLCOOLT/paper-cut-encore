// The map editor's camera (extern/paper_cut/include/port/view.h): where it stands, and the way between a point of the map
// and one of the picture. Its places are Paper Cut's, as those of the map edits; here they are kept as the room has them.
#include "making_view.h"

#include <math.h>

#include "encore/adventure.h"
#include "encore/picture_events.h"
#include "gfx/camera.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "port/view.h"
#include "port/view_lens.h"
#include "tool_kit/tools.h"
#include "travel/travel.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace {

struct Editor {
    bool isActive = false;
    float eye[3] = {}, at[3] = {};
} s_Editor;

void PutPlace(const math::Vec3& place, float* out) {
    out[0] = place.get_x();
    out[1] = place.get_y();
    out[2] = place.get_z();
}
/** A place of Paper Cut's as this game's room has it, and the other way round. */
void PutRoom(const float* at, float* out) { PutPlace(pce::modes::ToRoom(pce::travel::GetRoom(), at[0], at[1], at[2]), out); }
void PutPaperCut(const math::Vec3& at, float* out) { PutPlace(pce::modes::FromRoom(pce::travel::GetRoom(), at), out); }

const float ASPECT = 16.0f / 9.0f;  // of the layer Paper Cut's pages are drawn on, and so of the picture under it

/** The field's camera while a map is played on, else null. */
::gfx::Camera* GetCamera() {
    if (!pce::tools::IsInGame() || pce::tools::IsInBattle() || pce::tools::IsLoadingMap() || g_Wld == nullptr ||
        g_Wld->m_GfxObj == nullptr) {
        return nullptr;
    }
    return g_Wld->m_GfxObj->getCamera3d();
}

/** The camera's sides, as rows: to the right, up, and back to the eye. */
struct Sides {
    float axes[3][3];
};

struct Lens {
    Sides sides;
    float t, aspect;
    int isMirrored;
};

float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

bool Normalize(float* v) {
    const float length = sqrtf(Dot(v, v));
    if (length < 1e-6f) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        v[i] /= length;
    }
    return true;
}

bool GetSides(Sides* sides) {
    float* const right = sides->axes[0];
    float* const up = sides->axes[1];
    float* const back = sides->axes[2];
    for (int i = 0; i < 3; i++) {
        back[i] = s_Editor.eye[i] - s_Editor.at[i];
    }
    if (!Normalize(back)) {
        return false;
    }
    // (0, 1, 0) x back
    right[0] = back[2];
    right[1] = 0.0f;
    right[2] = -back[0];
    if (!Normalize(right)) {
        return false;
    }
    up[0] = back[1] * right[2] - back[2] * right[1];
    up[1] = back[2] * right[0] - back[0] * right[2];
    up[2] = back[0] * right[1] - back[1] * right[0];
    return true;
}

bool GetLens(Lens* lens) {
    ::gfx::Camera* const camera = GetCamera();
    if (camera == nullptr || !camera->m_Projection->m_IsPerspective || !GetSides(&lens->sides)) {
        return false;
    }
    // From the matrix the game draws with, so that a zoom counts; in units of the 16:9 picture, whatever the window's shape.
    math::Vec3 scale(camera->m_ProjMtx.get_axis_x().get_x(), camera->m_ProjMtx.get_axis_y().get_y(), 0.0f);
    pce_ToScreenUnits(camera->m_Projection, &scale);
    if (!(scale.get_x() > 0.0f && scale.get_y() > 0.0f)) {
        return false;
    }
    lens->t = 1.0f / scale.get_y();
    lens->aspect = scale.get_y() / scale.get_x();
    math::Vec3 probe(1.0f, 0.0f, 0.0f);
    pce_MirrorScreenPos(&probe);
    lens->isMirrored = probe.get_x() < 0.0f;
    return true;
}

}  // namespace

namespace pce {
namespace paper_cut {

bool HasEditorCamera() { return s_Editor.isActive && GetCamera() != nullptr; }

void PlaceEditorCamera(::gfx::Camera* camera) {
    Sides sides;
    if (!GetSides(&sides)) {
        return;  // it stands in its own target, or looks straight up or down: the game's own view stays
    }
    ::gfx::cam::View& view = *camera->m_View;
    const auto set = [](nn::util::Vector3f* to, const float* from) {
        to->SetX(from[0]);
        to->SetY(from[1]);
        to->SetZ(from[2]);
    };
    set(&view.m_Eye, s_Editor.eye);
    set(&view.m_At, s_Editor.at);
    set(&view.m_Up, sides.axes[1]);
    view.calcLookAt();
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

void portViewEditorSet(int active, const float eye[3], const float at[3]) {
    s_Editor.isActive = active != 0;
    if (active) {
        PutRoom(eye, s_Editor.eye);
        PutRoom(at, s_Editor.at);
    }
}

int portViewEditorActive(void) { return s_Editor.isActive; }

int portViewEditorGame(float eye[3], float at[3]) {
    const ::gfx::Camera* const camera = GetCamera();
    if (camera == nullptr) {
        return 0;
    }
    PutPaperCut(math::Vec3(camera->m_View->m_Eye), eye);
    PutPaperCut(math::Vec3(camera->m_View->m_At), at);
    return 1;
}

int portViewEditorProject(const float p[3], float* sx, float* sy) {
    Lens lens;
    if (!s_Editor.isActive || !GetLens(&lens)) {
        return 0;
    }
    float place[3];
    PutRoom(p, place);
    const float way[3] = {place[0] - s_Editor.eye[0], place[1] - s_Editor.eye[1], place[2] - s_Editor.eye[2]};
    // The shared lens takes less than 1 before the eye for behind it, in the GameCube game's units: ten to one of these.
    const float UNIT = 10.0f;
    return portLensProject(Dot(lens.sides.axes[0], way) * UNIT, Dot(lens.sides.axes[1], way) * UNIT,
                           Dot(lens.sides.axes[2], way) * UNIT, lens.t, lens.aspect, lens.isMirrored, sx, sy);
}

int portViewEditorRay(float sx, float sy, float origin[3], float dir[3]) {
    Lens lens;
    if (!s_Editor.isActive || !GetLens(&lens)) {
        return 0;
    }
    float way[3];
    portLensRay(sx, sy, lens.t, lens.aspect, lens.isMirrored, way);
    for (int i = 0; i < 3; i++) {
        dir[i] = lens.sides.axes[0][i] * way[0] + lens.sides.axes[1][i] * way[1] + lens.sides.axes[2][i] * way[2];
    }
    PutPaperCut(math::Vec3(s_Editor.eye[0], s_Editor.eye[1], s_Editor.eye[2]), origin);
    return Normalize(dir);
}

void portViewEditorPicture(float w, float h, float rect[4]) { portLensPicture(w, h, ASPECT, rect); }

}  // extern "C"
