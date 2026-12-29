#pragma once
// Small helpers of the effect library: vectors of three floats, matrices, random numbers.

#include <arm_neon.h>
#include <math.h>
#include <string.h>

#include "types.h"

namespace nn {
namespace vfx {
namespace detail {

const f32 Pi = 3.14159265f;
const f32 RadiansPerDegree = Pi / 180.0f;

struct Vec3 {
    f32 x, y, z;
};
struct Vec4 {
    f32 x, y, z, w;
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(const Vec3& a, f32 b) { return {a.x * b, a.y * b, a.z * b}; }
inline Vec3 Multiply(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline f32 Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline f32 Length(const Vec3& a) { return sqrtf(Dot(a, a)); }
inline Vec3 ToVec3(const f32* v) { return {v[0], v[1], v[2]}; }
inline Vec3 ToVec3(const Vec4& v) { return {v.x, v.y, v.z}; }

inline Vec3 ToVec3(float32x4_t v) {
    f32 a[4];
    vst1q_f32(a, v);
    return {a[0], a[1], a[2]};
}
inline float32x4_t ToNeon(const Vec3& v, f32 w = 0.0f) {
    const f32 a[4] = {v.x, v.y, v.z, w};
    return vld1q_f32(a);
}

inline f32 Clamp(f32 value, f32 low, f32 high) { return value > low ? (value < high ? value : high) : low; }
inline s32 Clamp(s32 value, s32 low, s32 high) { return value > low ? (value < high ? value : high) : low; }

/** Axes and position as rows, for vectors on the left: the game's convention. */
struct Matrix {
    Vec3 axes[3];
    Vec3 position;

    static Matrix Identity() { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {0, 0, 0}}; }
    Vec3 Rotate(const Vec3& v) const { return axes[0] * v.x + axes[1] * v.y + axes[2] * v.z; }
    Vec3 Transform(const Vec3& v) const { return Rotate(v) + position; }
    /** A world vector along the axes: the inverse of Rotate for axes of length 1. */
    Vec3 RotateBack(const Vec3& v) const { return {Dot(v, axes[0]), Dot(v, axes[1]), Dot(v, axes[2])}; }
};

/** First `a`, then `b`. */
inline Matrix operator*(const Matrix& a, const Matrix& b) {
    return {{b.Rotate(a.axes[0]), b.Rotate(a.axes[1]), b.Rotate(a.axes[2])}, b.Transform(a.position)};
}

/** The axes with length 1; an axis without a length stays 0, as in the shaders. */
inline Matrix WithoutScale(Matrix m) {
    for (Vec3& axis : m.axes) {
        const f32 length = Length(axis);
        axis = length > 0.0f ? axis * (1.0f / length) : Vec3{0, 0, 0};
    }
    return m;
}

/** The rotation about x, then y, then z. */
inline Matrix MakeRotation(const Vec3& angle) {
    const f32 sx = sinf(angle.x), cx = cosf(angle.x), sy = sinf(angle.y), cy = cosf(angle.y);
    const f32 sz = sinf(angle.z), cz = cosf(angle.z);
    return {{{cy * cz, cy * sz, -sy},
             {sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy},
             {cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy}},
            {0, 0, 0}};
}

/** A generator whose numbers depend on nothing but its seed. */
class Random {
public:
    explicit Random(u32 seed = 0) : m_State(seed * 0x9e3779b9u + 0x7f4a7c15u) {}
    u32 GetBits() {
        m_State += 0x9e3779b9u;
        u32 x = m_State;
        x = (x ^ (x >> 16)) * 0x85ebca6bu;
        x = (x ^ (x >> 13)) * 0xc2b2ae35u;
        return x ^ (x >> 16);
    }
    /** From 0 up to, but not, 1. */
    f32 Get() { return static_cast<f32>(GetBits() >> 8) * (1.0f / 16777216.0f); }
    /** From -1 up to 1. */
    f32 GetSigned() { return Get() * 2.0f - 1.0f; }
    /** 1, less up to `percent` percent. */
    f32 GetReduced(f32 percent) { return 1.0f - Get() * percent * 0.01f; }
    Vec3 GetDirection() {
        const f32 y = GetSigned(), angle = Get() * 2.0f * Pi, r = sqrtf(1.0f - y * y);
        return {r * sinf(angle), y, r * cosf(angle)};
    }

private:
    u32 m_State;
};

}  // namespace detail
}  // namespace vfx
}  // namespace nn
