// 3D perspective-foreshortened footprints left flat on the floor behind Mario as he explores.
#include <math.h>

#include <algorithm>
#include <deque>
#include <string>

#include "encore/features.h"
#include "floor.h"
#include "hud/hud.h"
#include "pouch/pouch.h"

using namespace explore_aids;
using namespace pce::hud;

namespace {

const size_t MAX_PRINTS = 48;
const f32 STEP_DISTANCE = 2.4f;
const f32 LATERAL_OFFSET = 0.48f;
const f32 DEPTH = 8.0f;

struct Footprint {
    math::Vec3 pos;
    f32 yawRad;
    bool rightFoot;
};

std::deque<Footprint> s_Prints;
std::string s_Room;
math::Vec3 s_LastStamp;
bool s_HasLast = false;
bool s_NextRight = false;

Updater s_TrackPrints([] {
    if (pce_GetOption("explore_aids.footprints") == 0) {
        s_Prints.clear();
        s_HasLast = false;
        return;
    }
    wld::fld::player::Player* mario = GetMario();
    if (mario == nullptr || pouch::g_PouchData == nullptr) {
        return;
    }
    if (s_Room != pouch::g_PouchData->mapName) {
        s_Room = pouch::g_PouchData->mapName;
        s_Prints.clear();
        s_HasLast = false;
    }
    if (!mario->isGrounded() || !mario->isVisible()) {
        return;
    }
    const math::Vec3 now = mario->m_Position;
    if (!s_HasLast) {
        s_LastStamp = now;
        s_HasLast = true;
        return;
    }
    const f32 dx = now.get_x() - s_LastStamp.get_x();
    const f32 dz = now.get_z() - s_LastStamp.get_z();
    const f32 distSq = dx * dx + dz * dz;
    if (distSq < STEP_DISTANCE * STEP_DISTANCE) {
        return;
    }
    f32 floorY = now.get_y();
    if (!FindFloor(now, DEPTH, &floorY)) {
        return;
    }
    const f32 yawRad = atan2f(dz, dx);
    const f32 side = s_NextRight ? LATERAL_OFFSET : -LATERAL_OFFSET;
    const math::Vec3 stamped(now.get_x() - sinf(yawRad) * side, floorY, now.get_z() + cosf(yawRad) * side);
    s_Prints.push_back({stamped, yawRad, s_NextRight});
    s_NextRight = !s_NextRight;
    s_LastStamp = now;
    while (s_Prints.size() > MAX_PRINTS) {
        s_Prints.pop_front();
    }
});

Painter s_DrawPrints([](Canvas& canvas) {
    if (pce_GetOption("explore_aids.footprints") == 0 || GetMario() == nullptr || s_Prints.empty()) {
        return;
    }
    const size_t total = s_Prints.size();
    for (size_t i = 0; i < total; i++) {
        const Footprint& fp = s_Prints[i];
        const f32 age = static_cast<f32>(total - i) / static_cast<f32>(MAX_PRINTS);
        const u32 alpha = static_cast<u32>(std::clamp((1.0f - age) * 145.0f, 18.0f, 145.0f));
        const Color fill = (fp.rightFoot ? 0xffe4a000u : 0xf4d49000u) | alpha;
        const Color edge = (0x3a281800u) | std::min<u32>(alpha + 24u, 190u);

        const f32 cf = cosf(fp.yawRad), sf = sinf(fp.yawRad);
        const math::Vec3 sole(fp.pos.get_x() + cf * 0.24f, fp.pos.get_y(), fp.pos.get_z() + sf * 0.24f);
        const math::Vec3 heel(fp.pos.get_x() - cf * 0.28f, fp.pos.get_y(), fp.pos.get_z() - sf * 0.28f);
        DrawFlatEllipse(canvas, sole, 0.34f, 0.24f, fp.yawRad, fill, edge, 1.5f);
        DrawFlatEllipse(canvas, heel, 0.20f, 0.18f, fp.yawRad, fill, edge, 1.2f);
    }
});

}  // namespace
