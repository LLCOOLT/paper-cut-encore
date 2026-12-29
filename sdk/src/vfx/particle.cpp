// The movement and the look of one particle: the calculations of the effect files' own compute and vertex shaders
// (docs/EFFECTS.md, "Particles"), and the functions the game calls for the lights it hangs on particles.

#include "emitter.h"

namespace nn {
namespace vfx {
namespace detail {

namespace {

/** The place of an age in a loop, or in the particle's life: the shaders' time for keys. */
f32 GetKeyTime(const EmitterData& data, int track, f32 random, f32 life, f32 frame) {
    const f32 length = data.loopLength[track];
    if (length > 0.0f) {
        const f32 t = (random * data.loopRandom[track] * length + frame) / length;
        return t - floorf(t);
    }
    return life > 0.0f ? frame / life : 0.0f;
}

/** `|base|` to the power of `exponent`. */
f32 Power(f32 base, f32 exponent) { return powf(fabsf(base), exponent); }

Vec3 GetFieldValue(const FieldCurve& curve, const Vec3& constant, f32 age) {
    if (!curve.isEnabled || curve.keyCount <= 0) {
        return constant;
    }
    return InterpolateKeys(curve.keys, std::min<s32>(curve.keyCount, MaxKeys), age);
}

/** The sum of the four waves of the random field at time `t`. */
f32 GetWaves(const RandomFieldData& field, f32 t) {
    static const f32 Amplitudes[4] = {4.0f, 3.0f, 2.0f, 1.5f};
    static const f32 Periods[4] = {0.6f, 0.42f, 0.23f, 0.15f};
    const f32* amplitudes = field.usesCustomWaves ? field.waveAmplitudes : Amplitudes;
    const f32* periods = field.usesCustomWaves ? field.wavePeriods : Periods;
    f32 sum = 0.0f;
    for (int i = 0; i < 4; i++) {
        const f32 period = static_cast<f32>(field.period) * periods[i];
        if (period != 0.0f) {
            sum += sinf(t / period * 2.0f * Pi) * amplitudes[i];
        }
    }
    return sum;
}

Vec3 GetRandomFieldStep(const RandomFieldData& field, const EmitterData& data, const Vec4& random, f32 age, f32 time,
                        f32 rate) {
    f32 progress = age;
    if (field.usesAirResistance) {
        const f32 k = data.airResistance + data.airResistance * (rate - 1.0f) + 1.0f - rate;
        if (k != 1.0f) {
            progress = (1.0f - Power(k, age)) / (1.0f - k);
        }
    }
    const f32 period = static_cast<f32>(field.period);
    f32 start[3] = {period * random.x, period * random.y, period * random.z};
    f32 extra = 0.0f;
    if (field.hasPhase) {
        const f32 speed = period * field.phaseSpeed * 0.01f, spread = period * field.phaseRandom * 0.01f;
        const f32 offset[3] = {0.0f, period * 0.31415f, period * 0.92653f};
        const f32 randoms[3] = {random.x, random.y, random.z};
        for (int i = 0; i < 3; i++) {
            start[i] = speed * time + spread * 2.0f * (randoms[i] - 0.5f) + offset[i];
        }
        extra = rate * speed;
    }
    f32 step[3];
    for (int i = 0; i < 3; i++) {
        const f32 from = start[i] + progress;
        step[i] = GetWaves(field, from + rate + extra) - GetWaves(field, from);
        if (extra != 0.0f) {
            step[i] += GetWaves(field, start[i]) - GetWaves(field, start[i] + extra);
        }
        step[i] *= field.amplitude[i];
    }
    return {step[0], step[1], step[2]};
}

/** One corner of the noise: from 0 to 1, repeating every 32. */
f32 GetNoiseCorner(s32 x, s32 y, s32 z, int channel) {
    u32 h = static_cast<u32>(x & 31) | static_cast<u32>(y & 31) << 5 | static_cast<u32>(z & 31) << 10 |
            static_cast<u32>(channel) << 15;
    h *= 0x9e3779b1u;
    h = (h ^ (h >> 15)) * 0x85ebca77u;
    h ^= h >> 13;
    return static_cast<f32>(h & 0xffff) * (1.0f / 65535.0f);
}

/**
 * The library's noise texture, which is not in the files: ours is a repeating block of 32 x 32 x 32 random values, read
 * with linear filtering. `position` counts texels.
 */
Vec3 GetNoise(const Vec3& position) {
    const f32 p[3] = {position.x, position.y, position.z};
    s32 cell[3];
    f32 part[3];
    for (int i = 0; i < 3; i++) {
        const f32 wrapped = fmodf(fabsf(p[i]), 32.0f);
        const f32 whole = floorf(wrapped);
        cell[i] = wrapped < 32.0f ? static_cast<s32>(whole) : 0;
        part[i] = wrapped < 32.0f ? wrapped - whole : 0.0f;
    }
    f32 out[3];
    for (int channel = 0; channel < 3; channel++) {
        f32 sum = 0.0f;
        for (int corner = 0; corner < 8; corner++) {
            const int dx = corner & 1, dy = corner >> 1 & 1, dz = corner >> 2;
            const f32 weight = (dx ? part[0] : 1.0f - part[0]) * (dy ? part[1] : 1.0f - part[1]) *
                               (dz ? part[2] : 1.0f - part[2]);
            sum += weight * GetNoiseCorner(cell[0] + dx, cell[1] + dy, cell[2] + dz, channel);
        }
        out[channel] = sum;
    }
    return {out[0], out[1], out[2]};
}

/** The vector that `matrix` turns into `v`; 0 when there is no such vector. */
Vec3 SolveRotate(const Matrix& matrix, const Vec3& v) {
    const Vec3 &a = matrix.axes[0], &b = matrix.axes[1], &c = matrix.axes[2];
    const auto cross = [](const Vec3& u, const Vec3& w) {
        return Vec3{u.y * w.z - u.z * w.y, u.z * w.x - u.x * w.z, u.x * w.y - u.y * w.x};
    };
    const f32 determinant = Dot(a, cross(b, c));
    if (!(fabsf(determinant) > 1.0e-18f)) {
        return {0, 0, 0};
    }
    return Vec3{Dot(v, cross(b, c)), Dot(v, cross(c, a)), Dot(v, cross(a, b))} * (1.0f / determinant);
}

Vec3 GetCurlForce(const CurlFieldData& field, const Vec3& position, const Vec4& random, f32 time, const Matrix& matrix) {
    const f32 offset = field.hasRandomOffset ? random.x * field.offset : field.offset;
    const Vec3 at = field.isWorld ? matrix.Transform(position) : position;
    const Vec3 noise = GetNoise(at * field.scale + ToVec3(field.speed) * time + Vec3{offset, offset, offset});
    const Vec3 force = Multiply(noise - Vec3{0.5f, 0.5f, 0.5f}, ToVec3(field.influence));
    if (!field.isWorld) {
        return force;
    }
    return SolveRotate(matrix, force);
}

}  // namespace

Vec3 GetParticleScale(const EmitterData& data, const Vec4& scale, const Vec4& random, f32 life, f32 frame) {
    const f32 t = GetKeyTime(data, 4, random.x, life, frame);
    return Multiply(InterpolateKeys(data.scaleKeys, data.scaleKeyCount, t), {scale.x, scale.y, scale.z});
}

Vec3 GetKeyColor(const Key* keys, s32 count, u8 type, f32 random, f32 time) {
    if (type == KeyType_Random && count > 0) {
        const Key& key = keys[Clamp(static_cast<s32>(static_cast<f32>(count) * random), 0, count - 1)];
        return {key.x, key.y, key.z};
    }
    return InterpolateKeys(keys, count, time);
}

Vec4 GetParticleColor(const EmitterData& data, const Vec4& random, const Vec3& color, f32 alpha, f32 life, f32 frame) {
    Vec3 keyColor = {1, 1, 1};
    if (data.color0KeyCount > 0) {
        keyColor = GetKeyColor(data.color0Keys, data.color0KeyCount, data.color0Type, random.x,
                               GetKeyTime(data, 0, random.x, life, frame));
    }
    f32 keyAlpha = 1.0f;
    if (data.alpha0KeyCount > 0) {
        keyAlpha = InterpolateKeys(data.alpha0Keys, data.alpha0KeyCount, GetKeyTime(data, 1, random.x, life, frame)).x;
    }
    const Vec3 result = Multiply(keyColor, color) * data.colorScale;
    return {result.x, result.y, result.z, keyAlpha * alpha};
}

Vec3 GetParticleRotation(const EmitterData& data, const Vec4& rotation, const Vec4& random, f32 frame) {
    const f32 k = data.rotationResistance;
    const f32 progress = k != 1.0f ? (1.0f - Power(k, frame)) / (1.0f - k) : frame;
    // The random numbers behind each axis' speed, spread and direction.
    const f32 speedRandom[3] = {(random.x + random.y) * 0.5f, (random.y + random.z) * 0.5f, (random.x + random.z) * 0.5f};
    const f32 spread[3] = {random.x, random.y, random.z};
    const f32 side[3] = {random.y, random.z, random.x};
    const f32 initial[3] = {rotation.x, rotation.y, rotation.z};
    f32 out[3];
    for (int i = 0; i < 3; i++) {
        const f32 sign = data.flipsRotation[i] && side[i] >= 0.5f ? -1.0f : 1.0f;
        const f32 speed = data.rotationSpeed[i] + (speedRandom[i] - 0.5f) * 2.0f * data.rotationSpeedRandom[i];
        out[i] = sign * (speed * progress + initial[i]) + (spread[i] - 0.5f) * data.rotationRandom[i];
    }
    return {out[0], out[1], out[2]};
}

/** Keeps what a damaged file accelerates without end finite; intact files stay far below. */
static Vec3 Limit(const Vec3& v) {
    const auto limit = [](f32 value) { return value == value ? Clamp(value, -1.0e12f, 1.0e12f) : 0.0f; };
    return {limit(v.x), limit(v.y), limit(v.z)};
}

void MoveParticle(const EmitterFile& file, const Particles& particles, s32 index, f32 rate, f32 time, f32 gravityScale,
                  const Matrix& emitterMatrix) {
    const EmitterData& data = *file.data;
    const EmitterFields& fields = file.fields;
    Vec4& storedPosition = particles.position[index];
    Vec4& storedVelocity = particles.velocity[index];
    const Vec4& random = particles.random[index];
    const f32 life = storedPosition.w, age = time - storedVelocity.w;
    const f32 progress = life > 0.0f ? age / life : 0.0f;
    const f32 step = rate * particles.scale[index].w;
    const Vec3 start = ToVec3(storedPosition);
    Vec3 position = start + ToVec3(storedVelocity) * rate;
    Vec3 velocity = ToVec3(storedVelocity) * Power(data.airResistance, rate);

    // The matrix the particle's coordinates count from.
    Matrix matrix = emitterMatrix;
    if (data.followType != FollowType_All) {
        const Vec4 *x = &particles.matrix[0][index], *y = &particles.matrix[1][index], *z = &particles.matrix[2][index];
        matrix.axes[0] = {x->x, y->x, z->x};
        matrix.axes[1] = {x->y, y->y, z->y};
        matrix.axes[2] = {x->z, y->z, z->z};
        if (data.followType != FollowType_Position) {
            matrix.position = {x->w, y->w, z->w};
        }
    }

    const Vec3 gravity = ToVec3(data.gravityDirection) * (gravityScale * rate);
    velocity = velocity + (data.isWorldGravity ? WithoutScale(matrix).RotateBack(gravity) : gravity);

    if (fields.kick != nullptr && fields.kick->period > 0) {
        const KickFieldData& kick = *fields.kick;
        // Every `period` frames; the rounding is of this step, so that a rate of 1/2 does not kick twice.
        if (floorf(age / kick.period) != floorf((age - rate) / kick.period)) {
            const Vec3 amplitude = GetFieldValue(kick.curve, ToVec3(kick.amplitude), progress);
            const f32 square = age * age;
            velocity = velocity + Vec3{sinf(random.z * square + (random.z - 0.5f) * 2.0f * Pi) * amplitude.x,
                                       sinf(random.y * square + (random.x - 0.5f) * 2.0f * Pi) * amplitude.y,
                                       sinf(random.x * square + (random.y - 0.5f) * 2.0f * Pi) * amplitude.z};
        }
    }
    if (fields.random != nullptr) {
        position = position + GetRandomFieldStep(*fields.random, data, random, age, time, rate);
    }
    // Where a field's centre lies: with the emitter, for particles that do not follow it themselves.
    const auto getCentre = [&](const f32* centre, bool followsEmitter) {
        return followsEmitter && data.followType == FollowType_None
                   ? ToVec3(centre) + SolveRotate(matrix, emitterMatrix.position - matrix.position)
                   : ToVec3(centre);
    };
    if (fields.magnet != nullptr) {
        const MagnetFieldData& magnet = *fields.magnet;
        const f32 power = GetFieldValue(magnet.curve, {magnet.power, 0, 0}, progress).x;
        const Vec3 pull = (getCentre(magnet.position, magnet.followsEmitter != 0) - position - velocity) * (step * power);
        velocity = velocity + Vec3{magnet.axes[0] ? pull.x : 0.0f, magnet.axes[1] ? pull.y : 0.0f,
                                   magnet.axes[2] ? pull.z : 0.0f};
    }
    if (fields.push != nullptr) {
        const PushFieldData& push = *fields.push;
        const Vec3 offset = (ToVec3(push.offset) + GetFieldValue(push.curve, {0, 0, 0}, progress)) * step;
        position = position + (push.isWorld ? WithoutScale(matrix).RotateBack(offset) : offset);
    }
    if (fields.curl != nullptr) {
        velocity = velocity + GetCurlForce(*fields.curl, position, random, time, matrix) * rate;
    }
    if (fields.spin != nullptr) {
        const SpinFieldData& spin = *fields.spin;
        const f32 speed = spin.speedCurve.isEnabled
                              ? GetFieldValue(spin.speedCurve, {0, 0, 0}, progress).x * RadiansPerDegree
                              : spin.speed;
        const f32 outward = GetFieldValue(spin.outwardCurve, {spin.outwardSpeed, 0, 0}, progress).x;
        const f32 s = sinf(speed * step), c = cosf(speed * step);
        f32 *u = &position.y, *v = &position.z;
        if (spin.axis == 1) {
            u = &position.z;
            v = &position.x;
        } else if (spin.axis == 2) {
            u = &position.x;
            v = &position.y;
        }
        const f32 turnedU = *u * c + *v * s, turnedV = *v * c - *u * s;
        const f32 distance = sqrtf(turnedU * turnedU + turnedV * turnedV);
        const f32 push = distance > 0.0f ? 1.0f + outward * step / distance : 1.0f;
        *u = turnedU * push;
        *v = turnedV * push;
    }
    if (fields.converge != nullptr) {
        const ConvergeFieldData& converge = *fields.converge;
        const f32 ratio = GetFieldValue(converge.curve, {converge.ratio, 0, 0}, progress).x;
        position = position + (getCentre(converge.position, converge.followsEmitter != 0) - position) * (step * ratio);
    }
    if (fields.collision != nullptr) {
        const CollisionFieldData& ground = *fields.collision;
        const f32 height = ground.isWorld ? matrix.Transform(position).y : position.y;
        if (height < ground.height) {
            if (ground.kills) {
                storedPosition.w = 0.0f;
            } else if (ground.bounceCount < 0 || particles.bounces[index] < ground.bounceCount) {
                position.y = ground.isWorld ? position.y + ground.height - height : ground.height;
                velocity = {velocity.x * ground.friction, -(velocity.y * ground.restitution * ground.friction),
                            velocity.z * ground.friction};
                particles.bounces[index]++;
            }
        }
    }

    position = Limit(position);
    velocity = Limit(velocity);
    const Vec3 difference = (position - start) * (1.0f / rate);
    particles.difference[index] = {difference.x, difference.y, difference.z, 0.0f};
    storedPosition = {position.x, position.y, position.z, storedPosition.w};
    storedVelocity = {velocity.x, velocity.y, velocity.z, storedVelocity.w};
}

}  // namespace detail

namespace {

detail::Vec4 LoadVec4(const float32x4_t* v) {
    detail::Vec4 out;
    memcpy(&out, v, sizeof(out));
    return out;
}

const detail::EmitterData& GetData(const detail::EmitterRuntimeResource* res) {
    return *reinterpret_cast<const detail::EmitterData*>(res->m_pResEmitter);
}

}  // namespace

void CalcParticleScale(void* work, float32x4_t* outScale, const detail::EmitterRuntimeResource* res,
                       const float32x4_t* scale, const float32x4_t* random, f32 life, f32 frame) {
    *outScale = detail::ToNeon(detail::GetParticleScale(GetData(res), LoadVec4(scale), LoadVec4(random), life, frame));
}

void CalcParticleColor(void* work, float32x4_t* outColor, const detail::EmitterRuntimeResource* res,
                       const float32x4_t* random, const void* colorWork, const float32x4_t* emitterColor,
                       f32 emitterAlpha, f32 life, f32 frame) {
    const detail::Vec4 color = detail::GetParticleColor(GetData(res), LoadVec4(random), detail::ToVec3(*emitterColor),
                                                        emitterAlpha, life, frame);
    memcpy(outColor, &color, sizeof(color));
}

void CalcParticleRotate(void* work, float32x4_t* outRotate, const detail::EmitterRuntimeResource* res,
                        const float32x4_t* rotate, const float32x4_t* random, f32 frame) {
    *outRotate = detail::ToNeon(detail::GetParticleRotation(GetData(res), LoadVec4(rotate), LoadVec4(random), frame));
}

}  // namespace vfx
}  // namespace nn
