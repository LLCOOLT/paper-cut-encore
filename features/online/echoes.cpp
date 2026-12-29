// Paper echoes: faint silhouettes of players who walked through the room before. Now and then a few seconds of this
// player's walk are left for others in the same way, without a name. Fetching and sending are Paper Cut's own
// (port/echoes.h); the walk is recorded here, and the silhouettes are the player's own model, see-through (figures.cpp).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

#include "hud/hud.h"
#include "online.h"
#include "paper_cut/option_prompt.h"
#include "port/echoes.h"
#include "port/luigi.h"
#include "tool_kit/tools.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

const int EVERY_MS = 250;
const int LEAST_SAMPLES = 12, MOST_SAMPLES = 32;
const int SHOWN_AT_ONCE = MAX_ECHOES;
const f32 ECHO_OPACITY = 0.45f;
const f32 LEAST_WALK = 6.0f;   // who only stood leaves nothing

std::string s_Map;  // the one this visit is in
double s_VisitAt = 0.0, s_SampleAt = 0.0;
PortEcho s_Walk = {};
bool s_IsWalkSent = false;

/** Leaves the walk for others, once a visit. */
void Send(const std::string& map) {
    s_IsWalkSent = true;
    int length = 0;
    for (int i = 1; i < s_Walk.count; i++) {
        length += abs(s_Walk.s[i].x - s_Walk.s[i - 1].x) + abs(s_Walk.s[i].z - s_Walk.s[i - 1].z);
    }
    if (length < LEAST_WALK * RELAY_SCALE || !portEchoesMaySend()) {
        return;
    }
    snprintf(s_Walk.map, sizeof(s_Walk.map), "%s", GetRelayMap(map).c_str());
    s_Walk.every = EVERY_MS;
    s_Walk.hero = portPlayAs();
    portEchoesSend(&s_Walk);
}

void Record(const std::string& map) {
    const double now = GetTime();
    if (s_IsWalkSent || now < s_SampleAt || !portEchoesMaySend()) {
        return;
    }
    s_SampleAt = now + EVERY_MS / 1000.0;
    wld::fld::player::Player* const mario = tools::GetMario();
    PortEchoSample sample;
    sample.x = static_cast<short>(lroundf(mario->m_Position.get_x() * RELAY_SCALE));
    sample.y = static_cast<short>(lroundf(mario->m_Position.get_y() * RELAY_SCALE));
    sample.z = static_cast<short>(lroundf(mario->m_Position.get_z() * RELAY_SCALE));
    const f32 turn = fmodf(fmodf(mario->m_Direction.m_Dir, 360.0f) + 360.0f, 360.0f);
    sample.dir = static_cast<unsigned char>(static_cast<int>(turn / 10.0f) % 36);
    sample.pose = PORT_ECHO_POSE_STAND;
    if (s_Walk.count > 0) {
        const PortEchoSample& last = s_Walk.s[s_Walk.count - 1];
        const bool isMoving = abs(sample.x - last.x) + abs(sample.z - last.z) > 3;
        sample.pose = sample.y - last.y > 4   ? PORT_ECHO_POSE_JUMP
                      : sample.y - last.y < -4 ? PORT_ECHO_POSE_FALL
                      : isMoving               ? PORT_ECHO_POSE_WALK
                                               : PORT_ECHO_POSE_STAND;
    }
    s_Walk.s[s_Walk.count++] = sample;
    if (s_Walk.count >= MOST_SAMPLES) {
        Send(map);
    }
}

void Show();

tools::Task s_Task([] {
    Show();
    const std::string map = tools::IsLoadingMap() ? "" : GetMapName();
    if (!portEchoesOn()) {
        s_Map.clear();
        return;
    }
    if (map != s_Map) {
        if (!s_IsWalkSent && s_Walk.count >= LEAST_SAMPLES && !s_Map.empty()) {
            Send(s_Map);
        }
        s_Map = map;
        s_VisitAt = GetTime();
        s_Walk = PortEcho();
        s_IsWalkSent = false;
    }
    if (GetRelayArea(map).empty() || !tools::IsFieldFree()) {
        return;
    }
    portEchoesWant(GetRelayMap(map).c_str());
    Record(map);
});

}  // namespace

