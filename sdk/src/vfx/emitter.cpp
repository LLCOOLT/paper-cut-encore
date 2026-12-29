// An emitter's run: when it emits, where and how its particles start, its fades, curves and children.
// docs/EFFECTS.md says for each rule where it comes from; those marked "guess" there are the library's own choice.

#include "emitter.h"

#include <float.h>

namespace nn {
namespace vfx {
namespace detail {

namespace {

const f32 NoEnd = -1.0f;
const f32 InfiniteLife = 1.0e9f;
const s32 MaxEmissionsPerStep = 64;
const s32 MaxGroup = 1024;
const s32 MaxTrailLength = 128;

/** How many points the shape's division has. */
s32 GetDivisionCount(const EmitterFile& file) {
    const EmitterData& data = *file.data;
    // Guess: the points of the table for ShapeType_SphereDivided.
    static const s32 SphereTable[] = {2, 3, 4, 6, 8, 12, 20, 32, 64};
    switch (data.shapeType) {
    case ShapeType_CircleDivided:
        return std::max(data.circlePoints, 1);
    case ShapeType_SphereDivided:
        return SphereTable[std::min<size_t>(data.sphereTable, sizeof(SphereTable) / sizeof(SphereTable[0]) - 1)];
    case ShapeType_SpherePoints:
        return std::max<s32>(data.spherePoints, 1);
    case ShapeType_LineDivided:
        return std::max(data.linePoints, 1);
    case ShapeType_Primitive:
        return std::max(file.shapePointCount, 1);
    default:
        return 1;
    }
}

/** A random radius between the hollow part of a filled shape and 1, even over `dimensions` dimensions. */
f32 GetFilledRadius(Random* random, f32 filled, f32 dimensions) {
    const f32 inner = powf(Clamp(1.0f - filled, 0.0f, 1.0f), dimensions);
    return powf(inner + (1.0f - inner) * random->Get(), 1.0f / dimensions);
}

}  // namespace

void EmitterWork::Initialize(SystemWork* system, EmitterSetWork* set, const EmitterFile* file, EmitterWork* parent,
                             s32 particle) {
    memset(static_cast<void*>(this), 0, sizeof(*this));
    m_System = system;
    m_Set = set;
    m_File = file;
    m_Parent = parent;
    m_ParentParticle = particle;
    const EmitterData& data = *file->data;

    if (data.stripeType == StripeType_Trail && file->stripeSize >= sizeof(TrailData)) {
        const f32 length = static_cast<const TrailData*>(file->stripe)->length;
        m_TrailLength = static_cast<s32>(Clamp(length, 2.0f, static_cast<f32>(MaxTrailLength)));
    }

    m_ScaleA = m_ScaleB = 1.0f;
    m_pEmitterSet = set;
    m_pCalcWork = this;
    m_pEmitterResource = reinterpret_cast<EmitterResource*>(file->data);
    m_pEmitterRes = const_cast<EmitterFile*>(file);
    // The draw path; a parent that the game has moved to another one takes its new children along.
    m_DrawViewFlag = data.drawPath;
    if (parent != nullptr && parent->m_DrawViewFlag != parent->GetData().drawPath) {
        m_DrawViewFlag = parent->m_DrawViewFlag;
    }
    m_IsVisible = data.isVisible != 0 && (parent == nullptr || parent->m_IsVisible || !parent->GetData().isVisible);

    // Emitters of a set with the same seed run alike, as the pairs in the files (a glow and its star) need it. The seed
    // types other than 0 are taken as the same in every set.
    u32 seed = data.seed * 0x10001u + 1;
    if (data.seedType == 0) {
        seed ^= set->m_Seed;
    }
    if (parent != nullptr) {
        // Each particle's children differ.
        seed ^= static_cast<u32>(parent->m_Particles.random[particle].w * 16777216.0f) * 0x9e3779b1u;
    }
    m_Random = Random(seed);
    m_ShapeRandom = Random(seed ^ 0x55555555u);

    const auto spread = [&](const f32* base, const f32* range) {
        return ToVec3(base) + Multiply({m_Random.GetSigned(), m_Random.GetSigned(), m_Random.GetSigned()}, ToVec3(range));
    };
    m_Translation = spread(data.translation, data.translationRandom);
    m_Rotation = spread(data.emitterRotation, data.emitterRotationRandom);

    f32 start = static_cast<f32>(data.startFrame);
    if (parent != nullptr && data.startPercent > 0) {
        start = parent->m_Particles.position[particle].w * static_cast<f32>(data.startPercent) * 0.01f;
    }
    m_NextEmission = start;
    m_EndOfEmission = data.isOneTime ? start + static_cast<f32>(std::max(data.duration, 1)) : NoEnd;
    m_RateRest = data.rate < 1.0f ? 1.0f - data.rate : 0.0f;  // so that the first emission has a particle
    m_Distance = data.distanceUnit;  // the first ones at once
    m_IsEmitting = true;
    UpdateMatrix();
    m_ScreenPosition = ToNeon(m_Matrix.position);
    UpdateColors();
}

void EmitterWork::Finalize() {
    // The parent's particle goes first with its children, so take this one out of its list.
    if (m_Parent != nullptr && m_ParentParticle >= 0) {
        EmitterWork** link = &m_Parent->m_Particles.children[m_ParentParticle];
        while (*link != nullptr && *link != this) {
            link = &(*link)->m_NextOfParticle;
        }
        if (*link == this) {
            *link = m_NextOfParticle;
        }
        m_ParentParticle = -1;
    }
    const CallbackSet* callbacks = GetActionCallbacks();
    if (callbacks != nullptr && callbacks->m_ParticleRemove != nullptr) {
        for (s32 i = 0; i < m_Particles.count; i++) {
            ParticleRemoveArg arg = {};
            arg.pUserData = m_Particles.userData[i];
            arg.pEmitter = this;
            callbacks->m_ParticleRemove(arg);
        }
    }
    for (EmitterWork* child = GetFirstChild(); child != nullptr;) {
        EmitterWork* next = child->GetNext();
        child->m_ParentParticle = -1;
        child->Finalize();
        child = next;
    }
    m_pChildHead = nullptr;
    if (m_Particles.position != nullptr) {
        m_System->GetHeap()->Free(m_Particles.position);
    }
    m_System->FreeEmitter(this);
}

const CallbackSet* EmitterWork::GetActionCallbacks() const {
    // The game's callbacks read the parameters without a check; only a damaged file has none.
    if (m_File->m_pCustomActionParam == nullptr) {
        return nullptr;
    }
    const s32 slot = GetData().customAction - 1;
    const System* system = m_System->GetSystem();
    return slot >= 0 && slot < CallbackId_Max && system->m_IsCallbackSet[slot] ? &system->m_CallbackSets[slot] : nullptr;
}

bool EmitterWork::IsFinished() const {
    return m_IsStarted && !m_IsEmitting && m_Particles.count == 0 && m_pChildHead == nullptr;
}

void EmitterWork::Fade() {
    m_IsEmitting = false;
    m_IsFading = true;
    for (EmitterWork* child = GetFirstChild(); child != nullptr; child = child->GetNext()) {
        child->Fade();
    }
}

void EmitterWork::Detach(bool emitsLast) {
    m_ParentParticle = -1;
    m_NextOfParticle = nullptr;
    if (emitsLast && m_IsEmitting && !m_HasEmitted && GetData().startPercent > 0) {
        // Due at the parent particle's last frame, which a step may have gone over.
        EmitGroup(m_Time, 1.0f);
    }
    m_IsEmitting = false;
    // Its particles live on; endless ones have to fade.
    m_IsFading = m_IsFading || GetData().isInfinite;
    for (EmitterWork* child = GetFirstChild(); child != nullptr && m_IsFading; child = child->GetNext()) {
        child->Fade();
    }
}

/** The emitter's place: scale, rotation and translation in its set, or in its parent's particle. */
void EmitterWork::UpdateMatrix() {
    const EmitterData& data = GetData();
    const EmitterCurves& curves = m_File->curves;
    const Vec3 scale = curves.scale ? curves.scale.Get(m_Time) : ToVec3(data.emitterScale);
    const Vec3 rotation = curves.rotation ? curves.rotation.Get(m_Time) * RadiansPerDegree : m_Rotation;
    m_Local = MakeRotation(rotation);
    m_Local.axes[0] = m_Local.axes[0] * scale.x;
    m_Local.axes[1] = m_Local.axes[1] * scale.y;
    m_Local.axes[2] = m_Local.axes[2] * scale.z;
    m_Local.position = curves.translation ? curves.translation.Get(m_Time) : m_Translation;

    if (m_Parent == nullptr) {
        m_Matrix = m_Local * m_Set->m_Matrix;
    } else if (m_ParentParticle >= 0) {
        // The parent's axes at the place of its particle.
        const Particles& particles = m_Parent->m_Particles;
        const s32 i = m_ParentParticle;
        const u8 follow = m_Parent->GetData().followType;
        Matrix base = m_Parent->m_Matrix;
        if (follow != FollowType_All) {
            const Vec4 &x = particles.matrix[0][i], &y = particles.matrix[1][i], &z = particles.matrix[2][i];
            base.axes[0] = {x.x, y.x, z.x};
            base.axes[1] = {x.y, y.y, z.y};
            base.axes[2] = {x.z, y.z, z.z};
            if (follow != FollowType_Position) {
                base.position = {x.w, y.w, z.w};
            }
        }
        base.position = base.Transform(ToVec3(particles.position[i]));
        m_Matrix = m_Local * base;
    }
    for (int i = 0; i < 3; i++) {
        m_WorldAxes[i] = ToNeon(m_Matrix.axes[i]);
    }
    m_WorldPosition = ToNeon(m_Matrix.position, 1.0f);
}

void EmitterWork::UpdateFades(f32 rate) {
    const EmitterData& data = GetData();
    if (m_IsFading) {
        const bool fades = data.fadesAlpha || data.fadesScale;
        const f32 step = data.fadeOutFrames > 0 ? rate / static_cast<f32>(data.fadeOutFrames) : 1.0f;
        if (data.fadesAlpha) {
            m_ScaleA = std::max(m_ScaleA - step, 0.0f);
        }
        if (data.fadesScale) {
            m_ScaleB = std::max(m_ScaleB - step, 0.0f);
        }
        const bool isFaded = fades ? (!data.fadesAlpha || m_ScaleA <= 0.0f) && (!data.fadesScale || m_ScaleB <= 0.0f)
                                   : data.isInfinite != 0;
        if (isFaded) {
            while (m_Particles.count > 0) {
                RemoveParticle(m_Particles.count - 1);
            }
        }
        return;
    }
    const f32 shown = data.fadeInFrames > 0 ? std::min(m_Time / static_cast<f32>(data.fadeInFrames), 1.0f) : 1.0f;
    m_ScaleA = data.fadesInAlpha ? shown : 1.0f;
    m_ScaleB = data.fadesInScale ? shown : 1.0f;
}

void EmitterWork::UpdateColors() {
    const EmitterData& data = GetData();
    const EmitterCurves& curves = m_File->curves;
    const Vec3 color0 = curves.color0 ? curves.color0.Get(m_Time) : ToVec3(data.color0);
    const f32 alpha0 = curves.alpha0 ? curves.alpha0.Get(m_Time).x : data.alpha0;
    const Vec4& scale = m_Set->m_ColorScale[0];
    f32 set[4];
    memcpy(set, &m_Set->m_Color, sizeof(set));
    m_Color.x = color0.x * scale.x * set[0];
    m_Color.y = color0.y * scale.y * set[1];
    m_Color.z = color0.z * scale.z * set[2];
    m_Alpha = alpha0 * scale.w * set[3] * m_ScaleA;
}

/** Room for `count` more particles. */
bool EmitterWork::Reserve(s32 count) {
    if (count <= m_Particles.capacity - m_Particles.count) {
        return true;
    }
    if (count > MaxParticles - m_Particles.count) {
        return false;
    }
    const s32 capacity = std::min(std::max(m_Particles.count + count, m_Particles.capacity * 2), MaxParticles);
    const size_t vectors = 10;
    const size_t bytes = capacity * (vectors * sizeof(Vec4) + sizeof(void*) + sizeof(EmitterWork*) + sizeof(s32) * 2 + sizeof(Vec3) * m_TrailLength);
    u8* block = Allocate<u8>(m_System->GetHeap(), bytes);
    if (block == nullptr) {
        return false;
    }
    Particles grown = {};
    u8* at = block;
    const auto move = [&](auto*& to, auto* from) {
        typedef typename std::remove_reference<decltype(*to)>::type Element;
        to = reinterpret_cast<Element*>(at);
        at += capacity * sizeof(Element);
        if (m_Particles.count > 0) {
            memcpy(static_cast<void*>(to), from, m_Particles.count * sizeof(Element));
        }
    };
    move(grown.position, m_Particles.position);
    move(grown.velocity, m_Particles.velocity);
    move(grown.difference, m_Particles.difference);
    move(grown.scale, m_Particles.scale);
    move(grown.random, m_Particles.random);
    move(grown.rotation, m_Particles.rotation);
    move(grown.color, m_Particles.color);
    for (int i = 0; i < 3; i++) {
        move(grown.matrix[i], m_Particles.matrix[i]);
    }
    move(grown.userData, m_Particles.userData);
    move(grown.children, m_Particles.children);
    move(grown.bounces, m_Particles.bounces);
    move(grown.trailCount, m_Particles.trailCount);
    if (m_TrailLength > 0) {
        grown.trail = reinterpret_cast<Vec3*>(at);
        if (m_Particles.count > 0) {
            memcpy(static_cast<void*>(grown.trail), m_Particles.trail, m_Particles.count * m_TrailLength * sizeof(Vec3));
        }
    }
    grown.count = m_Particles.count;
    grown.capacity = capacity;
    if (m_Particles.position != nullptr) {
        m_System->GetHeap()->Free(m_Particles.position);
    }
    m_Particles = grown;

    m_pParticlePos = reinterpret_cast<nn::util::Float4*>(grown.position);
    m_pParticleScale = reinterpret_cast<float32x4_t*>(grown.scale);
    m_pParticleRandom = reinterpret_cast<float32x4_t*>(grown.random);
    m_pParticleRotate = reinterpret_cast<float32x4_t*>(grown.rotation);
    m_pParticleMatX = reinterpret_cast<nn::util::Float4*>(grown.matrix[0]);
    m_pParticleMatY = reinterpret_cast<nn::util::Float4*>(grown.matrix[1]);
    m_pParticleMatZ = reinterpret_cast<nn::util::Float4*>(grown.matrix[2]);
    return true;
}

/** Everything that is due up to the emitter's time. */
void EmitterWork::EmitDue(f32 rate) {
    const EmitterData& data = GetData();
    if (!m_IsEmitting) {
        return;
    }
    if (data.emitsByDistance && !(data.isOneTime && m_Time >= m_EndOfEmission) && m_Time >= m_NextEmission) {
        f32 moved = Length(m_Moved) * rate;
        if (data.distanceMax > 0.0f) {
            moved = std::min(moved, data.distanceMax * rate);
        }
        m_Distance += std::max(moved, data.distanceMin * rate);
        const f32 unit = data.distanceUnit > 0.0f ? data.distanceUnit : 1.0f;
        for (s32 i = 0; m_Distance >= unit; i++) {
            if (i == MaxEmissionsPerStep) {
                m_Distance = 0.0f;
                break;
            }
            m_Distance -= unit;
            EmitGroup(m_Time, rate);
        }
    } else if (!data.emitsByDistance) {
        const bool hasEnd = m_EndOfEmission != NoEnd;
        for (s32 i = 0; m_NextEmission <= m_Time && (!hasEnd || m_NextEmission < m_EndOfEmission); i++) {
            if (i == MaxEmissionsPerStep) {
                m_NextEmission = m_Time + 1.0f;
                break;
            }
            EmitGroup(m_NextEmission, rate);
            const f32 random = data.intervalRandom > 0 ? floorf(m_Random.Get() * (data.intervalRandom + 1)) : 0.0f;
            m_NextEmission += (static_cast<f32>(data.interval + 1) + random) * m_Set->m_EmissionInterval;
        }
    }
    if (m_EndOfEmission != NoEnd && m_Time + rate >= m_EndOfEmission) {
        m_IsEmitting = m_NextEmission < m_EndOfEmission && m_Time < m_EndOfEmission;
    }
}

/** One emission: the rate's number of particles, on each point of a divided shape. */
void EmitterWork::EmitGroup(f32 birth, f32 rate) {
    const EmitterData& data = GetData();
    m_HasEmitted = true;
    f32 number = m_File->curves.rate ? m_File->curves.rate.Get(m_Time).x : data.rate;
    if (data.rateRandom > 0) {
        number *= m_Random.GetReduced(static_cast<f32>(data.rateRandom));
    }
    m_RateRest += Clamp(number * m_Set->m_EmissionRatio, 0.0f, static_cast<f32>(MaxGroup));
    const s32 whole = static_cast<s32>(m_RateRest);
    m_RateRest -= static_cast<f32>(whole);
    // One point after the other, but for the shape that is a whole sphere every time.
    const s32 points = GetDivisionCount(*m_File);
    const s32 particles = data.shapeType == ShapeType_SphereDivided ? whole * points : whole;
    for (s32 i = 0; i < particles; i++) {
        const s32 point = data.pointOrder == 1 ? static_cast<s32>(m_ShapeRandom.GetBits() % static_cast<u32>(points)) : m_NextPoint;
        if (!EmitParticle(birth, point, points, rate)) {
            return;
        }
        m_NextPoint = (m_NextPoint + 1) % points;
    }
}

/** A starting place on the emitter's shape and the direction away from its middle. */
void EmitterWork::PlaceParticle(s32 index, s32 count, Vec3* position, Vec3* direction) {
    const EmitterData& data = GetData();
    Random& random = m_ShapeRandom;
    const Vec3 radius = Multiply(ToVec3(data.radius), m_File->curves.shapeScale ? m_File->curves.shapeScale.Get(m_Time)
                                                                               : ToVec3(data.formScale));
    Vec3 unit = {0, 0, 0};
    f32 depth = 1.0f;
    const auto onCircle = [&](f32 part) {
        const f32 angle = data.startLongitude + part * data.sweepLongitude;
        return Vec3{sinf(angle), 0.0f, cosf(angle)};
    };
    const auto onSphere = [&](f32 longitude, f32 height) {
        // The sweep's part of the sphere, from the top down; `height` 0 to 1 is even over the surface.
        const f32 bottom = cosf(Clamp(data.sweepLatitude, 0.0f, Pi));
        const f32 y = 1.0f - height * (1.0f - bottom), r = sqrtf(std::max(1.0f - y * y, 0.0f));
        const Vec3 around = onCircle(longitude);
        return Vec3{around.x * r, y, around.z * r};
    };
    switch (data.shapeType) {
    case ShapeType_Circle:
        unit = onCircle(random.Get());
        break;
    case ShapeType_CircleDivided: {
        // An open arc has points on both ends.
        const bool isClosed = data.sweepLongitude > 2.0f * Pi - 0.01f;
        const f32 gaps = static_cast<f32>(isClosed ? count : std::max(count - 1, 1));
        const f32 jitter = random.GetSigned() * 0.5f * static_cast<f32>(data.circleRandom) * 0.01f;
        const f32 turn = data.hasRandomStartAngle ? Random(static_cast<u32>(m_Time) ^ m_Set->m_Seed).Get() : 0.0f;
        unit = onCircle((static_cast<f32>(index) + jitter) / gaps + turn);
        break;
    }
    case ShapeType_CircleFilled:
        unit = onCircle(random.Get());
        depth = GetFilledRadius(&random, data.hollow, 2.0f);
        break;
    case ShapeType_Sphere:
        unit = onSphere(random.Get(), random.Get());
        break;
    case ShapeType_SphereDivided:
    case ShapeType_SpherePoints: {
        // Points of a spiral, which spreads them evenly for any number.
        const f32 turn = static_cast<f32>(index) * 0.61803399f;
        unit = onSphere(turn - floorf(turn), (static_cast<f32>(index) + 0.5f) / static_cast<f32>(count));
        break;
    }
    case ShapeType_SphereFilled:
        unit = onSphere(random.Get(), random.Get());
        depth = GetFilledRadius(&random, data.hollow, 3.0f);
        break;
    case ShapeType_Cylinder:
    case ShapeType_CylinderFilled: {
        unit = onCircle(random.Get());
        depth = data.shapeType == ShapeType_CylinderFilled ? GetFilledRadius(&random, data.hollow, 2.0f) : 1.0f;
        const f32 height = random.GetSigned();
        *direction = unit;
        *position = Multiply({unit.x * depth, height, unit.z * depth}, radius);
        return;
    }
    case ShapeType_Box: {
        // A side, by the numbers so far even per side, and a place on it.
        const u32 side = random.GetBits() % 6;
        f32 at[3] = {random.GetSigned(), random.GetSigned(), random.GetSigned()};
        at[side >> 1] = side & 1 ? 1.0f : -1.0f;
        unit = {at[0], at[1], at[2]};
        break;
    }
    case ShapeType_BoxFilled:
        unit = {random.GetSigned(), random.GetSigned(), random.GetSigned()};
        break;
    case ShapeType_Line:
    case ShapeType_LineDivided: {
        f32 part = random.Get();
        if (data.shapeType == ShapeType_LineDivided) {
            const f32 gaps = static_cast<f32>(std::max(count - 1, 1));
            const f32 jitter = random.GetSigned() * 0.5f * static_cast<f32>(data.lineRandom) * 0.01f;
            part = count > 1 ? (static_cast<f32>(index) + jitter) / gaps : 0.5f;
        }
        *position = {0.0f, 0.0f, (part - 0.5f) * data.lineLength};
        *direction = {0.0f, 0.0f, part < 0.5f ? -1.0f : 1.0f};
        return;
    }
    case ShapeType_Rectangle: {
        const u32 side = random.GetBits() & 3;
        const f32 along = random.GetSigned(), end = side & 1 ? 1.0f : -1.0f;
        unit = side & 2 ? Vec3{along, 0.0f, end} : Vec3{end, 0.0f, along};
        break;
    }
    case ShapeType_Primitive:
        if (m_File->shapePointCount > 0) {
            const Vec3& point = m_File->shapePoints[index];
            *position = Multiply(point, ToVec3(data.formScale));
            const f32 length = Length(point);
            *direction = length > 0.0f ? point * (1.0f / length) : random.GetDirection();
            return;
        }
        break;
    default:
        break;
    }
    const f32 length = Length(unit);
    *direction = length > 0.0f ? unit * (1.0f / length) : random.GetDirection();
    *position = data.shapeType == ShapeType_Point ? Vec3{0, 0, 0} : Multiply(unit * depth, radius);
}

bool EmitterWork::EmitParticle(f32 birth, s32 index, s32 count, f32 rate) {
    if (!Reserve(1)) {
        return false;
    }
    const EmitterData& data = GetData();
    const EmitterCurves& curves = m_File->curves;
    const s32 i = m_Particles.count;
    Particles& p = m_Particles;

    Vec3 position, direction;
    PlaceParticle(index, count, &position, &direction);
    if (data.positionRandom != 0.0f) {
        position = position + m_Random.GetDirection() * (data.positionRandom * m_Random.Get());
    }

    const f32 omni = curves.omniVelocity ? curves.omniVelocity.Get(m_Time).x : data.omniVelocity;
    const f32 directional = curves.directionalVelocity ? curves.directionalVelocity.Get(m_Time).x : data.directionalVelocity;
    Vec3 ahead = ToVec3(data.direction);
    if (data.spreadAngle != 0.0f) {
        // Turned away from the direction by up to the angle, evenly around it.
        const f32 length = Length(ahead);
        if (length > 0.0f) {
            const Vec3 axis = ahead * (1.0f / length);
            const Vec3 other = fabsf(axis.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
            Vec3 u = {axis.y * other.z - axis.z * other.y, axis.z * other.x - axis.x * other.z,
                      axis.x * other.y - axis.y * other.x};
            u = u * (1.0f / Length(u));
            const Vec3 v = {axis.y * u.z - axis.z * u.y, axis.z * u.x - axis.x * u.z, axis.x * u.y - axis.y * u.x};
            const f32 most = cosf(Clamp(data.spreadAngle, 0.0f, 180.0f) * RadiansPerDegree);
            const f32 c = 1.0f - m_Random.Get() * (1.0f - most), s = sqrtf(std::max(1.0f - c * c, 0.0f));
            const f32 around = m_Random.Get() * 2.0f * Pi;
            ahead = (axis * c + u * (s * cosf(around)) + v * (s * sinf(around))) * length;
        }
    }
    Vec3 velocity = direction * omni + ahead * directional;
    if (data.spreadXz != 0.0f) {
        const f32 r = sqrtf(position.x * position.x + position.z * position.z);
        if (r > 0.0f) {
            velocity = velocity + Vec3{position.x / r, 0.0f, position.z / r} * data.spreadXz;
        }
    }
    velocity = velocity + Multiply({m_Random.GetSigned(), m_Random.GetSigned(), m_Random.GetSigned()},
                                   ToVec3(data.velocityRandom));
    velocity = velocity * m_Random.GetReduced(data.speedRandom);
    const Matrix axes = WithoutScale(m_Matrix);
    if (data.emitterVelocityRatio != 0.0f) {
        velocity = velocity + axes.RotateBack(m_Moved) * data.emitterVelocityRatio;
    }

    f32 life = curves.life ? curves.life.Get(m_Time).x : static_cast<f32>(data.life);
    life = life * m_Random.GetReduced(static_cast<f32>(data.lifeRandom)) * m_Set->m_LifeScale;
    life = data.isInfinite ? InfiniteLife : std::max(life, 1.0f);
    const f32 dynamics = 1.0f - m_Random.Get() * data.dynamicsRandom;

    const f32 size = m_Random.Get();
    const Vec3 base = Multiply(ToVec3(data.scale), curves.particleScale ? curves.particleScale.Get(m_Time) : Vec3{1, 1, 1});
    Vec3 scale = {base.x * (1.0f - size * data.scaleRandom[0] * 0.01f), base.y * (1.0f - size * data.scaleRandom[1] * 0.01f),
                  base.z * (1.0f - size * data.scaleRandom[2] * 0.01f)};
    const f32 turn[3] = {data.rotation[0], data.rotation[1], data.rotation[2]};
    Vec3 rotation = ToVec3(turn);
    Vec4 color = {1, 1, 1, 1};
    if (m_Parent != nullptr && m_ParentParticle >= 0) {
        const Particles& parents = m_Parent->m_Particles;
        const EmitterData& from = m_Parent->GetData();
        const s32 j = m_ParentParticle;
        const f32 age = std::max(m_Parent->m_Time - parents.velocity[j].w, 0.0f), parentLife = parents.position[j].w;
        if (data.inheritsVelocity) {
            const Vec3 world = Length(ToVec3(parents.difference[j])) > 0.0f
                                   ? m_Parent->m_Matrix.Rotate(ToVec3(parents.difference[j]))
                                   : m_Parent->m_Matrix.Rotate(ToVec3(parents.velocity[j]));
            velocity = velocity + axes.RotateBack(world) * data.inheritedVelocityRatio;
        }
        if (data.inheritsScale) {
            scale = Multiply(scale, GetParticleScale(from, parents.scale[j], parents.random[j], parentLife, age)) *
                    data.inheritedScaleRatio;
        }
        if (data.inheritsRotation) {
            rotation = rotation + GetParticleRotation(from, parents.rotation[j], parents.random[j], age);
        }
        const Vec3 parentColor = {m_Parent->m_Color.x, m_Parent->m_Color.y, m_Parent->m_Color.z};
        const Vec4 whole = GetParticleColor(from, parents.random[j], parentColor, m_Parent->m_Alpha, parentLife, age);
        if (data.inheritsColor0 || data.inheritsColor1) {
            color.x = whole.x;
            color.y = whole.y;
            color.z = whole.z;
        }
        if (data.inheritsAlpha0 || data.inheritsAlpha1) {
            color.w = whole.w * parents.color[j].w;
        }
    }

    p.position[i] = {position.x, position.y, position.z, life};
    p.velocity[i] = {velocity.x, velocity.y, velocity.z, birth};
    p.difference[i] = {velocity.x, velocity.y, velocity.z, 0.0f};
    p.scale[i] = {scale.x, scale.y, scale.z, dynamics};
    p.random[i].x = m_Random.Get();
    p.random[i].y = m_Random.Get();
    p.random[i].z = m_Random.Get();
    p.random[i].w = m_Random.Get();
    p.rotation[i] = {rotation.x, rotation.y, rotation.z, 0.0f};
    p.color[i] = color;
    p.matrix[0][i] = {m_Matrix.axes[0].x, m_Matrix.axes[1].x, m_Matrix.axes[2].x, m_Matrix.position.x};
    p.matrix[1][i] = {m_Matrix.axes[0].y, m_Matrix.axes[1].y, m_Matrix.axes[2].y, m_Matrix.position.y};
    p.matrix[2][i] = {m_Matrix.axes[0].z, m_Matrix.axes[1].z, m_Matrix.axes[2].z, m_Matrix.position.z};
    p.userData[i] = nullptr;
    p.children[i] = nullptr;
    p.bounces[i] = 0;
    p.trailCount[i] = 0;
    p.count++;

    const CallbackSet* callbacks = GetActionCallbacks();
    if (callbacks != nullptr && callbacks->m_ParticleEmit != nullptr) {
        ParticleEmitArg arg = {};
        arg.pEmitter = this;
        callbacks->m_ParticleEmit(arg);
        p.userData[i] = arg.pUserData;
    }
    CreateChildren(i);
    return true;
}

void EmitterWork::CreateChildren(s32 particle) {
    for (s32 i = 0; i < m_File->childCount; i++) {
        EmitterWork* child = m_System->AllocateEmitter();
        if (child == nullptr) {
            return;
        }
        child->Initialize(m_System, m_Set, &m_File->children[i], this, particle);
        child->m_NextOfParticle = m_Particles.children[particle];
        m_Particles.children[particle] = child;
        // At the end of the list, so that they are drawn in the file's order.
        Emitter** link = &m_pChildHead;
        while (*link != nullptr) {
            link = &(*link)->m_pNextEmitter;
        }
        *link = child;
    }
}

void EmitterWork::RemoveParticle(s32 index) {
    Particles& p = m_Particles;
    const CallbackSet* callbacks = GetActionCallbacks();
    if (callbacks != nullptr && callbacks->m_ParticleRemove != nullptr) {
        ParticleRemoveArg arg = {};
        arg.pUserData = p.userData[index];
        arg.pEmitter = this;
        callbacks->m_ParticleRemove(arg);
    }
    for (EmitterWork* child = p.children[index]; child != nullptr;) {
        EmitterWork* next = child->m_NextOfParticle;
        child->Detach(!m_IsFading);
        child = next;
    }
    p.children[index] = nullptr;
    p.count--;
    const size_t behind = p.count - index;
    if (behind == 0) {
        return;
    }
    const auto close = [&](auto* array) { memmove(static_cast<void*>(array + index), array + index + 1, behind * sizeof(*array)); };
    close(p.position);
    close(p.velocity);
    close(p.difference);
    close(p.scale);
    close(p.random);
    close(p.rotation);
    close(p.color);
    for (Vec4* rows : p.matrix) {
        close(rows);
    }
    close(p.userData);
    close(p.children);
    close(p.bounces);
    close(p.trailCount);
    if (p.trail != nullptr) {
        Vec3* row = p.trail + index * m_TrailLength;
        memmove(static_cast<void*>(row), row + m_TrailLength, behind * m_TrailLength * sizeof(Vec3));
    }
    for (s32 i = index; i < p.count; i++) {
        for (EmitterWork* child = p.children[i]; child != nullptr; child = child->m_NextOfParticle) {
            child->m_ParentParticle = i;
        }
    }
}

void EmitterWork::RemoveDeadParticles() {
    for (s32 i = 0; i < m_Particles.count;) {
        // The shaders' own test: the life counts whole frames.
        if (m_Time - m_Particles.velocity[i].w >= floorf(m_Particles.position[i].w)) {
            RemoveParticle(i);
        } else {
            i++;
        }
    }
}

Vec3 EmitterWork::GetWorldPosition(s32 particle) const {
    const Particles& p = m_Particles;
    const Vec3 local = ToVec3(p.position[particle]);
    const u8 follow = GetData().followType;
    if (follow == FollowType_All) {
        return m_Matrix.Transform(local);
    }
    const auto row = [&](int k) { return Dot(ToVec3(p.matrix[k][particle]), local); };
    const Vec3 turned = {row(0), row(1), row(2)};
    return turned + (follow == FollowType_Position
                         ? m_Matrix.position
                         : Vec3{p.matrix[0][particle].w, p.matrix[1][particle].w, p.matrix[2][particle].w});
}

/** Puts each particle's place in front of its trail, one point for a whole frame. */
void EmitterWork::ExtendTrails(f32 rate) {
    if (m_Particles.trail == nullptr) {
        return;
    }
    for (s32 i = 0; i < m_Particles.count; i++) {
        Vec3* points = m_Particles.trail + i * m_TrailLength;
        s32& count = m_Particles.trailCount[i];
        const f32 age = m_Time - m_Particles.velocity[i].w;
        if (count == 0 || floorf(age) != floorf(age - rate)) {
            count = std::min(count + 1, m_TrailLength);
            memmove(static_cast<void*>(points + 1), points, (count - 1) * sizeof(Vec3));
        }
        points[0] = GetWorldPosition(i);
    }
}

void EmitterWork::MoveParticles(f32 rate) {
    if (GetData().calcType == CalcType_VertexShader) {
        return;
    }
    const f32 gravity = m_File->curves.gravity ? m_File->curves.gravity.Get(m_Time).x : GetData().gravityScale;
    for (s32 i = 0; i < m_Particles.count; i++) {
        MoveParticle(*m_File, m_Particles, i, rate, m_Time, gravity, m_Matrix);
    }
}

void EmitterWork::CalculateChildren(f32 rate) {
    Emitter** link = &m_pChildHead;
    while (*link != nullptr) {
        EmitterWork* child = static_cast<EmitterWork*>(*link);
        child->Calculate(rate);
        if (child->IsFinished()) {
            *link = child->m_pNextEmitter;
            child->m_pNextEmitter = nullptr;
            child->Finalize();
        } else {
            link = &child->m_pNextEmitter;
        }
    }
}

void EmitterWork::RunCallbacks() {
    const CallbackSet* callbacks = GetActionCallbacks();
    if (callbacks == nullptr) {
        return;
    }
    if (callbacks->m_ParticleCalc != nullptr) {
        for (s32 i = 0; i < m_Particles.count; i++) {
            ParticleCalcArg arg = {};
            arg.pUserData = m_Particles.userData[i];
            arg.pEmitter = this;
            arg.frame = m_Time - m_Particles.velocity[i].w;
            arg.life = m_Particles.position[i].w;
            arg.particleIndex = i;
            callbacks->m_ParticleCalc(arg);
        }
    }
    if (callbacks->m_EmitterPostCalc != nullptr) {
        EmitterPostCalcArg arg = {};
        arg.pEmitter = this;
        callbacks->m_EmitterPostCalc(arg);
    }
}

void EmitterWork::Calculate(f32 rate) {
    if (m_IsStarted) {
        m_Time += rate;
    }
    // The set's new place first; m_ScreenPosition holds the emitter's place of the last step.
    UpdateMatrix();
    m_Moved = (m_Matrix.position - ToVec3(m_ScreenPosition)) * (1.0f / rate);
    if (!m_IsStarted) {
        m_Moved = {0, 0, 0};
    }
    m_ScreenPosition = ToNeon(m_Matrix.position);
    UpdateFades(rate);
    UpdateColors();
    if (m_IsStarted) {
        MoveParticles(rate);
        RemoveDeadParticles();
    }
    m_IsStarted = true;
    EmitDue(rate);
    RunCallbacks();
    ExtendTrails(rate);
    CalculateChildren(rate);

    EmitterCalcLodCallback callback = m_System->GetSystem()->m_EmitterCalcLodCallback;
    m_IsCulled = false;
    if (callback != nullptr) {
        EmitterCalcLodArg arg = {this};
        m_IsCulled = !callback(&arg);
    }
}

}  // namespace detail

s32 Emitter::GetParticleCount() const {
    return static_cast<const detail::EmitterWork*>(this)->GetParticles().count;
}

void Emitter::SetDrawViewFlag(s32 flag) { m_DrawViewFlag = flag; }

}  // namespace vfx
}  // namespace nn
