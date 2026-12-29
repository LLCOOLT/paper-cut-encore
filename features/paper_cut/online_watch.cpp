// Watching a room (port/spectate.h, Paper Cut's spectate_pc.c and statesync_spectate_pc.inc). A watcher is a guest who plays nobody
// (online_seats.cpp, WATCHER). L and R choose whom he sees: the host, with the host's own camera; another player, whom this game's
// camera follows because the watcher's unseen Mario stands where that player is; or nobody, with a camera that he moves himself. He
// goes along to the room of whoever he follows. A battle of a player who fights alone is shown beside it (features/online/spectate.cpp).
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "framework/mode.h"
#include "gfx/cam/viewproj.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "online_rows.h"
#include "online/online.h"
#include "online_scene.h"
#include "online_seats.h"
#include "port/labs.h"
#include "port/spectate.h"
#include "port/spectate_choice.h"
#include "port/statesync.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

namespace fld = ::wld::fld;

const int HOST = 1, FREE = 0;  // of what can be chosen: the host is player 1
// Paper Cut's numbers, in this game's units, of which one is ten of the original's.
const f32 PAN_SPEED = 0.9f, DRAG_REACH = 70.0f;
const f32 TURN_SPEED = 2.0f * 0.017453292f, TURN_MOST = 20.0f * 0.017453292f;
const f32 ZOOM_LEAST = 0.65f, ZOOM_MOST = 2.2f, ZOOM_SPEED = 0.02f, ZOOM_NOTCH = 0.1f;
const f32 STICK_REST = 0.16f;
const f32 ROOM_EDGE = 6.0f;                     // so far beyond the outermost thing of the room
const f32 NAME_HEIGHT = 4.4f, PARTNER_NAME_HEIGHT = 3.2f;
const u32 GOLD = 0xffd840ffu;

bool IsWatcher() { return portStateSyncWatcher() != 0; }
bool CanChoose() { return IsWatcher() && portLabOn("spectate") != 0 && !features::IsModeOn(); }
bool IsOnField() { return tools::IsInGame() && !tools::IsLoadingMap() && !tools::IsInBattle() && tools::GetMario() != nullptr; }

/** Where player `player` (1 to 4) is: in his own game, or as whom he plays in the host's. */
bool FindPlace(int player, std::string* map, math::Vec3* place) {
    const int character = GetCharacter(player - 1);
    const int seat = character == 0 ? player - 1 : 0;
    *map = GetFigureMap(seat);
    return !map->empty() && GetFigurePlace(seat, place, character == 0 ? 0 : character - 1);
}

f32 GetTilt(f32 value) {
    const f32 past = fabsf(value) - STICK_REST;
    return past <= 0.0f ? 0.0f : std::min(past / (0.9f - STICK_REST), 1.0f) * (value < 0.0f ? -1.0f : 1.0f);
}

/** The part of the map that has anything in it: the free camera stays over that. */
void KeepInRoom(const math::Vec3& at) {
    math::Vec3 low = at, high = at;
    const auto add = [&](const math::Vec3& place) {
        low = math::Vec3(std::min(low.get_x(), place.get_x()), 0.0f, std::min(low.get_z(), place.get_z()));
        high = math::Vec3(std::max(high.get_x(), place.get_x()), 0.0f, std::max(high.get_z(), place.get_z()));
    };
    if (fld::npc::g_Manager != nullptr) {
        for (::wld::chr::Chr& chr : fld::npc::g_Manager->m_ChrList) {
            add(chr.m_Position);
        }
    }
    if (fld::g_Manager != nullptr && fld::g_Manager->m_MobjManager != nullptr) {
        for (::wld::chr::Chr& chr : fld::g_Manager->m_MobjManager->m_ChrList) {
            add(chr.m_Position);
        }
    }
    auto& free = gPortSpectate.free;
    free.x = std::clamp(free.x, low.get_x() - ROOM_EDGE - at.get_x(), high.get_x() + ROOM_EDGE - at.get_x());
    free.z = std::clamp(free.z, low.get_z() - ROOM_EDGE - at.get_z(), high.get_z() + ROOM_EDGE - at.get_z());
}

