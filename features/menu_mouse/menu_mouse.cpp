#include "menu_mouse.h"

#include <math.h>

#include <string>

#include "bindings/bindings.h"
#include "gfx/camera.h"
#include "gfx/render_obj.h"
#include "gfx/scene_obj.h"
#include "hid/manager.h"
#include "paper_cut/controllers_menu.h"
#include "pce/mouse.h"
#include "ui/layer.h"

namespace pce {
namespace menu_mouse {
namespace {

const float ROW_WIDTH = 0.45f;  // from a row's place to its ends, in halves of the picture

input::Mouse s_Mouse;       // this frame's
bool s_IsClicked = false;   // a click that waits a frame, so that a list can pick the row first
u32 s_ListFrame = 0;        // of the last list that asked
u32 s_WindowFrame = 0;      // of the last window of choices that asked: it lies over the Start menu
bool s_IsOnRow = false;     // what it was told

}  // namespace

void Update() {
    // Paper Cut's "Mouse in menus" says when the pointer is a menu's, and has done the wheel and the right button already.
    const bool isMenus = paper_cut::TakePointer(&s_Mouse);
    const bool wasClicked = s_IsClicked;
    s_IsClicked = false;
    if (!isMenus) {
        s_Mouse = input::Mouse();
        return;
    }
    if (PointAtBattle(s_Mouse)) {
        return;
    }
    bool isOnPlace = false;
    const bool isWindowUp = s_WindowFrame != 0 && bindings::GetFrame() - s_WindowFrame <= 1;
    if (!isWindowUp && PointAtStartMenu(s_Mouse, &isOnPlace)) {
        s_ListFrame = bindings::GetFrame();
        s_IsOnRow = isOnPlace;
    }
    const bool isList = s_ListFrame != 0 && bindings::GetFrame() - s_ListFrame <= 1;
    if (wasClicked && (!isList || s_IsOnRow)) {
        bindings::Press(hid::PAD_A);
    }
    s_IsClicked = s_Mouse.clicks[input::Mouse_Left] > 0;
}

const input::Mouse* TakeListPointer() {
    s_ListFrame = s_WindowFrame = bindings::GetFrame();
    const bool isClick = s_Mouse.clicks[input::Mouse_Left] > 0;
    return (s_Mouse.hasMoved || isClick) && s_Mouse.isOverPicture ? &s_Mouse : nullptr;
}

void SetOnRow(bool isOnRow) { s_IsOnRow = isOnRow; }

bool IsListUp() { return s_ListFrame != 0 && bindings::GetFrame() - s_ListFrame <= 2; }

}  // namespace menu_mouse
}  // namespace pce

s32 pce_GetPointedRow(ui::Layer& layer, s32 count, s32 row) {
    using namespace pce::menu_mouse;
    s_ListFrame = s_WindowFrame = pce::bindings::GetFrame();
    // A pointer that lies still leaves the cursor to the keys.
    const bool isClick = s_Mouse.clicks[pce::input::Mouse_Left] > 0;
    if ((!s_Mouse.hasMoved && !isClick) || !s_Mouse.isOverPicture || layer.m_Model == nullptr) {
        return row;
    }
    gfx::SceneObj* scene = layer.m_Model->m_Obj->m_Scene;
    s_IsOnRow = false;
    if (scene == nullptr || scene->m_Camera == nullptr) {
        return row;
    }
    // The rows' places; how high a row is follows from how far apart they are.
    float nearest = 1e9f, apart = 0.16f, lastY = 0.0f;
    s32 pointed = row;
    for (s32 i = 0; i < count; i++) {
        const std::string button = "Lct_Btn" + std::to_string(i + 1);
        math::Vec3 screen;
        if (!scene->m_Camera->calcScreenPos(&screen, math::Vec3(layer.getLocatorPos(button.c_str(), "Lct_C_")))) {
            continue;
        }
        const float y = screen.get_y();
        if (i > 0 && fabsf(y - lastY) > 0.01f) {
            apart = fminf(apart, fabsf(y - lastY));
        }
        lastY = y;
        // Not measured on the picture yet: whether the place is the middle of a row or its left end.
        const float away = fabsf(s_Mouse.y - y);
        if (away < nearest && fabsf(s_Mouse.x - screen.get_x()) < ROW_WIDTH) {
            nearest = away;
            pointed = i;
        }
    }
    s_IsOnRow = nearest <= apart * 0.6f;
    return s_IsOnRow ? pointed : row;
}

s32 pce_GetPointedFile(ui::Layer* files, s32 count, s32 cursor) {
    using namespace pce::menu_mouse;
    s_ListFrame = s_WindowFrame = pce::bindings::GetFrame();
    const bool isClick = s_Mouse.clicks[pce::input::Mouse_Left] > 0;
    if ((!s_Mouse.hasMoved && !isClick) || !s_Mouse.isOverPicture) {
        return cursor;
    }
    s_IsOnRow = false;
    // A card lies right of the place that the finger points at, somewhat lower; in halves of the picture.
    const float LEFT = -0.03f, RIGHT = 0.87f, ABOVE = 0.24f, BELOW = 0.44f;
    for (s32 i = 0; i < count; i++) {
        ui::Layer& file = files[i];
        gfx::SceneObj* scene = file.m_Model != nullptr ? file.m_Model->m_Obj->m_Scene : nullptr;
        math::Vec3 screen;
        if (scene == nullptr || scene->m_Camera == nullptr ||
            !scene->m_Camera->calcScreenPos(&screen, math::Vec3(file.getLocatorPos("Lct_C_", nullptr)))) {
            continue;
        }
        const float x = s_Mouse.x - screen.get_x(), y = s_Mouse.y - screen.get_y();
        if (x > LEFT && x < RIGHT && y < ABOVE && y > -BELOW) {
            s_IsOnRow = true;
            return i;
        }
    }
    return cursor;
}
