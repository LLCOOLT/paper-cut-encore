#include "free_camera.h"

#include <math.h>

#include <chrono>

#include "encore/linked_field.h"
#include "framework/kit.h"
#include "gfx/cam/viewproj.h"
#include "hid/manager.h"
#include "list_window/list_window.h"
#include "math/vector.h"
#include "pce/mouse.h"
#include "port/free_camera.h"
#include "port/view.h"
#include "paper_cut/linked_flip.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace free_camera {
namespace {

const float FULL_TILT = 72.0f;  // of the stick Paper Cut's numbers are for
const float CHEST = 2.0f;       // how high above the ground Mario's middle is
const float RAD_TO_DEG = 57.29578f;

PortFreeCamera s_Camera = {0.0f, 0.0f, 1.0f};
bool s_HoldsMouse = false;
bool s_IsFree = false;  // the player can turn it now

/** Seconds since the last call; a stop of the game counts as a tenth. */
float TakeSeconds() {
    typedef std::chrono::steady_clock Clock;
    static Clock::time_point s_Last;
    const Clock::time_point now = Clock::now();
    const float seconds = std::chrono::duration<float>(now - s_Last).count();
    s_Last = now;
    return seconds < 0.1f ? seconds : 0.1f;
}

}  // namespace

void Update(const input::Mouse& mouse) {
    const float seconds = TakeSeconds();
    const bool isOnField = wld::fld::g_Manager != nullptr && !wld::fld::g_Manager->isBattle();
    const bool isOn = portFreeCameraOn() != 0 && isOnField;
    const bool isFree = isOn && list_window::GetFreePlayer() != nullptr;
    s_IsFree = isFree;
    // The pointer is only held while the mouse turns the camera: in menus and scenes it is the player's again. Others hold
    // it too, so it is let go once and not in every frame.
    const bool holdsMouse = isFree && portMouseCameraOn() != 0;
    if (holdsMouse || s_HoldsMouse) {
        input::HoldMouse(holdsMouse);
    }
    s_HoldsMouse = holdsMouse;
    if (!isOn) {
        portFreeCameraReset(&s_Camera);
        return;
    }
    if (holdsMouse) {
        portFreeCameraMouse(static_cast<float>(mouse.moveX), static_cast<float>(mouse.moveY));
        if (mouse.clicks[input::Mouse_Middle] > 0) {
            portFreeCameraMouseCentre();
        }
    }
    const float32x4_t sticks = hid::g_Manager->m_Sticks;
    portFreeCameraStep(&s_Camera, isFree, portFreeCameraAxis(sticks[2] * FULL_TILT), portFreeCameraAxis(sticks[3] * FULL_TILT), seconds);
}

bool IsMoved() { return portFreeCameraMoved(&s_Camera) != 0; }

}  // namespace free_camera
}  // namespace pce

void pce_TurnCamera(gfx::cam::Viewproj* camera) {
    using namespace pce::free_camera;
    const float flipped = linked::GetFlipTurn() / RAD_TO_DEG, zoom = s_Camera.zoom * linked::GetFlipDistance();
    if ((!IsMoved() && flipped == 0.0f) || wld::fld::g_Manager == nullptr || wld::fld::g_Manager->isBattle()) {
        return;
    }
    const wld::fld::player::Player* mario = pce::features::GetPlayer();
    if (mario == nullptr) {
        return;
    }
    // By the offsets that scripts have for such a turn, and only for this frame's view: the direction the stick walks in
    // goes by the camera's own angle, which stays. They turn it round the point it looks at, which lies behind Mario; Paper
    // Cut turns it round his middle, so that point is taken round him as well.
    gfx::cam::View* view = camera->m_View;
    const math::Vec3 turned = view->m_ExtTargetRotDegOffset, moved = view->m_ExtPosOffset;
    const f32 scale = view->m_ExtTargetDistanceScale;
    const math::Vec3 from = math::Vec3(view->m_At) + moved - (mario->m_Position + math::Vec3(0.0f, CHEST, 0.0f));
    const f32 before = (math::Vec3(view->m_TargetRotDeg).get_y() + turned.get_y()) / RAD_TO_DEG, after = before + s_Camera.yaw + flipped;
    const f32 back = from.get_x() * sinf(before) + from.get_z() * cosf(before), aside = from.get_x() * cosf(before) - from.get_z() * sinf(before);
    const f32 tilted = (back * cosf(s_Camera.pitch) - from.get_y() * sinf(s_Camera.pitch)) * zoom;
    const f32 up = (from.get_y() * cosf(s_Camera.pitch) + back * sinf(s_Camera.pitch)) * zoom, side = aside * zoom;
    const math::Vec3 to(tilted * sinf(after) + side * cosf(after), up, tilted * cosf(after) - side * sinf(after));
    view->m_ExtPosOffset = moved + to - from;
    view->m_ExtTargetRotDegOffset = turned + math::Vec3(s_Camera.pitch * RAD_TO_DEG, (s_Camera.yaw + flipped) * RAD_TO_DEG, 0.0f);
    view->m_ExtTargetDistanceScale = scale * zoom;
    view->calcTargetDeg();
    if (flipped != 0.0f) {
        linked::SetFlipView(reinterpret_cast<const f32*>(&view->m_Eye), reinterpret_cast<const f32*>(&view->m_At));
    }
    view->m_ExtPosOffset = moved;
    view->m_ExtTargetRotDegOffset = turned;
    view->m_ExtTargetDistanceScale = scale;
}

// A finger that is drawn over the picture turns it as the mouse does (extern/paper_cut/settings/touch_overlay.cpp).
extern "C" {
int portViewMouseLook(void) { return pce::free_camera::s_IsFree && portMouseCameraOn() != 0 ? 1 : 0; }
void portViewMouse(float dx, float dy) { portFreeCameraMouse(dx, dy); }
void portViewMouseCentre(void) { portFreeCameraMouseCentre(); }
}

f32 pce_GetFlipTurn() { return linked::GetFlipTurn(); }
