// The pointer in the lists that open by themselves, outside the Start menu: a shop's goods, what to put down or give away, and
// whom an item is for. Where the finger points for each row is the game's own; how far a row reaches from there is written here.
#include "encore/list_mouse.h"

#include <math.h>

#include <algorithm>
#include <string>

#include "bindings/bindings.h"
#include "math/vector.h"
#include "menu_mouse.h"
#include "pce/mouse.h"
#include "ui/hud/items.h"
#include "ui/hud/select_window.h"
#include "ui/layer.h"

namespace {

using namespace pce::menu_mouse;

// In the units of the menus' scene (1920 by 1080).
const f32 ROW_LEFT = 40.0f, ROW_RIGHT = 760.0f;
const f32 SLOT_LEFT = 40.0f, SLOT_RIGHT = 760.0f, SLOT_HEIGHT = 86.0f;

const ui::hud::SelectWork* s_OpenSelect = nullptr;
u32 s_OpenFrame = 0;

}  // namespace

const ui::hud::SelectWork* pce::menu_mouse::GetOpenSelect() {
    return s_OpenFrame != 0 && pce::bindings::GetFrame() - s_OpenFrame <= 1 ? s_OpenSelect : nullptr;
}

s32 pce_PointSelectWindow(const ui::hud::SelectWork* work, const ui::Layer& finger) {
    s_OpenSelect = work;
    s_OpenFrame = pce::bindings::GetFrame();
    const pce::input::Mouse* mouse = TakeListPointer();
    if (mouse == nullptr) {
        return work->cursor;
    }
    const Spot at = GetPointer(*mouse, finger);
    const ui::hud::UISelectWindowData* data = work->getWindowData();
    const f32 x = work->basePos.get_x() + static_cast<f32>(data->offsetX);
    const s32 row = static_cast<s32>(roundf((work->basePos.get_y() - at.y) / work->rowHeight));
    const s32 shown = std::min(data->rowCount - 1, work->itemCount - work->top);
    const bool isOnRow = at.isThere && at.x >= x - ROW_LEFT && at.x <= x + ROW_RIGHT && row >= 0 && row < shown;
    SetOnRow(isOnRow);
    return isOnRow ? work->top + row : work->cursor;
}

s32 pce_PointUseItem(ui::hud::UseItem* window) {
    const pce::input::Mouse* mouse = TakeListPointer();
    if (mouse == nullptr) {
        return window->m_CursorRow;
    }
    const Spot at = GetPointer(*mouse, window->m_Layer);
    for (s32 i = 0; at.isThere && i <= window->m_PartyCount; i++) {
        const std::string slot = i == 0 ? "Lct_MAR" : "Lct_Party" + std::to_string(i);
        const math::Vec3 place(window->m_Layer.getLocatorPos(slot.c_str(), "Lct_C_"));
        if (at.x >= place.get_x() - SLOT_LEFT && at.x <= place.get_x() + SLOT_RIGHT && fabsf(at.y - place.get_y()) <= SLOT_HEIGHT * 0.5f) {
            SetOnRow(true);
            return i;
        }
    }
    SetOnRow(false);
    return window->m_CursorRow;
}
