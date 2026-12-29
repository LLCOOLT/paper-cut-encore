// The mouse and a controller's touchpad in this game's menus, for Paper Cut's code (port/menu_tap.h): what a click, a turn of
// the wheel or a swipe is there is Paper Cut's own (settings/features/menu_mouse.cpp, controller_light.cpp). Here it becomes
// the buttons and the stick of the first player, and a place for the game's lists (features/menu_mouse).
#include <math.h>
#include <stdint.h>

#include <algorithm>

#include "controllers_menu.h"
#include "bindings/bindings.h"
#include "field_click.h"
#include "pointer_place.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "menu_mouse/menu_mouse.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "pce/hotkeys.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "port/menu_tap.h"
#include "port/replay.h"
#include "wld/chr/chr.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace {

using namespace pce;

const int ABILITY_FRAMES = 3;    // a tenth of a second, as in Paper Cut
const int NOTCHES_WAITING = 8;   // more than that would go on scrolling after the wheel has stopped
const float SWIPE = 1400.0f / 127.0f;  // the stick's whole way is a swipe over a tenth of the touchpad

int s_BackFrames = 0, s_StartFrames = 0, s_AbilityFrames = 0;
int s_Notches = 0;           // still to go, up is positive
bool s_IsBetween = false;    // the stick rests for a frame between two notches, or the second one would be none
float s_SwipeX = 0.0f, s_SwipeY = 0.0f;
bool s_IsDrag = false;       // the pointer went on with the button held
float s_DragX = 0.0f, s_DragY = 0.0f;

/** A drag in one of the game's own lists or on the world map: what is under the pointer comes with it, or the list's bar does. */
struct Scroll {
    u32 frame = 0;       // of its last move
    float x = 0.0f, y = 0.0f;  // to here it is done, in halves of the picture, y up
    bool isScroll = false;     // it went so far that it is no press
    float barRows = 0.0f;      // it holds the bar: rows for each half of the picture's height
};
Scroll s_Scroll;
const float SCROLL_ROW = 0.14f, SCROLL_ROOM = 0.05f, MAP_SWIPE = 0.12f;

bool s_HasScrolled = false;  // since BeginDrag

/** Whether the pointer's move is taken for this. */
bool DragList(float x, float y) {
    const u32 now = bindings::GetFrame();
    const bool isNew = s_Scroll.frame == 0 || now - s_Scroll.frame > 3;
    if (isNew) {
        s_Scroll = Scroll();
        s_Scroll.x = x;
        s_Scroll.y = y;
        s_Scroll.barRows = menu_mouse::IsListUp() ? menu_mouse::GetRowsAtBar(x, y) : 0.0f;
    }
    s_Scroll.frame = now;
    if (portReplayPlaying() != 0 || !paper_cut::IsScrolledByDrag()) {
        return false;
    }
    if (menu_mouse::IsMapUp()) {
        s_SwipeX += (x - s_Scroll.x) * MAP_SWIPE;
        s_SwipeY -= (y - s_Scroll.y) * MAP_SWIPE;
        s_Scroll.x = x;
        s_Scroll.y = y;
        s_HasScrolled = true;
        return true;
    }
    s_Scroll.isScroll = s_Scroll.isScroll || s_Scroll.barRows > 0.0f || fabsf(y - s_Scroll.y) > SCROLL_ROOM;
    // The bar goes down with the pointer and the cursor too; a row that is held comes up with it, and the cursor goes on.
    const float step = s_Scroll.barRows > 0.0f ? 1.0f / s_Scroll.barRows : -SCROLL_ROW;
    const int rows = static_cast<int>((y - s_Scroll.y) / step);
    if (rows != 0) {
        s_Scroll.y += static_cast<float>(rows) * step;
        s_Notches = std::clamp(s_Notches + rows, -60, 60);
    }
    s_HasScrolled = s_HasScrolled || s_Scroll.isScroll;
    return s_Scroll.isScroll;
}

/** Counts one frame of a button down; true while it is held. */
bool Take(int* frames) {
    if (*frames <= 0) {
        return false;
    }
    --*frames;
    return true;
}

