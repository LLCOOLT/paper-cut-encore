// Paper Cut's "HUD size" and "Large text" on the ring of commands and the list of moves and items: the ring grows around the one
// who chooses, the list around its own middle, as long as both stay in the picture.
#include "encore/battle_menus.h"

#include <math.h>

#include <algorithm>

#include "gfx/models/scissor_obj.h"
#include "paper_cut/comfort_setting.h"
#include "text_size/text_size.h"
#include "wide_picture/wide_picture.h"
#include "wld/btl/ui/ui.h"

using namespace wld::btl::ui;

namespace {

const pce::paper_cut::Setting s_Percent("hud_scale");

const f32 HALF_WIDTH = 960.0f, HALF_HEIGHT = 540.0f, MARGIN = 20.0f;
// The list from its first row's place: its ends to the left and the right (the finger, the points), and the rows it shows.
const f32 LIST_LEFT = -455.0f, LIST_RIGHT = 420.0f;
const f32 LIST_ROWS = 6.0f, HELP_HEIGHT = 214.0f;  // (the help below it, which grows with the hud)
const f32 COMMAND_HALF = 95.0f, RING_BOTTOM = -170.0f;  // half a command of the ring, and how low it may reach
// The chosen command stays up as the list's title. The game has it over the end of the first row; a larger one stands beside that row,
// as there is no room left over it. From the middle of its balloon, the icon being left of it:
const f32 TITLE_LEFT = -235.0f, TITLE_RIGHT = 150.0f, TITLE_ABOVE = 80.0f;
// While a target is chosen: the move's strip reaches from the left end, the names' strips to the right one, all from the same height on.
const f32 STRIP_END = 943.0f, MOVE_END = 859.0f, STRIP_TOP = 293.0f, STRIP_MOST = 1.35f;  // (larger ones would meet in the middle)
const f32 BAR_HEIGHT = 92.0f, BAR_HEIGHT_TWO = 180.0f;  // the hud's bar in one row, and in the two of a larger one

/** The menus' size: the hud's, and larger with the texts (`room`: the most that fits). */
f32 GetScale(f32 room) {
    const f32 hud = static_cast<f32>(std::clamp<s32>(s_Percent.Get(), 50, 150)) / 100.0f;
    return std::min(hud * pce::text_scale::GetBattleScale(), std::max(room, 0.9f));
}

struct Zoom {
    f32 scale, x, y;  // the point that stays, and how far all of it is moved then
    f32 moveX = 0.0f, moveY = 0.0f;

