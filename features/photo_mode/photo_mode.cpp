// Paper Cut's photo mode (extern/paper_cut, settings/features/photo_mode.cpp: its page, its buttons, its help and what is
// chosen) on this game: the field or the battle stands still, the camera is turned and the picture gets its look.
//
// Only the processes that draw go on, and the clock that everything moves by stands still. The camera is moved after the
// game has placed it, for the picture alone, and put back before the game places it again; so nothing of it stays.
#include "photo_mode.h"

#include "encore/adventure.h"
#include "encore/camera.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "fade/fade.h"
#include "gfx/camera.h"
#include "gfx/scene_obj.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "list_window/list_window.h"
#include "paper_cut/making_view.h"
#include "pce/finish.h"
#include "port/picture.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/ui_kit.h"
#include "port/view.h"
#include "sys/time/manager.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace photo_mode {
namespace {

const f32 TO_DEGREES = 57.29578f;
const f32 STICK_REST = 0.18f;
// Straight down the camera would have no upper side.
const f32 PITCH_MAX = 85.0f, PITCH_MIN = -25.0f;
const f32 CHEST = 0.9f;  // how high the middle of Mario is, in the field's units

// The processes that go on: the pad, the picture, the sound, the files, the clocks.
const char* const GOING_ON[] = {"g_Hid->main", "gfx->main", "gfx->postMain", "gfx->draw", "gfx->postUpdate", "g_Time->main",
                                "g_Eft->main", "g_Snd->main", "g_SndGogoS->main", "g_SndGogoS->postMain", "g_Fs->main",
                                "g_Save->main", "g_Fade->main", "g_Font->main", "sys::NotificationMessage"};

bool s_IsOn = false;
bool s_IsHeld = false;  // for another's still picture
bool s_IsRestHidden = false;
bool s_WasPaused = false;  // the clock, before the photo mode
f32 s_Yaw, s_Pitch;        // degrees, on top of the game's view
f32 s_Zoom = 1.0f;         // of its distance
f32 s_FocusX = 0.5f, s_FocusY = 0.5f;  // where Mario is in the picture, from its top left

/** The game's own view while the camera is moved. */
struct Kept {
    ::gfx::Camera* camera = nullptr;
    alignas(16) u8 view[sizeof(::gfx::cam::View)];
    math::Mtx43 viewMtx, invViewMtx;
    math::Mtx44 viewProjMtx;
    ::gfx::cam::RenderView renderView;
} s_Kept;

wld::GfxObj* GetGraphics() { return g_Wld != nullptr ? g_Wld->m_GfxObj : nullptr; }

/** What is drawn over the picture: the display, the windows and what lies over them. */
void ShowRest(bool isShown) {
    for (wld::GfxObj::Scene& scene : GetGraphics()->m_Scenes) {
        for (::gfx::SceneObj* object : {scene.m_SceneObj2d, scene.m_Scene2dAfter}) {
            if (object != nullptr) {
                // The flag of the parameters: the game's own code sets the other ones when a battle begins or ends.
                object->setHiddenByParams(!isShown);
            }
        }
    }
}

/** The clock stands still with the processes. */
void SetClock() {
    static bool s_IsStopped = false;
    const bool isStopped = s_IsOn || s_IsHeld;
    if (isStopped == s_IsStopped || sys::time::g_TimeManager == nullptr) {
        return;
    }
    s_IsStopped = isStopped;
    bool& isPaused = sys::time::g_TimeManager->m_Timers[sys::time::TIMER_BASE].m_IsPaused;
    if (isStopped) {
        s_WasPaused = isPaused;
    }
    isPaused = isStopped || s_WasPaused;
}

void SetOn(bool isOn) {
    s_IsOn = isOn;
    SetClock();
    if (isOn) {
        // Paper Cut holds the whole loop meanwhile. This game's has to draw, so only its processes are held.
        portFrameAdvanceHold(0);
    }
}

/** Where the middle of who the camera turns around is: Mario in the field, in a battle what the camera looks at. */
math::Vec3 GetMiddle(const ::gfx::cam::View& view) {
    const auto* const mario = tools::IsInBattle() ? nullptr : tools::GetMario();
    if (mario == nullptr) {
        return math::Vec3(view.m_At);
    }
    return mario->m_Position + math::Vec3(0.0f, CHEST, 0.0f);
}

/** The game goes on drawing, so what Paper Cut puts over its held picture comes with every frame. */
[[maybe_unused]] const bool s_HasPoster = [] {
    portUiAddPoster([] {
        if (s_IsOn) {
            portPhotoPost();
        }
    });
    return true;
}();

}  // namespace

void HoldGame(bool isHeld) {
    s_IsHeld = isHeld;
    SetClock();
}

}  // namespace photo_mode
}  // namespace pce

using namespace pce::photo_mode;

