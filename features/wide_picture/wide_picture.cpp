// Another shape of the picture (encore/picture_events.h says how it is done).
//
// Not proven on a screen: that nothing but these cameras places things for a picture of 16:9. Models that are drawn to a
// picture of their own first (the offscreen camera) are placed by the size of the screen and may be off.
#include <math.h>
#include <string.h>

#include <algorithm>

#include "encore/picture_events.h"
#include "encore/movie_shape.h"
#include "framework/kit.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "gfx/manager.h"
#include "paper_cut/comfort_setting.h"
#include "pce/display.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "scene_ends.h"
#include "ui/hud/items.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "wide_picture.h"
#include "wld/fld/manager.h"

using gfx::cam::Projection;

namespace {

const f32 GAME_ASPECT = 16.0f / 9.0f;
const f32 HALF_WIDTH = 960.0f;  // of the HUD's picture
const f32 FADE_FAR = 500.0f;  // of the fades' camera only: what covers the picture is to go on covering all of it

const pce::paper_cut::Setting s_Aspect("aspect_ratio");
const pce::paper_cut::Setting s_Widest("aspect_max");
const pce::paper_cut::Setting s_IsHudAtEdges("wide_hud");
const pce::paper_cut::Setting s_HasSceneBars("aspect_scene_limits");

f32 s_X = 1.0f, s_Y = 1.0f;  // how much wider and higher than 16:9; one of them is 1
bool s_IsWideWanted = false;

/** Whether the projection is that of the screen, of the world or of the windows. Others are of shadows, mirrors, pictures. */
bool IsOfScreen(const Projection* projection) {
    if (projection->m_IsPerspective) {
        return fabsf(projection->m_Aspect - GAME_ASPECT) < 0.001f;
    }
    return projection->m_OrthoLeft == -960.0f && projection->m_OrthoRight == 960.0f && projection->m_OrthoBottom == -540.0f &&
           projection->m_OrthoTop == 540.0f && projection->m_Far != FADE_FAR;
}

bool IsStretched(const Projection* projection) { return (s_X != 1.0f || s_Y != 1.0f) && IsOfScreen(projection); }

/** The widest picture that the scene now fills, or 0 (Paper Cut's sceneLimit, with this game's rooms). */
f32 GetSceneLimit() {
    if (!s_HasSceneBars.IsOn() || !pce::features::IsInGame() || pouch::g_PouchData == nullptr) {
        return 0.0f;
    }
    if (wld::fld::g_Manager != nullptr && wld::fld::g_Manager->isBattle()) {
        return BATTLE_LIMIT;
    }
    const char* const map = pouch::g_PouchData->mapName.c_str();
    for (const SceneEnd& scene : SCENE_ENDS) {
        if (strcmp(scene.map, map) == 0) {
            return scene.widest;
        }
    }
    return 0.0f;
}

f32 GetWantedAspect() {
    // (by Paper Cut's choices, PORT_ASPECT_*; the first is the game's own shape)
    static const f32 ASPECTS[] = {GAME_ASPECT, 4.0f / 3.0f, GAME_ASPECT, 16.0f / 10.0f, 64.0f / 27.0f, 32.0f / 9.0f};
    static const f32 WIDEST[] = {100.0f, GAME_ASPECT, 64.0f / 27.0f};
    const s32 choice = s_Aspect.Get();
    f32 aspect = GAME_ASPECT;
    int width, height;
    if (choice < 6) {
        aspect = ASPECTS[choice];
    } else if (pce::gfx::GetWindowSize(&width, &height)) {
        aspect = std::max(static_cast<f32>(width) / static_cast<f32>(height), 1.0f);
    }
    aspect = std::min(aspect, std::min(WIDEST[s_Widest.Get()], 4.0f));
    s_IsWideWanted = aspect > GAME_ASPECT + 0.005f;
    const f32 limit = GetSceneLimit();
    return limit > 0.0f ? std::min(aspect, limit) : aspect;
}

// Paper Cut's first choice follows its switch between 4:3 and 16:9, which this game doesn't have.
void NameChoices() {
    static const char* const NAMES[] = {"The game's (16:9)", "4:3", "16:9", "16:10 (Steam Deck)", "21:9 (ultrawide)",
                                        "32:9 (super ultrawide)", "The window's"};
    portSettingsSetChoices("aspect_ratio", NAMES, 7);
}

/**
 * The name of a place comes in from the edge of a 16:9 picture and its strip ends there: in a wider one it would end in the
 * open. So it goes out with the status bar's halves, which the same setting takes to the edges.
 */
void MovePlaceName(ui::Layer& layer, f32 side) {
    if (layer.m_Model != nullptr) {
        layer.m_Model->m_Translate = vsetq_lane_f32(s_IsHudAtEdges.IsOn() ? side * HALF_WIDTH * (s_X - 1.0f) : 0.0f, layer.m_Model->m_Translate, 0);
    }
}

pce::features::EachFrame s_PlaceNames([] {
    static bool s_IsMoved = false;
    if ((s_X == 1.0f && !s_IsMoved) || ui::g_Manager == nullptr) {
        return;
    }
    s_IsMoved = s_X != 1.0f;
    if (ui::g_Manager->m_Caption != nullptr) {
        MovePlaceName(ui::g_Manager->m_Caption->m_Layer, 1.0f);
    }
    if (ui::g_Manager->m_Telop != nullptr) {
        MovePlaceName(ui::g_Manager->m_Telop->m_Layer, ui::g_Manager->m_Telop->m_PosIndex == 1 ? -1.0f : 1.0f);
    }
});

pce::features::EachFrame s_Frame([] {
    static bool s_IsNamed = false;
    if (!s_IsNamed) {
        s_IsNamed = true;
        NameChoices();
    }
    const f32 aspect = GetWantedAspect();
    // Within a pixel or two of 16:9 the game's own shape is kept.
    const f32 ratio = fabsf(aspect - GAME_ASPECT) < 0.005f ? 1.0f : aspect / GAME_ASPECT;
    const f32 x = std::max(ratio, 1.0f), y = std::max(1.0f / ratio, 1.0f);
    if ((x == s_X && y == s_Y) || gfx::g_Manager == nullptr) {
        return;
    }
    s_X = x;
    s_Y = y;
    pce::gfx::SetStretch(x, y);
    // The windows' cameras never move, so their matrices are made anew here.
    for (gfx::Camera* camera : gfx::g_Manager->m_Cameras) {
        Projection* projection = camera != nullptr ? camera->m_Projection : nullptr;
        if (projection == nullptr || !IsOfScreen(projection)) {
            continue;
        }
        if (projection->m_IsPerspective) {
            projection->setTypeToPerspective(false);
        } else {
            projection->setTypeToOrtho(false);
        }
    }
});

}  // namespace

