// The landing marker, and the guides for the partners' moves.
#include <math.h>

#include <algorithm>

#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "floor.h"
#include "framework/kit.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "port/explore_aids.h"
#include "pouch/pouch.h"
#include "wld/chr/hit_part.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/state.h"

using namespace explore_aids;
using namespace pce::hud;
using wld::fld::party::Party;
using wld::fld::player::Player;

namespace {

const f32 DEPTH = 100.0f;

// ---------------------------------------------------------------------------------------------------------------------
// Landing marker
// ---------------------------------------------------------------------------------------------------------------------

// Lower than this Mario's own shadow says it. He is about 4 high.
const f32 LANDING_HEIGHT = 1.4f;
const f32 LANDING_FADE = 1.0f;  // full so much higher

Painter s_Landing([](Canvas& canvas) {
    Player* mario = portLandingMarkerOn() ? GetMario() : nullptr;
    if (mario == nullptr || mario->isGrounded() || !mario->isVisible()) {
        return;
    }
    f32 floor;
    if (!FindFloor(mario->m_Position, DEPTH, &floor)) {
        return;
    }
    const f32 height = mario->m_Position.get_y() - floor;
    if (height < LANDING_HEIGHT) {
        return;
    }
    // Paper Cut's dot of paper with an ink edge on a soft shadow; it breathes a little, and it comes with the height.
    const math::Vec3 spot(mario->m_Position.get_x(), floor, mario->m_Position.get_z());
    const f32 opacity = std::min((height - LANDING_HEIGHT) / LANDING_FADE, 1.0f);
    const auto with = [opacity](u32 color, f32 share) { return (color & ~0xffu) | static_cast<u32>(opacity * share * 255.0f); };
    static s32 s_Frames = 0;
    const f32 radius = 0.85f * (1.0f + 0.06f * sinf(static_cast<f32>(s_Frames++) * 0.15f));
    DrawDot(canvas, spot, radius + 0.35f, with(0x100c0800, 0.2f), 0);
    DrawDot(canvas, spot, radius, with(PAPER, 0.95f), with(INK, 0.9f));
    DrawDot(canvas, spot, radius * 0.26f, with(INK, 0.55f), 0);
});

// ---------------------------------------------------------------------------------------------------------------------
// Partner aids
// ---------------------------------------------------------------------------------------------------------------------

// The partners' moves are run by the game's scripts, which tell no lengths; these are the scripts' own.
const f32 SHELL_DISTANCE = 15.0f;  // of Koops's shell (party_nokotaro)
// Bobbery's fuse (party_barrel): it burns while Mario holds him over his head, at least to LIT, and goes off at the bang.
const f32 SECOND = 60.0f;  // in 60ths
const f32 FUSE_LIT = 1.0f * SECOND, FUSE_BANG = 3.5f * SECOND;
const f32 FUSE_THROW = 0.2f * SECOND;  // it stands still while he is thrown
f32 s_Fuse = 0.0f;        // how far it has burnt in Mario's hands
f32 s_FuseFrames = FUSE_BANG;  // of his walk to the bang
const f32 FLUTTER_FRAMES = 60.0f;  // YoshiFlying::update

f32 s_MoveFrames;          // how long the partner's move goes on
math::Vec3 s_MoveStart;    // where it began
u32 s_Move;                // its ACTION_*
bool s_IsLifted = false;   // Bobbery is over Mario's head

/** Follows the move that is under way; for all partners. */
pce::features::EachFrame s_Frame([] {
    Player* mario = portPartnerAidsOn() ? GetMario() : nullptr;
    const Party* party = mario != nullptr ? wld::fld::g_Manager->m_PartyManager->m_Following : nullptr;
    if (mario != nullptr && mario->isBarrelLift()) {
        s_Fuse = s_IsLifted ? s_Fuse + pouch::g_PouchData->fieldTimeStep : 0.0f;
        s_IsLifted = true;
    } else {
        s_IsLifted = false;
    }
    u32 move = 0;
    if (party != nullptr) {
        using namespace wld::fld::player;
        move = mario->m_Flags->action & (ACTION_KOURA_ATTACK | ACTION_BARREL_MOVE);
    }
    if (move == 0) {
        s_Move = 0;
        return;
    }
    if (move != s_Move) {
        s_Move = move;
        s_MoveFrames = 0.0f;
        s_MoveStart = party->m_Position;
        s_FuseFrames = std::max(FUSE_BANG - std::max(s_Fuse, FUSE_LIT), 1.0f) + FUSE_THROW;
        return;
    }
    s_MoveFrames += pouch::g_PouchData->fieldTimeStep;
});

/** A ring under `place` that runs out with `share`. */
void DrawTime(Canvas& canvas, const math::Vec3& place, f32 radius, f32 share) {
    f32 floor;
    if (!FindFloor(place, DEPTH, &floor)) {
        return;
    }
    const math::Vec3 middle(place.get_x(), floor, place.get_z());
    DrawRing(canvas, middle, radius, 1.0f, 3.0f, 0xffffff70);
    DrawRing(canvas, middle, radius, std::min(std::max(share, 0.0f), 1.0f), 8.0f, share < 0.25f ? RED : YELLOW);
}

/** The shell's way: a line on the floor from where it left to where it can get, as far as no wall is in between. */
void DrawShell(Canvas& canvas, const Party* party) {
    const math::Vec3 way = party->m_Position - s_MoveStart;
    const f32 length = sqrtf(way.get_x() * way.get_x() + way.get_z() * way.get_z());
    f32 floor;
    if (FindFloor(party->m_Position, DEPTH, &floor)) {
        DrawRing(canvas, math::Vec3(party->m_Position.get_x(), floor, party->m_Position.get_z()), 1.4f, 1.0f, 5.0f, YELLOW);
    }
    if (length < 0.5f) {
        return;
    }
    const f32 dx = way.get_x() / length, dz = way.get_z() / length;
    math::Vec3 last = s_MoveStart;
    for (f32 at = 1.0f; at <= SHELL_DISTANCE; at += 1.0f) {
        const math::Vec3 next(s_MoveStart.get_x() + dx * at, party->m_Position.get_y() + 0.5f, s_MoveStart.get_z() + dz * at);
        const math::Vec3 before(next.get_x() - dx, next.get_y(), next.get_z() - dz);
        CollisionResult wall;
        if (g_CollisionScene->checkSegment(&wall, CollisionSegment(before, next), nullptr, 0) || !FindFloor(next, DEPTH, &floor)) {
            break;
        }
        const math::Vec3 place(next.get_x(), floor + 0.1f, next.get_z());
        if (at > 1.0f) {
            DrawLine(canvas, last, place, 5.0f, 0xffe048b0);
            if (static_cast<s32>(at) % 3 == 0) {
                DrawFloorChevron(canvas, place, 0.95f, atan2f(dz, dx), 3.5f, YELLOW);
            }
        }
        last = place;
    }
    DrawDot(canvas, last, 0.7f, YELLOW, INK);
}

/** The box in which the gust moves things, as the game itself looks (Manager::isInCloudWind): it grows as she blows. */
void DrawGust(Canvas& canvas, const Player* mario, const Party* party) {
    const auto* manager = wld::fld::g_Manager->m_PartyManager;
    const collision::hit::ShapeObj* wind = wld::chr::FindPart(party->m_HitShape, "wind_hit");
    f32 floor;
    if (wind == nullptr || wind->m_ShapeKind != collision::hit::SHAPE_KIND_YAOBB || !FindFloor(mario->m_Position, DEPTH, &floor)) {
        return;
    }
    const f32 power = std::min(manager->m_CloudWindTime / manager->m_CloudWindTimeMax * 0.8f + 0.2f, manager->m_CloudWindPowerMax);
    const auto& box = wind->GetShape<collision::shape::YAOBB>();
    const math::Vec3 offset = box.GetCenter();
    const f32 x = mario->m_Position.get_x() + offset.get_x() * power, z = mario->m_Position.get_z() + offset.get_z();
    const f32 width = box.extent.get_x() * power, depth = box.extent.get_z();
    const math::Vec3 corners[] = {math::Vec3(x - width, floor + 0.1f, z - depth), math::Vec3(x + width, floor + 0.1f, z - depth),
                                  math::Vec3(x + width, floor + 0.1f, z + depth), math::Vec3(x - width, floor + 0.1f, z + depth)};
    for (s32 i = 0; i < 4; i++) {
        DrawLine(canvas, corners[i], corners[(i + 1) % 4], 5.0f, BLUE);
    }
}

Painter s_PartnerAids([](Canvas& canvas) {
    Player* mario = portPartnerAidsOn() ? GetMario() : nullptr;
    const Party* party = mario != nullptr ? wld::fld::g_Manager->m_PartyManager->m_Following : nullptr;
    if (party == nullptr) {
        return;
    }
    using namespace wld::fld::player;
    if (mario->getStateId() == STATE_YOSHI_FLYING) {
        const auto* flight = static_cast<const state::YoshiFlying*>(mario->getStateManager()->m_Current);
        DrawTime(canvas, mario->m_Position, 1.6f, 1.0f - flight->m_Time / FLUTTER_FRAMES);
    } else if (s_Move == ACTION_BARREL_MOVE) {
        DrawTime(canvas, party->m_Position, 2.2f, 1.0f - s_MoveFrames / s_FuseFrames);
    } else if (s_Move != 0) {
        DrawShell(canvas, party);
    } else if (mario->m_Flags->action & ACTION_CLOUDA_WIND) {
        DrawGust(canvas, mario, party);
    }
});

}  // namespace
