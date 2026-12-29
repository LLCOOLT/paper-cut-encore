// Pings: a paper arrow over a place, which every player of the room sees who is in the same map. Hold the right stick's
// click, aim with the stick, let go. A quick press marks the nearest enemy, and the arrow goes with it.
// In a battle fought together the click points at one enemy after another (battle.cpp).
#include <math.h>
#include <stdio.h>

#include "coop/coop.h"
#include "hud/hud.h"
#include "hud/under.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/option_prompt.h"
#include "online.h"
#include "port/ping.h"
#include "tool_kit/tools.h"
#include "wld/cam/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

const f32 REACH = 14.0f;      // how far from Mario one can point, in the field's units
const f32 AIM_SPEED = 0.35f;  // a frame, with the stick all the way
const double SHOW_SECONDS = 5.0;
const double QUICK_SECONDS = 0.35;
const f32 ENEMY_HEIGHT = 3.0f;
const double PROMPT_SECONDS = 4.0;  // the way to the pings' options stays this long after one's own
const double PAUSE_SECONDS = 0.5;  // between two of one player

struct Ping {
    std::string map;
    math::Vec3 place;
    double at = -100.0;
    std::string enemy;  // whom it goes with
};
Ping s_Pings[MAX_PLAYERS];
bool s_IsAiming = false;
int s_AimedFor = 0;            // frames
const int AIM_SHOWN = 8;       // a short press only places one
double s_PromptUntil = -1.0;
f32 s_AimX = 0.0f, s_AimZ = 0.0f;
double s_AimedAt = 0.0;

// (in a room, and also with several players at this computer: players 2 to 4 have theirs in coop/player_card.cpp)
bool IsOn() { return (IsTogether() || coop::GetPlayerCount() > 1) && portPingsOn() != 0; }

int GetOwnSeat() { return GetRoom().isInRoom() ? GetRoom().getSeat() : 0; }

math::Vec3 GetAim() {
    const math::Vec3 from = tools::GetMario()->m_Position;
    // As high as Mario stands: what lies at another height is met by its shadow, so to speak.
    return math::Vec3(from.get_x() + s_AimX, from.get_y(), from.get_z() + s_AimZ);
}

/** Over the enemy of this name; false: there is none that is seen here. */
bool GetEnemyPlace(const std::string& name, math::Vec3* place) {
    if (name.empty() || wld::fld::npc::g_Manager == nullptr) {
        return false;
    }
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        if (name == chr.m_Name && chr.isVisible()) {
            *place = math::Vec3(chr.m_Position.get_x(), chr.m_Position.get_y() + ENEMY_HEIGHT, chr.m_Position.get_z());
            return true;
        }
    }
    return false;
}

/** The name of the nearest enemy that one can point at, or "". */
std::string FindEnemy() {
    const math::Vec3 from = tools::GetMario()->m_Position;
    std::string found;
    f32 best = REACH;
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        const f32 distance = (chr.m_Position - from).Length();
        if (static_cast<wld::fld::npc::Npc&>(chr).m_IsEnemy && chr.isVisible() && distance < best) {
            best = distance;
            found = chr.m_Name;
        }
    }
    return found;
}