void pce_GetPictureStretch(f32* x, f32* y) {
    *x = s_X;
    *y = s_Y;
}

f32 wide_picture::GetWidth() { return s_X; }
f32 wide_picture::GetHeight() { return s_Y; }
bool wide_picture::IsWideWanted() { return s_IsWideWanted; }

bool pce_StretchVolume(const Projection* projection, f32* left, f32* right, f32* bottom, f32* top) {
    if (!IsStretched(projection)) {
        return false;
    }
    *left *= s_X;
    *right *= s_X;
    *bottom *= s_Y;
    *top *= s_Y;
    return true;
}

void pce_StretchView(const Projection* projection, f32* fovy, f32* aspect) {
    if (IsStretched(projection)) {
        *fovy = 2.0f * atanf(tanf(*fovy * 0.5f) * s_Y);
        *aspect *= s_X / s_Y;
    }
}

void pce_ToScreenUnits(const Projection* projection, math::Vec3* place) {
    if (place != nullptr && IsStretched(projection)) {
        place->set_x(place->get_x() * s_X);
        place->set_y(place->get_y() * s_Y);
    }
}

void pce_FromScreenUnits(const Projection* projection, math::Vec3* place) {
    if (IsStretched(projection)) {
        place->set_x(place->get_x() / s_X);
        place->set_y(place->get_y() / s_Y);
    }
}

void pce_StretchScissor(s32* rectangle, s32 width, s32 height) {
    const s32 sizes[2] = {width, height};
    const f32 stretch[2] = {s_X, s_Y};
    for (s32 i = 0; i < 2; i++) {
        s32& start = rectangle[i];
        s32& size = rectangle[i + 2];
        if (stretch[i] == 1.0f || (start <= 0 && start + size >= sizes[i])) {
            continue;  // the whole screen stays the whole picture
        }
        const f32 middle = static_cast<f32>(sizes[i]) * 0.5f;
        start = static_cast<s32>(middle + (static_cast<f32>(start) - middle) / stretch[i]);
        size = static_cast<s32>(static_cast<f32>(size) / stretch[i]);
    }
}
