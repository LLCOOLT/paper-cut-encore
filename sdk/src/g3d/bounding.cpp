// nn::g3d's bounding volumes and the view volume they are tested against.

#include <math.h>

#include "layout.h"
#include "nn/g3d/g3d_ViewVolume.h"

namespace nn {
namespace g3d {

using namespace nn::util::neon;
using layout::Mtx43;
using layout::Vec3;

void Sphere::Transform(const Sphere& sphere, const Mtx43& mtx) {
    // The longest axis: the sphere has to hold under any scale.
    const float x = VectorLengthSquared(mtx._m.val[0]);
    const float y = VectorLengthSquared(mtx._m.val[1]);
    const float z = VectorLengthSquared(mtx._m.val[2]);
    const float longest = sqrtf(fmaxf(x, fmaxf(y, z)));
    radius = sphere.radius * longest;
    center._v = VectorTransform(sphere.center._v, mtx._m);
}

void Sphere::Merge(const Sphere& lhs, const Sphere& rhs) {
    const float32x4_t between = vsubq_f32(rhs.center._v, lhs.center._v);
    const float distance = VectorLength(between);
    if (distance + rhs.radius <= lhs.radius) {
        *this = lhs;
    } else if (distance + lhs.radius <= rhs.radius) {
        *this = rhs;
    } else {
        // Neither holds the other, so the distance is not 0.
        const float merged = (distance + lhs.radius + rhs.radius) * 0.5f;
        center._v = VectorLerp(lhs.center._v, rhs.center._v, (merged - lhs.radius) / distance);
        radius = merged;
    }
}

void Aabb::Merge(const Aabb& lhs, const Aabb& rhs) {
    min._v = vminq_f32(lhs.min._v, rhs.min._v);
    max._v = vmaxq_f32(lhs.max._v, rhs.max._v);
}

void Aabb::Set(const Vec3* points, int count) {
    float32x4_t low = points[0]._v;
    float32x4_t high = low;
    for (int i = 1; i < count; i++) {
        low = vminq_f32(low, points[i]._v);
        high = vmaxq_f32(high, points[i]._v);
    }
    min._v = low;
    max._v = high;
}

void Plane::Set(const Vec3& p0, const Vec3& p1, const Vec3& p2) {
    float lengthSquared;
    normal._v = VectorMaskW(VectorNormalize(
        &lengthSquared, VectorCross(vsubq_f32(p2._v, p0._v), vsubq_f32(p1._v, p0._v))));
    distance = -vget_lane_f32(VectorDot(normal._v, p0._v), 0);
}

namespace {

/** The eight corners in the world: per face the top left, then counterclockwise, as the game's own callers do it. */
void MakeCorners(Vec3 corners[8], const float nearSides[4], const float farSides[4], float zNear, float zFar,
                 const Mtx43& viewToWorld) {
    for (int face = 0; face < 2; face++) {
        const float* sides = face == 0 ? nearSides : farSides;  // top, bottom, left, right
        const float z = face == 0 ? -zNear : -zFar;
        const float xy[4][2] = {{sides[2], sides[0]}, {sides[2], sides[1]}, {sides[3], sides[1]}, {sides[3], sides[0]}};
        for (int i = 0; i < 4; i++) {
            corners[face * 4 + i]._v = VectorTransform(VectorSet(xy[i][0], xy[i][1], z), viewToWorld._m);
        }
    }
}

void SetVolume(ViewVolume* volume, const float nearSides[4], const float farSides[4], float zNear, float zFar,
               const Mtx43& viewToWorld) {
    Vec3 corners[8];
    MakeCorners(corners, nearSides, farSides, zNear, zFar, viewToWorld);
    Aabb box;
    box.Set(corners, 8);
    volume->SetBoxAndPlanes(box, corners);
}

}  // namespace

void ViewVolume::SetFrustum(float top, float bottom, float left, float right, float zNear, float zFar,
                            const Mtx43& viewToWorld) {
    const float grow = zFar / zNear;
    const float nearSides[4] = {top, bottom, left, right};
    const float farSides[4] = {top * grow, bottom * grow, left * grow, right * grow};
    SetVolume(this, nearSides, farSides, zNear, zFar, viewToWorld);
}

void ViewVolume::SetPerspective(float fovy, float aspect, float zNear, float zFar, const Mtx43& viewToWorld) {
    const float top = zNear * tanf(fovy * 0.5f);
    const float right = aspect * top;
    SetFrustum(top, -top, -right, right, zNear, zFar, viewToWorld);
}

void ViewVolume::SetOrtho(float top, float bottom, float left, float right, float zNear, float zFar,
                          const Mtx43& viewToWorld) {
    const float sides[4] = {top, bottom, left, right};
    SetVolume(this, sides, sides, zNear, zFar, viewToWorld);
}

// With the corners in that order the planes face outwards: what is further in front of one than its size is outside.

bool ViewVolume::TestIntersection(const Sphere& sphere) const {
    for (u64 i = 0; i < m_PlaneCount; i++) {
        const Plane& plane = m_Planes[i];
        if (vget_lane_f32(VectorDot(plane.normal._v, sphere.center._v), 0) + plane.distance > sphere.radius) {
            return false;
        }
    }
    return true;
}

bool ViewVolume::TestIntersection(const Aabb& aabb) const {
    // The volume's own box first: the planes alone let boxes through that lie across an edge's extension.
    const uint32x4_t apart = vorrq_u32(vcgtq_f32(aabb.min._v, m_Box.max._v), vcgtq_f32(m_Box.min._v, aabb.max._v));
    if ((vgetq_lane_u32(apart, 0) | vgetq_lane_u32(apart, 1) | vgetq_lane_u32(apart, 2)) != 0) {
        return false;
    }
    for (u64 i = 0; i < m_PlaneCount; i++) {
        const Plane& plane = m_Planes[i];
        // The corner furthest behind the plane.
        const float32x4_t corner =
            vbslq_f32(vcgtq_f32(plane.normal._v, vdupq_n_f32(0.0f)), aabb.min._v, aabb.max._v);
        if (vget_lane_f32(VectorDot(plane.normal._v, corner), 0) + plane.distance > 0.0f) {
            return false;
        }
    }
    return true;
}

}  // namespace g3d
}  // namespace nn