keys::Filter s_Keys(
    [] {
        return s_BackFrames > 0 || s_StartFrames > 0 || s_AbilityFrames > 0 || s_Notches != 0 || s_IsBetween ||
               s_SwipeX != 0.0f || s_SwipeY != 0.0f;
    },
    [](input::PlayerState& pad) {
        pad.buttons |= (Take(&s_BackFrames) ? input::Button_B : 0) | (Take(&s_StartFrames) ? input::Button_Plus : 0) |
                       (Take(&s_AbilityFrames) ? input::Button_X : 0);
        if (portMenuOpen() == 0) {
            s_Notches = 0;
            s_IsBetween = false;
            s_SwipeX = s_SwipeY = 0.0f;
            return;
        }
        if (s_IsBetween) {
            s_IsBetween = false;
        } else if (s_Notches != 0) {
            pad.leftY = s_Notches > 0 ? input::STICK_MAX : -input::STICK_MAX;
            s_Notches += s_Notches > 0 ? -1 : 1;
            s_IsBetween = true;
        }
        if (s_SwipeX != 0.0f || s_SwipeY != 0.0f) {
            // Against the finger, as if it held the page. (the touchpad counts down, the stick up)
            const auto tilt = [](float way) { return static_cast<int32_t>(std::clamp(way * SWIPE, -1.0f, 1.0f) * input::STICK_MAX); };
            pad.leftX = tilt(-s_SwipeX);
            pad.leftY = tilt(s_SwipeY);
            s_SwipeX = s_SwipeY = 0.0f;
        }
    });

/**
 * Escape is the key of the Start menu, and as in Paper Cut the one that leads back in a menu or a text. What it was pressed for counts
 * until it is let go: the press that opens the menu doesn't close it again.
 */
const int KEY_ESCAPE = 0x1b;
keys::Filter s_Escape(
    [] {
        static bool s_WasHeld = false, s_IsBack = false;
        const bool isHeld = input::IsKeyHeld(KEY_ESCAPE);
        if (isHeld && !s_WasHeld) {
            s_IsBack = portMenuBackOpen() != 0;
        }
        s_WasHeld = isHeld;
        return isHeld && s_IsBack;
    },
    [](input::PlayerState& pad) {
        // (only while the player has it as that key)
        if ((pad.buttons & input::Button_Plus) != 0) {
            pad.buttons = (pad.buttons & ~static_cast<uint32_t>(input::Button_Plus)) | input::Button_B;
        }
    });

// The pointer, until a list asks.
bool s_IsUsed = false;  // Paper Cut's file has given a place, so it is the one that counts
bool s_HasMoved = false, s_IsClicked = false;
int s_Moves = 0, s_Clicks = 0;
float s_X = 0.0f, s_Y = 0.0f;  // as input::Mouse has them

void Point(float nx, float ny, bool isClick) {
    s_IsUsed = true;
    // (a replay takes nothing of the player; and a move never takes the place of a click that waits)
    if (portReplayPlaying() != 0 || (s_IsClicked && !isClick)) {
        return;
    }
    s_X = nx * 2.0f - 1.0f;
    s_Y = 1.0f - ny * 2.0f;
    s_HasMoved = true;
    s_IsClicked = isClick;
    s_Moves++;
    s_Clicks += isClick ? 1 : 0;
}

/** Whether a place of the picture is on the character: between its feet and its head, and as wide as it is hit. */
bool IsOn(wld::chr::Chr* chr, float x, float y) {
    hud::Point feet, head, side;
    if (chr == nullptr || !chr->isVisible()) {
        return false;
    }
    const float atX = chr->m_Position.get_x(), atY = chr->m_Position.get_y(), atZ = chr->m_Position.get_z();
    if (!hud::Project(math::Vec3(atX, atY, atZ), &feet) || !hud::Project(math::Vec3(atX, atY + chr->m_HitHeight, atZ), &head) ||
        !hud::Project(math::Vec3(atX + chr->m_HitWidth * 0.5f, atY, atZ), &side)) {
        return false;
    }
    const float halfWidth = std::max(fabsf(side.x - feet.x), fabsf(feet.y - head.y) * 0.25f);
    return fabsf(x - feet.x) <= halfWidth && y <= feet.y && y >= head.y;
}

}  // namespace

