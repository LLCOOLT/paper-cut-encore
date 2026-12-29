#include "floor.h"

#include <math.h>

#include <vector>

#include "collision/manager.h"
#include "collision/mesh/mesh_data.h"
#include "framework/kit.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "wld/fld/manager.h"
#include "wld/fld/state.h"

using namespace pce::hud;

namespace explore_aids {

namespace {

const s32 SIDES = 24;
const f32 LIFT = 0.1f;  // over the floor

math::Vec3 OnRing(const math::Vec3& middle, f32 radius, f32 turn) {
    const f32 angle = turn * 6.2831853f;
    return math::Vec3(middle.get_x() + sinf(angle) * radius, middle.get_y() + LIFT, middle.get_z() - cosf(angle) * radius);
}

}  // namespace

wld::fld::player::Player* GetMario() {
    if (!IsInGame() || wld::fld::g_Manager->isBattle() || g_CollisionScene == nullptr) {
        return nullptr;
    }
    const wld::fld::StateManager* states = wld::fld::g_Manager->m_StateManager;
    if (states == nullptr || states->m_Current == nullptr || states->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN) {
        return nullptr;
    }
    return pce::features::GetPlayer();
}

bool FindFloor(const math::Vec3& place, f32 depth, f32* height) {
    const CollisionSegment segment(math::Vec3(place.get_x(), place.get_y() + 1.0f, place.get_z()),
                                   math::Vec3(place.get_x(), place.get_y() - depth, place.get_z()));
    CollisionResult result;
    if (!g_CollisionScene->checkSegment(&result, segment, nullptr, 0)) {
        return false;
    }
    *height = result.m_Hit.m_Pos.get_y();
    return true;
}

void DrawRing(Canvas& canvas, const math::Vec3& middle, f32 radius, f32 share, f32 width, Color color) {
    const s32 sides = static_cast<s32>(ceilf(share * SIDES));
    for (s32 i = 0; i < sides; i++) {
        DrawLine(canvas, OnRing(middle, radius, static_cast<f32>(i) / SIDES),
                 OnRing(middle, radius, static_cast<f32>(i + 1) / SIDES), width, color);
    }
}

void DrawDot(Canvas& canvas, const math::Vec3& middle, f32 radius, Color fill, Color border) {
    std::vector<Point> points(SIDES);
    for (s32 i = 0; i < SIDES; i++) {
        if (!Project(OnRing(middle, radius, static_cast<f32>(i) / SIDES), &points[i])) {
            return;
        }
    }
    canvas.polygon(points, fill, border, 3.0f);
}

void DrawFlatEllipse(Canvas& canvas, const math::Vec3& middle, f32 radiusFwd, f32 radiusSide, f32 yawRad,
                     Color fill, Color border, f32 borderWidth) {
    const s32 SEG = 12;
    const f32 cf = cosf(yawRad), sf = sinf(yawRad);
    std::vector<Point> points(SEG);
    for (s32 i = 0; i < SEG; i++) {
        const f32 a = static_cast<f32>(i) / SEG * 6.2831853f;
        const f32 lf = cosf(a) * radiusFwd;
        const f32 ls = sinf(a) * radiusSide;
        const math::Vec3 pt(middle.get_x() + lf * cf - ls * sf, middle.get_y() + LIFT,
                            middle.get_z() + lf * sf + ls * cf);
        if (!Project(pt, &points[i])) {
            return;
        }
    }
    canvas.polygon(points, fill, border, borderWidth);
}

void DrawFloorChevron(Canvas& canvas, const math::Vec3& middle, f32 size, f32 yawRad, f32 width, Color color) {
    const f32 cf = cosf(yawRad), sf = sinf(yawRad);
    const auto pt = [&](f32 lf, f32 ls) {
        return math::Vec3(middle.get_x() + lf * cf - ls * sf, middle.get_y() + LIFT, middle.get_z() + lf * sf + ls * cf);
    };
    const math::Vec3 tip = pt(size * 0.7f, 0.0f);
    const math::Vec3 left = pt(-size * 0.45f, -size * 0.55f);
    const math::Vec3 right = pt(-size * 0.45f, size * 0.55f);
    DrawLine(canvas, left, tip, width, color);
    DrawLine(canvas, right, tip, width, color);
}

void DrawLine(Canvas& canvas, const math::Vec3& from, const math::Vec3& to, f32 width, Color color) {
    Point a, b;
    if (Project(from, &a) && Project(to, &b)) {
        canvas.line(a, b, width, color);
    }
}

}  // namespace explore_aids