    f32 atX(f32 at) const { return x + (at - x) * scale + moveX; }
    f32 atY(f32 at) const { return y + (at - y) * scale + moveY; }
    void apply(UILayer* layer, const math::Vec3& size) const {
        if (layer != nullptr) {
            layer->m_Position.set_x(atX(layer->m_Position.get_x()));
            layer->m_Position.set_y(atY(layer->m_Position.get_y()));
            layer->m_Scale = math::Vec3(size.get_x() * scale, size.get_y() * scale, size.get_z());
        }
    }
};

/** How far to move a stretch from `least` to `most` so that it lies between the two ends. */
f32 KeepInside(f32 least, f32 most, f32 from, f32 to) {
    return least < from ? from - least : most > to ? to - most : 0.0f;
}

bool IsBarInTwoRows() { return static_cast<f32>(s_Percent.Get()) / 100.0f > std::max(wide_picture::GetWidth(), 1.0f); }

/** Where the hud's bar ends: the menus begin below it. */
f32 GetTop() {
    const f32 hud = static_cast<f32>(std::clamp<s32>(s_Percent.Get(), 50, 150)) / 100.0f;
    const bool isInTwo = IsBarInTwoRows();
    return HALF_HEIGHT - (isInTwo ? BAR_HEIGHT_TWO : BAR_HEIGHT) * hud - MARGIN * 0.5f;
}

/** The list's zoom; both menus are laid out with the same places. False: it has its own size. */
struct ListPlace {
    Zoom zoom;
    math::Vec3 first;
    f32 step;
    bool isTitleBeside;
};
bool GetListPlace(UILayer* layout, ListPlace* place) {
    const math::Vec3 first = layout->getLocatorWorldPos("Lct_Btn_Sub1"), second = layout->getLocatorWorldPos("Lct_Btn_Sub2");
    const f32 step = first.get_y() - second.get_y(), height = step * LIST_ROWS;
    const f32 help = HELP_HEIGHT * std::max(static_cast<f32>(s_Percent.Get()) / 100.0f, 1.0f);
    const f32 over = TITLE_ABOVE - step * 0.5f;  // (the title is higher than the row it stands beside)
    const f32 low = -HALF_HEIGHT + help + MARGIN, high = GetTop();
    const f32 half = HALF_WIDTH * std::max(wide_picture::GetWidth(), 1.0f) - MARGIN;
    // (at the game's own size, and with the bar in its one row, nothing is in the way)
    if (step <= 0.0f || (GetScale(1.0e9f) == 1.0f && !IsBarInTwoRows())) {
        return false;
    }
    const f32 scale = GetScale(std::min((high - low) / (height + over), 2.0f * half / (LIST_RIGHT - LIST_LEFT + TITLE_RIGHT - TITLE_LEFT)));
    const bool isTitleBeside = scale > 1.0f || IsBarInTwoRows();
    const f32 top = first.get_y() + step * 0.5f, bottom = top - height;
    Zoom zoom = {scale, first.get_x() + (LIST_LEFT + LIST_RIGHT) * 0.5f, (top + bottom) * 0.5f};
    if (std::abs(first.get_y()) < HALF_HEIGHT) {  // (it waits below the picture)
        const f32 right = first.get_x() + LIST_RIGHT + (isTitleBeside ? TITLE_RIGHT - TITLE_LEFT : 0.0f);
        zoom.moveX = KeepInside(zoom.atX(first.get_x() + LIST_LEFT), zoom.atX(right), -half, half);
        zoom.moveY = KeepInside(zoom.atY(bottom), zoom.atY(isTitleBeside ? top + over : top), low, high);
    }
    *place = {zoom, first, step, isTitleBeside};
    return true;
}

}  // namespace

void pce_SizeCommandList(UICommandList* list) {
    static bool s_IsSized = false;
    ListPlace place;
    const bool isOther = GetListPlace(list->m_Layout, &place);
    const math::Vec3 one(1.0f, 1.0f, 1.0f);
    if (!isOther) {
        if (s_IsSized) {
            s_IsSized = false;  // (the rows get their own size back each frame, these two never do)
            list->m_Cursor->m_Scale = one;
            list->m_ScrollArrow->m_Scale = one;
        }
        return;
    }
    s_IsSized = true;
    const Zoom& zoom = place.zoom;
    const f32 scale = zoom.scale;
    for (UICommandListButton& button : list->m_Buttons) {
        zoom.apply(button.m_Layout, button.m_Scale);
    }
    zoom.apply(list->m_Cursor, one);
    zoom.apply(list->m_ScrollArrow, one);
    if (list->m_Layout->m_Scissor != nullptr) {
        s32* const box = list->m_Layout->m_Scissor->m_Scissor;
        const f32 left = zoom.atX(static_cast<f32>(box[0]) - HALF_WIDTH), low = zoom.atY(static_cast<f32>(box[1]) - HALF_HEIGHT);
        box[0] = std::max(static_cast<s32>(left + HALF_WIDTH), 0);
        box[1] = std::max(static_cast<s32>(low + HALF_HEIGHT), 0);
        box[2] = static_cast<s32>(static_cast<f32>(box[2]) * scale);
        box[3] = static_cast<s32>(static_cast<f32>(box[3]) * scale);
    }
}