bool ReadPoseWalk(int pose, Walk* walk) {
    if (!ReadOwnWalk(walk)) {
        return false;
    }
    // The model of who is played here; the motions have the game's own names.
    walk->motion = pose == PORT_ECHO_POSE_WALK                                 ? "\u6b69\u304f"
                  : pose == PORT_ECHO_POSE_RUN                                ? "\u8d70\u308b"
                  : pose == PORT_ECHO_POSE_JUMP || pose == PORT_ECHO_POSE_FALL ? "\u30b8\u30e3\u30f3\u30d7"
                                                                              : "\u5f85\u6a5f";
    return true;
}

namespace {

/** Shows walker `i` where an echo is: whoever walked there, see-through. */
bool ShowEcho(int i, const math::Vec3& place, f32 turn, int pose, int hero, f32 strength) {
    Walk walk;
    if (!ReadPoseWalk(pose, &walk)) {
        return false;
    }
    walk.hero = static_cast<u8>(hero);  // (0 to 15 by its reader)
    walk.turn = turn;
    walk.place = place;
    return ShowWalker(MAX_WALKERS + i, walk, ECHO_OPACITY * std::clamp(strength, 0.0f, 1.0f));
}

const f32 MEET_NEAR = 6.0f;    // Mario stands beside it
const f32 MEET_STRENGTH = 0.5f;  // it is well there

/** The way to the echoes' options, over the head of the one that Mario meets. */
void ShowPrompt(const math::Vec3& place) {
    hud::Point point;
    if (portPouShowing() == 0 && hud::Project(math::Vec3(place.get_x(), place.get_y() + 5.2f, place.get_z()), &point)) {
        const f32 unit = 480.0f / hud::HEIGHT;  // of port/ui_kit.h
        paper_cut::ShowOptionPrompt("echoes", (point.x - hud::WIDTH * 0.5f) * unit,
                                    (hud::HEIGHT * 0.5f - point.y) * unit + paper_cut::GetPromptHeight() + 4.0f, true);
    }
}

/** The echoes of this moment. */
void Show() {
    int shown = 0;
    const wld::fld::player::Player* const mario = tools::IsFieldFree() ? tools::GetMario() : nullptr;
    math::Vec3 nearest;
    f32 nearestDistance = MEET_NEAR;
    const double time = GetTime() - s_VisitAt;
    if (portEchoesOn() && !s_Map.empty() && !tools::IsInBattle() && !tools::IsLoadingMap() && time >= 3.0) {
        const std::string map = GetRelayMap(s_Map);
        PortEcho echo;
        for (int i = 0; shown < SHOWN_AT_ONCE && portEchoesGet(map.c_str(), i, &echo); i++) {
            // One after the other, each a few seconds behind the last, and again after a while.
            const double length = echo.every / 1000.0 * (echo.count - 1), round = length + 20.0;
            const double at = fmod(time - 3.0 - 7.0 * i + 1000.0 * round, round);
            if (at < 0.0 || at >= length) {
                continue;
            }
            const double position = at * 1000.0 / echo.every;
            const int index = static_cast<int>(position);
            const PortEchoSample &a = echo.s[index], &b = echo.s[std::min(index + 1, echo.count - 1)];
            const f32 part = static_cast<f32>(position - index);
            const auto mix = [part](int from, int to) { return (from + (to - from) * part) / RELAY_SCALE; };
            const f32 strength = static_cast<f32>(fmin(1.0, fmin(at, length - at)));
            const math::Vec3 place(mix(a.x, b.x), mix(a.y, b.y), mix(a.z, b.z));
            if (ShowEcho(shown, place, a.dir * 10.0f, a.pose & ~PORT_ECHO_POSE_BACK, echo.hero, strength)) {
                shown++;
                const f32 distance = mario != nullptr ? (place - mario->m_Position).Length() : MEET_NEAR;
                if (strength >= MEET_STRENGTH && distance < nearestDistance) {
                    nearest = place;
                    nearestDistance = distance;
                }
            }
        }
    }
    if (nearestDistance < MEET_NEAR) {
        ShowPrompt(nearest);
    }
    for (int i = shown; i < SHOWN_AT_ONCE; i++) {
        HideWalker(MAX_WALKERS + i);
    }
}

}  // namespace
}  // namespace online
}  // namespace pce