bool Send(const math::Vec3& place, const std::string& enemy) {
    if (!IsOn() || !tools::IsFieldFree()) {
        return false;
    }
    Ping& own = s_Pings[GetOwnSeat()];
    if (GetTime() - own.at < PAUSE_SECONDS) {
        return false;
    }
    own.map = GetMapName();
    own.place = place;
    own.at = GetTime();
    own.enemy = enemy;
    Writer writer;
    writer.text(own.map).put<f32>(own.place.get_x()).put<f32>(own.place.get_y()).put<f32>(own.place.get_z()).text(enemy);
    if (GetRoom().isInRoom()) {
        GetRoom().send(MESSAGE_PING, writer.bytes, EVERYONE, true);
    }
    s_PromptUntil = own.at + PROMPT_SECONDS;
    return true;
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    Ping ping;
    ping.map = reader.text();
    const f32 x = reader.get<f32>(), y = reader.get<f32>(), z = reader.get<f32>();
    ping.enemy = reader.text();
    ping.at = GetTime();
    if (!reader.isGood || !isfinite(x) || !isfinite(y) || !isfinite(z) ||
        ping.at - s_Pings[message.from].at < PAUSE_SECONDS * 0.5) {
        return;
    }
    ping.place = math::Vec3(x, y, z);
    s_Pings[message.from] = ping;
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_PING, Take);
        return true;
    }();
    (void)s_IsListening;
    if (!IsOn() || !tools::IsFieldFree()) {
        s_IsAiming = false;
        return;
    }
    const Controls& controls = GetControls();
    if (controls.isPingPressed) {
        s_IsAiming = true;
        s_AimedAt = GetTime();
        s_AimedFor = 0;
        s_AimX = s_AimZ = 0.0f;
    }
    if (!s_IsAiming) {
        return;
    }
    if (portPouShowing() != 0) {
        s_IsAiming = false;  // (dropped: none is placed)
        return;
    }
    s_AimedFor++;
    KeepRightStick();
    const math::Vec3 right = wld::cam::GetDirRight();
    // Away from the camera is a quarter turn from its right.
    s_AimX += (right.get_x() * controls.rightX + right.get_z() * controls.rightY) * AIM_SPEED;
    s_AimZ += (right.get_z() * controls.rightX - right.get_x() * controls.rightY) * AIM_SPEED;
    const f32 distance = sqrtf(s_AimX * s_AimX + s_AimZ * s_AimZ);
    if (distance > REACH) {
        s_AimX *= REACH / distance;
        s_AimZ *= REACH / distance;
    }
    if (!controls.isPingHeld) {
        s_IsAiming = false;
        math::Vec3 place;
        const std::string enemy = GetTime() - s_AimedAt < QUICK_SECONDS ? FindEnemy() : "";
        Send(GetEnemyPlace(enemy, &place) ? place : GetAim(), enemy);
    }
});

}  // namespace

bool PlacePing(const math::Vec3& place) { return Send(place, ""); }

void DrawArrow(hud::Canvas& canvas, f32 x, f32 y, hud::Color color) {
    // The arrow of the game's own hints, in the player's colour; its point is at (125, 190) of 250.
    char name[64];
    snprintf(name, sizeof(name), "tutorial/Tutorial_Arrow/Arrow_Down#%06x", color >> 8);
    const f32 size = 150.0f;
    canvas.picture(x - size * 0.5f, y - size * 0.76f, size, size, name, 0xffffff00u | (color & 0xff));
}

void DrawPlayersArrow(hud::Canvas& canvas, hud::Point point, f32 age, int seat) {
    // Outside of the picture it stands at its edge, on the side where the place is.
    point.x = fminf(fmaxf(point.x, 40.0f), hud::WIDTH - 40.0f);
    point.y = fminf(fmaxf(point.y, 130.0f), hud::HEIGHT - 20.0f);
    const f32 hop = fabsf(sinf(age * 5.0f)) * 18.0f;
    DrawArrow(canvas, point.x, point.y - hop, GetSeatColor(seat));
    hud::TextStyle style;
    style.size = 24.0f;
    style.align = hud::ALIGN_CENTER;
    style.outline = hud::INK;
    canvas.text(point.x, point.y - hop - 112.0f, GetShownName(seat), style);
}

namespace {

hud::UnderPainter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsFieldCovered()) {
        return;
    }
    if (!IsOn() || tools::IsInBattle() || tools::GetMario() == nullptr) {
        return;
    }
    hud::Point point;
    if (s_IsAiming && hud::Project(GetAim(), &point)) {
        DrawArrow(canvas, point.x, point.y, (GetSeatColor(GetOwnSeat()) & ~0xffu) | 0xa0);
    }
    const std::string map = GetMapName();
    const double now = GetTime();
    if ((s_IsAiming && s_AimedFor > AIM_SHOWN) || now < s_PromptUntil) {
        pce::paper_cut::ShowOptionPrompt("pings", -portUiSafeHalfWidth() + 20.0f, portUiSafeBottom() + 20.0f + pce::paper_cut::GetPromptHeight(), false);
    }
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        Ping& ping = s_Pings[seat];
        GetEnemyPlace(ping.enemy, &ping.place);
        const f32 age = static_cast<f32>(now - ping.at);
        if (age > SHOW_SECONDS || ping.map != map || !hud::Project(ping.place, &point)) {
            continue;
        }
        DrawPlayersArrow(canvas, point, age, seat);
    }
});

}  // namespace
}  // namespace online
}  // namespace pce