/** One frame of the free camera: the sticks (or B and ZL to turn, X and Y to come near and go away), the mouse and the finger. */
void MoveFree(const tools::Pad& pad, const math::Vec3& eye, const math::Vec3& at) {
    auto& free = gPortSpectate.free;
    f32 lookX = at.get_x() - eye.get_x(), lookZ = at.get_z() - eye.get_z();
    const f32 length = sqrtf(lookX * lookX + lookZ * lookZ);
    lookX = length < 0.1f ? 0.0f : lookX / length;
    lookZ = length < 0.1f ? -1.0f : lookZ / length;
    const f32 c = cosf(free.yaw), s = sinf(free.yaw);
    const f32 x = lookX * c + lookZ * s, z = -lookX * s + lookZ * c;
    const auto held = [&pad](u32 on, u32 back) { return ((pad.hold & on) != 0 ? 0.5f : 0.0f) - ((pad.hold & back) != 0 ? 0.5f : 0.0f); };
    const f32 turn = GetTilt(pad.sticks[2]) != 0.0f ? GetTilt(pad.sticks[2]) : held(hid::PAD_B, hid::PAD_ZL);
    const f32 nearer = GetTilt(pad.sticks[3]) != 0.0f ? GetTilt(pad.sticks[3]) : held(hid::PAD_X, hid::PAD_Y);
    // Up is away from the eye; what is dragged comes along with the finger.
    const f32 ahead = (GetTilt(pad.sticks[1]) * PAN_SPEED + free.dragY * DRAG_REACH) * free.zoom;
    const f32 aside = (GetTilt(pad.sticks[0]) * PAN_SPEED - free.dragX * DRAG_REACH) * free.zoom;
    free.x += x * ahead - z * aside;
    free.z += z * ahead + x * aside;
    free.yaw = std::clamp(free.yaw + turn * TURN_SPEED, -TURN_MOST, TURN_MOST);  // (the rooms are built for one side only)
    free.zoom = std::clamp(free.zoom * (1.0f - nearer * ZOOM_SPEED) - free.wheel * ZOOM_NOTCH, ZOOM_LEAST, ZOOM_MOST);
    free.dragX = free.dragY = free.wheel = 0.0f;
    KeepInRoom(at);
}

tools::Pad s_Pad;       // the watcher's, before the scene takes it away (online_scene.cpp)
math::Vec3 s_Eye, s_At;  // the game's own view of late

// (the order of its place in the list: before the one of online_scene.cpp, which leaves nothing)
tools::PadFilter s_Filter(tools::PAD_ORDER_LAG, [](tools::Pad* pad) {
    s_Pad = *pad;
});