extern "C" {

/** For the field or a battle as it is played: not while a map loads or something covers the screen, not online and not in a replay. */
int portPhotoAvailable(void) {
    // A fade stands still with the rest: the picture would stay black.
    return (s_IsOn || (fade::g_Manager != nullptr && fade::g_Manager->isBright())) && pce::tools::IsInGame() && !pce::tools::IsLoadingMap() && GetGraphics() != nullptr && GetGraphics()->getCamera3d() != nullptr &&
           portStateSyncOn() == 0 && portReplayActive() == 0;
}

void portPhotoSet(int active, float yaw, float pitch, float zoom, int hideHud) {
    if (GetGraphics() == nullptr) {
        return;
    }
    if ((active != 0) != s_IsOn) {
        SetOn(active != 0);
    }
    s_Yaw = yaw * TO_DEGREES;
    s_Pitch = pitch * TO_DEGREES;
    s_Zoom = zoom;
    const bool hidesRest = active != 0 && hideHud != 0;
    if (hidesRest != s_IsRestHidden) {
        s_IsRestHidden = hidesRest;
        ShowRest(!hidesRest);
    }
}

int portViewMirrored(void) {
    math::Vec3 probe(1.0f, 0.0f, 0.0f);
    pce_MirrorScreenPos(&probe);
    return probe.get_x() < 0.0f;
}

int portPhotoHideHud(void) { return s_IsRestHidden; }

void portPhotoFocus(float* x, float* y) {
    *x = s_FocusX;
    *y = s_FocusY;
}

void portPhotoSticks(float* x, float* y, float* z) {
    if (hid::g_Manager == nullptr) {
        *x = *y = *z = 0.0f;
        return;
    }
    // The keys are in these, as the player has them on the sticks.
    const auto read = [](int axis) {
        const f32 value = hid::g_Manager->m_Sticks[axis];
        return fabsf(value) < STICK_REST ? 0.0f : value;
    };
    *x = read(0);
    *y = read(1);
    *z = read(3);
}

void portPictureSetPhoto(int on, int filter, int frame, int dof, float focusX, float focusY) {
    if (on == 0) {
        pce::gfx::SetPhotoLook(nullptr);
        return;
    }
    pce::gfx::PhotoLook look;
    static_assert(PORT_PHOTO_FILTER_FADED == 7 && PORT_PHOTO_FRAME_COUNT == 5 && PORT_PHOTO_DOF_COUNT == 3, "the numbers of PhotoLook");
    look.look = filter <= PORT_PHOTO_FILTER_FADED ? filter : 0;
    look.filter = filter == PORT_PHOTO_FILTER_CUT_PAPER       ? pce::gfx::FILTER_CUT_PAPER
                  : filter == PORT_PHOTO_FILTER_FOLDING_LIGHT ? pce::gfx::FILTER_FOLDED
                                                              : pce::gfx::FILTER_NONE;
    look.frame = frame;
    look.blur = dof;
    look.focusX = focusX;
    look.focusY = focusY;
    pce::gfx::SetPhotoLook(&look);
}

// The Start menu's row: once the menu is closed.
static int s_IsAsked = 0;
void portPhotoRequest(void) { s_IsAsked = 1; }
int portPhotoTakeRequest(void) {
    if (s_IsAsked != 0 && (pce::list_window::GetFreePlayer() != nullptr || pce::tools::IsInBattle())) {
        s_IsAsked = 0;
        return 1;
    }
    return 0;
}

}  // extern "C"

bool pce_IsProcessHeld(const char* name) {
    return (s_IsOn || s_IsHeld) && name != nullptr &&
           std::none_of(std::begin(GOING_ON), std::end(GOING_ON), [name](const char* other) { return strcmp(name, other) == 0; });
}

void pce_PutBackCamera(::gfx::Camera* camera) {
    if (s_Kept.camera == camera) {
        memcpy(static_cast<void*>(camera->m_View), s_Kept.view, sizeof(s_Kept.view));
        camera->m_ViewMtx = s_Kept.viewMtx;
        camera->m_InvViewMtx = s_Kept.invViewMtx;
        camera->m_ViewProjMtx = s_Kept.viewProjMtx;
        camera->m_RenderView = s_Kept.renderView;
        s_Kept.camera = nullptr;
    }
}

void pce_MoveCamera(::gfx::Camera* camera) {
    // Paper Cut's map editor looks through a camera of its own, by the same way there and back.
    const bool isEditor = !s_IsOn && pce::paper_cut::HasEditorCamera();
    if ((!s_IsOn && !isEditor) || GetGraphics() == nullptr || camera != GetGraphics()->getCamera3d()) {
        return;
    }
    memcpy(s_Kept.view, static_cast<const void*>(camera->m_View), sizeof(s_Kept.view));
    s_Kept.viewMtx = camera->m_ViewMtx;
    s_Kept.invViewMtx = camera->m_InvViewMtx;
    s_Kept.viewProjMtx = camera->m_ViewProjMtx;
    s_Kept.renderView = camera->m_RenderView;
    s_Kept.camera = camera;
    if (isEditor) {
        pce::paper_cut::PlaceEditorCamera(camera);
        return;
    }

    ::gfx::cam::View& view = *camera->m_View;
    const f32 pitch = view.m_TargetRotDeg.GetX();  // the eye over the point it looks at
    nn::util::Vector3f rotation = view.m_TargetRotDeg;
    rotation.SetX(std::min(std::max(pitch + s_Pitch, std::min(pitch, PITCH_MIN)), std::max(pitch, PITCH_MAX)));
    rotation.SetY(rotation.GetY() + s_Yaw);
    // The point looked at goes around Mario too, and nearer to him with the camera: all the way in, he is in the middle.
    const math::Vec3 middle = GetMiddle(view);
    const math::Vec3 away = math::Vec3(view.m_At) - middle;
    const f32 yaw = s_Yaw / TO_DEGREES, scale = std::min(s_Zoom, 1.0f);
    const f32 c = cosf(yaw), s = sinf(yaw);
    const math::Vec3 at = middle + math::Vec3(away.get_x() * c + away.get_z() * s, away.get_y(), away.get_z() * c - away.get_x() * s) * scale;
    view.setTargetDeg(at, rotation, view.m_TargetDistance * s_Zoom);

    math::Vec3 place;
    if (camera->calcScreenPos(&place, middle)) {
        pce_MirrorScreenPos(&place);
        s_FocusX = std::min(std::max(place.get_x() * 0.5f + 0.5f, 0.0f), 1.0f);
        s_FocusY = std::min(std::max(0.5f - place.get_y() * 0.5f, 0.0f), 1.0f);
    }
}