void pce_SizeCommandRing(UIRingCommand* ring, s32 count) {
    if (count < 1) {
        return;
    }
    // It fills the room between the hud's bar and the sign at Mario's feet, no more.
    f32 highest = -1.0e9f, lowest = 1.0e9f;
    for (s32 i = 0; i < count; i++) {
        if ((ring->m_ButtonFlags[i] & RING_BUTTON_FLAG_FRONT) == 0 || count == 1) {
            highest = std::max(highest, ring->m_Buttons[i].m_Position.get_y() + COMMAND_HALF);
        }
        lowest = std::min(lowest, ring->m_Buttons[i].m_Position.get_y() - COMMAND_HALF);
    }
    static f32 s_Height = 0.0f;  // (once the chosen command has left, the ring is no measure)
    if (ring->m_State == RING_COMMAND_STATE_OPEN && ring->m_OpenState == RING_COMMAND_OPEN_STAND) {
        s_Height = highest - lowest;
    }
    const f32 scale = GetScale(s_Height > 0.0f ? (GetTop() - RING_BOTTOM) / s_Height : 1.0f);
    if (scale == 1.0f && !IsBarInTwoRows()) {
        return;  // (each frame gives the commands their places and sizes anew)
    }
    math::Vec3 middle;
    ring->getRingCenter(&middle);
    Zoom zoom = {scale, middle.get_x(), middle.get_y()};
    f32 left = 1.0e9f, right = -1.0e9f, top = -1.0e9f;
    for (s32 i = 0; i < count; i++) {
        const math::Vec3& at = ring->m_Buttons[i].m_Position;
        left = std::min(left, zoom.atX(at.get_x() - COMMAND_HALF));
        right = std::max(right, zoom.atX(at.get_x() + COMMAND_HALF));
        top = std::max(top, zoom.atY(at.get_y() + COMMAND_HALF));
    }
    const f32 half = HALF_WIDTH * std::max(wide_picture::GetWidth(), 1.0f) - MARGIN;
    zoom.moveX = KeepInside(left, right, -half, half);
    zoom.moveY = std::min(GetTop() - top, 0.0f);
    ListPlace list;
    const bool isTitleBeside = GetListPlace(ring->m_Layout, &list) && list.isTitleBeside;
    const math::Vec3 title = ring->m_Layout->getLocatorWorldPos("Lct_Btn_Main_Moved");
    const f32 whole = hypotf(title.get_x() - middle.get_x(), title.get_y() - middle.get_y());
    for (s32 i = 0; i < count; i++) {
        UILayer* const layer = ring->m_Buttons[i].m_Layer;
        const math::Vec3& at = ring->m_Buttons[i].m_Position;
        zoom.apply(layer, ring->m_Buttons[i].m_Scale);
        if (layer == nullptr || !isTitleBeside || (ring->m_ButtonFlags[i] & RING_BUTTON_FLAG_FRONT) == 0 || whole <= 0.0f) {
            continue;
        }
        // The chosen one flies from its place in the ring to the one beside the list.
        const f32 share = std::clamp(1.0f - hypotf(title.get_x() - at.get_x(), title.get_y() - at.get_y()) / whole, 0.0f, 1.0f);
        const f32 toX = list.zoom.atX(list.first.get_x() + LIST_RIGHT - TITLE_LEFT), toY = list.zoom.atY(list.first.get_y());
        layer->m_Position.set_x(layer->m_Position.get_x() + (toX - layer->m_Position.get_x()) * share);
        layer->m_Position.set_y(layer->m_Position.get_y() + (toY - layer->m_Position.get_y()) * share);
        const math::Vec3& size = ring->m_Buttons[i].m_Scale;
        const f32 now = scale + (list.zoom.scale - scale) * share;
        layer->m_Scale = math::Vec3(size.get_x() * now, size.get_y() * now, size.get_z());
    }
}

void pce_SizeTargets(UIEnemyName* names) {
    if (!names->m_Ready) {
        return;
    }
    // The move's strip follows a place in this layout, and the names stand at places in it: they grow and move with it.
    const f32 scale = GetScale(STRIP_MOST);
    names->m_Layout->m_Scale = math::Vec3(scale, scale, 1.0f);
    names->m_Layout->m_Position = math::Vec3(0.0f, std::min(GetTop(), STRIP_TOP) - STRIP_TOP * scale, 0.0f);
    names->m_Button->m_FollowOffset = math::Vec3(MOVE_END * (scale - 1.0f), 0.0f, 0.0f);
}

void pce_SizeTargetName(UILayer* name) {
    const f32 scale = GetScale(STRIP_MOST);
    name->m_Scale = math::Vec3(scale, scale, 1.0f);
    name->m_Position.set_x(name->m_Position.get_x() - STRIP_END * (scale - 1.0f));
}