tools::Task s_Task([] {
    static u32 s_Held = 0;
    static bool s_IsShown = false;
    if (!CanChoose()) {
        if (s_IsShown) {
            WatchBattle(-1);
        }
        s_IsShown = false;
        gPortSpectate.choice = HOST;  // (the next room begins with the host)
        gPortSpectate.request = -1;
        portSpectateFreeReset();
        s_Held = 0;
        return;
    }
    s_IsShown = true;
    const int request = gPortSpectate.request;
    if (request >= 0) {
        int choices[PORT_SPECTATE_CHOICES];
        const int count = portSpectateChoices(choices);
        gPortSpectate.request = -1;
        if (request < count) {
            portSpectateChoose(choices[request]);
        }
    }
    if (gPortSpectate.choice > HOST && !portStateSyncSpectatable(gPortSpectate.choice)) {
        portSpectateChoose(HOST);  // he has left, or watches now
    }
    const u32 held = s_Pad.hold & (hid::PAD_L | hid::PAD_R), pressed = held & ~s_Held;
    s_Held = held;
    if (!portSpectateOn()) {
        return;
    }
    if (pressed != 0) {
        portSpectateStep((pressed & hid::PAD_R) != 0 ? 1 : -1);
    }
    const int choice = gPortSpectate.choice;
    if (choice == FREE) {
        MoveFree(s_Pad, s_Eye, s_At);
        return;
    }
    // His battle, if he fights for himself, is shown beside the picture.
    WatchBattle(choice > HOST && CanWatchBattle(choice - 1) ? choice - 1 : -1);
    std::string map;
    math::Vec3 place;
    if (!FindPlace(choice, &map, &place)) {
        return;
    }
    if (map != GetMapName()) {
        GoAfter(choice == HOST || GetCharacter(choice - 1) != 0 ? 0 : choice - 1);
    } else if (IsWatchingAway()) {
        tools::GetMario()->setPos(place.get_x(), place.get_y(), place.get_z());
    }
});

/** The name of whoever is followed in gold: in one room with the host the picture hardly changes. */
hud::Painter s_Painter([](hud::Canvas& canvas) {
    const int choice = gPortSpectate.choice;
    std::string map;
    math::Vec3 place;
    hud::Point point;
    if (!portSpectateOn() || choice == FREE || portSpectateCount() < 3 || paper_cut::IsPageOpen() || !FindPlace(choice, &map, &place) || map != GetMapName() ||
        !hud::Project(place + math::Vec3(0.0f, choice == HOST ? NAME_HEIGHT : PARTNER_NAME_HEIGHT, 0.0f), &point)) {
        return;
    }
    hud::TextStyle style;
    style.size = 30.0f;
    style.color = GOLD;
    style.align = hud::ALIGN_CENTER;
    style.outline = hud::INK;
    canvas.text(point.x, point.y - style.size * 2.0f, GetShownName(choice - 1), style);
});

}  // namespace

bool IsWatchingAway() {
    if (!CanChoose() || gPortSpectate.choice == HOST || !IsOnField()) {
        return false;
    }
    std::string map;
    math::Vec3 place;
    return gPortSpectate.choice == FREE || (FindPlace(gPortSpectate.choice, &map, &place) && map == GetMapName());
}

bool FollowsHost() { return !CanChoose() || gPortSpectate.choice == HOST; }

void TurnWatchersView(::gfx::cam::View* view) {
    s_Eye = math::Vec3(view->m_Eye);
    s_At = math::Vec3(view->m_At);
    const auto& free = gPortSpectate.free;
    if (gPortSpectate.choice != FREE) {
        return;
    }
    const math::Vec3 at = s_At + math::Vec3(free.x, 0.0f, free.z), from = s_Eye - s_At;
    const f32 c = cosf(free.yaw), s = sinf(free.yaw);
    view->m_At = at;
    view->m_Eye = at + math::Vec3(from.get_x() * c + from.get_z() * s, from.get_y(), -from.get_x() * s + from.get_z() * c) * free.zoom;
    view->calcLookAt(true);
}

}  // namespace online
}  // namespace pce

using namespace pce::online;

extern "C" {

int portStateSyncWatcher(void) { return GetRoom().isInRoom() && GetCharacter(GetRoom().getSeat()) == WATCHER ? 1 : 0; }

int portSpectateOn(void) { return CanChoose() && IsOnField() && GetWatchedScene() < 0 ? 1 : 0; }

int portStateSyncSpectatable(int player) {
    std::string map;
    math::Vec3 place;
    return player >= 1 && player <= MAX_PLAYERS && player - 1 != GetRoom().getSeat() && GetRoom().getPlayer(player - 1).isHere &&
                   GetCharacter(player - 1) != WATCHER && (player == HOST || FindPlace(player, &map, &place))
               ? 1
               : 0;
}

}  // extern "C"