namespace pce {
namespace paper_cut {

bool TakePointer(input::Mouse* mouse) {
    *mouse = input::Mouse();
    mouse->x = s_X;
    mouse->y = s_Y;
    mouse->isOverPicture = true;
    mouse->hasMoved = s_HasMoved;
    mouse->clicks[input::Mouse_Left] = s_IsClicked ? 1 : 0;
    s_HasMoved = s_IsClicked = false;
    return s_IsUsed;
}

PointerPlace GetPointerPlace() { return {(s_X + 1.0f) * 0.5f, (1.0f - s_Y) * 0.5f, s_Moves, s_Clicks}; }

bool TakeDrag(float* x, float* y) {
    const bool isDrag = s_IsDrag;
    s_IsDrag = false;
    *x = s_DragX;
    *y = s_DragY;
    return isDrag;
}

bool IsScrolledByDrag() {
    return portMenuOpen() != 0 && !game_ui::IsSheetOpen() && (menu_mouse::IsListUp() || menu_mouse::IsMapUp() || game_ui::IsListOpen());
}
void BeginDrag() { s_HasScrolled = false; }
bool HasScrolled() { return s_HasScrolled; }

}  // namespace paper_cut
}  // namespace pce

extern "C" {

void portMenuClick(float nx, float ny) { Point(nx, ny, true); }
void portMenuHover(float nx, float ny) { Point(nx, ny, false); }
void portMenuDrag(float nx, float ny) {
    s_IsDrag = true;
    s_DragX = nx * 2.0f - 1.0f;
    s_DragY = 1.0f - ny * 2.0f;
    if (!DragList(s_DragX, s_DragY)) {
        Point(nx, ny, false);
    }
}

int portMenuBackOpen(void) {
    if (portMenuOpen() != 0) {
        return 1;
    }
    if (msg::g_Manager != nullptr) {
        for (const auto& message : msg::g_Manager->m_Messages) {
            switch (message.m_State) {
            case msg::Message::STATE_PRINT:
            case msg::Message::STATE_PAGE_KEY:
            case msg::Message::STATE_KEY:
            case msg::Message::STATE_NEXT_KEY:
            case msg::Message::STATE_SCROLL_KEY:
            case msg::Message::STATE_SELECT_WAIT:
            case msg::Message::STATE_SELECT: return 1;
            default: break;
            }
        }
    }
    return 0;
}

void portMenuBack(void) {
    if (portMenuBackOpen() != 0) {
        s_BackFrames = 1;
    }
}

void portMenuRightClick(void) {
    if (portMenuBackOpen() != 0) {
        portMenuBack();
    } else if (hud::IsFieldFree()) {
        s_StartFrames = 1;
    }
}

void portMenuPartnerAbility(void) {
    if (portMenuBackOpen() == 0 && hud::IsFieldFree()) {
        s_AbilityFrames = ABILITY_FRAMES;
    }
}

void portMenuFieldClick(float nx, float ny) {
    if (portMenuBackOpen() != 0 || !hud::IsFieldFree() || portReplayPlaying() != 0) {
        return;
    }
    const float x = nx * hud::WIDTH, y = ny * hud::HEIGHT;
    const wld::fld::player::Player* mario = wld::fld::player::GetMario();
    if (mario != nullptr && IsOn(mario->m_Party, x, y)) {
        s_AbilityFrames = ABILITY_FRAMES;
    } else {
        field_click::Start(x, y);
    }
}

void portMenuWheel(int notches) {
    if (portMenuOpen() != 0) {
        s_Notches = std::clamp(s_Notches + notches, -NOTCHES_WAITING, NOTCHES_WAITING);
    }
}

void portMenuTouchpad(float dx, float dy) {
    if (portMenuOpen() != 0) {
        s_SwipeX += dx;
        s_SwipeY += dy;
    }
}

}  // extern "C"
