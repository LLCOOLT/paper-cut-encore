#pragma once
// The running parts of an effect behind the game's Emitter, EmitterSet and System.

#include "maths.h"
#include "nn/vfx/vfx_Emitter.h"
#include "nn/vfx/vfx_Heap.h"
#include "nn/vfx/vfx_System.h"
#include "resource.h"

namespace nn {
namespace vfx {
namespace detail {

class EmitterSetWork;
class SystemWork;
struct SystemGraphics;  // draw.h

/** Damaged or runaway effects stop emitting here. The files' largest emitters hold a few hundred particles. */
const s32 MaxParticles = 0x2000;

/**
 * The particles of an emitter, oldest first: one array for each of the shaders' vertex attributes, in one block of the
 * dynamic heap.
 */
struct Particles {
    Vec4* position;     // w: life in frames
    Vec4* velocity;     // w: the time of birth
    Vec4* difference;   // the last step's movement for one frame
    Vec4* scale;        // w: multiplies the movement
    Vec4* random;
    Vec4* rotation;
    Vec4* color;        // what it takes over from its parent's particle
    Vec4* matrix[3];    // the emitter's matrix at the birth, as columns with the position in w
    void** userData;    // for the custom action's callbacks
    s32* bounces;
    Vec3* trail;        // where it was, a row of trailLength for each, the newest first; null without a trail
    s32* trailCount;
    class EmitterWork** children;  // the emitters that hang on the particle, linked by m_NextOfParticle
    s32 count;
    s32 capacity;
};

/** An emitter: what the game sees, and the library's own part behind it. */
class EmitterWork : public Emitter {
public:
    void Initialize(SystemWork* system, EmitterSetWork* set, const EmitterFile* file, EmitterWork* parent, s32 particle);
    /** Frees the particles and children; the emitter goes back to the system. */
    void Finalize();
    /** One step of `rate` frames; the first only starts it. */
    void Calculate(f32 rate);
    /** Whether nothing will come from it any more. */
    bool IsFinished() const;
    /** Stops emitting, and fades out if the file says so. */
    void Fade();

    const EmitterFile& GetFile() const { return *m_File; }
    const EmitterData& GetData() const { return *m_File->data; }
    const Particles& GetParticles() const { return m_Particles; }
    f32 GetTime() const { return m_Time; }
    EmitterWork* GetNext() const { return static_cast<EmitterWork*>(m_pNextEmitter); }
    EmitterWork* GetFirstChild() const { return static_cast<EmitterWork*>(m_pChildHead); }
    const Matrix& GetMatrix() const { return m_Matrix; }
    Vec3 GetWorldPosition(s32 particle) const;
    s32 GetTrailLength() const { return m_TrailLength; }
    bool IsVisible() const { return m_IsVisible; }
    void SetVisible(bool visible) { m_IsVisible = visible; }
    bool IsCulled() const { return m_IsCulled; }

    EmitterWork* m_NextFree;

private:
    void UpdateMatrix();
    void UpdateFades(f32 rate);
    void UpdateColors();
    void EmitDue(f32 rate);
    void EmitGroup(f32 birth, f32 rate);
    bool EmitParticle(f32 birth, s32 index, s32 count, f32 rate);
    void PlaceParticle(s32 index, s32 count, Vec3* position, Vec3* direction);
    bool Reserve(s32 count);
    void MoveParticles(f32 rate);
    void ExtendTrails(f32 rate);
    void RemoveDeadParticles();
    void RemoveParticle(s32 index);
    void CreateChildren(s32 particle);
    void CalculateChildren(f32 rate);
    /** The parent's particle is gone: nothing more is emitted, except what was due at its end. */
    void Detach(bool emitsLast);
    void RunCallbacks();
    const CallbackSet* GetActionCallbacks() const;

    SystemWork* m_System;
    EmitterSetWork* m_Set;
    const EmitterFile* m_File;
    EmitterWork* m_Parent;
    s32 m_ParentParticle;            // index in the parent's arrays, -1: none (any more)
    EmitterWork* m_NextOfParticle;
    Particles m_Particles;
    Random m_Random;
    Random m_ShapeRandom;
    f32 m_Time;
    f32 m_NextEmission;
    f32 m_EndOfEmission;             // negative: never
    f32 m_RateRest;                  // the fraction of a particle left over
    s32 m_TrailLength;               // points of a particle's stripe, 0: it has none
    s32 m_NextPoint;                 // of a divided shape
    f32 m_Distance;                  // moved since the last emission by distance
    bool m_IsStarted;
    bool m_IsEmitting;
    bool m_HasEmitted;
    bool m_IsFading;
    bool m_IsVisible;
    bool m_IsCulled;
    Matrix m_Local;                  // its place in the set
    Matrix m_Matrix;                 // in the world
    Vec3 m_Translation, m_Rotation;  // with their random parts
    Vec3 m_Moved;                    // in the world for one frame

    friend class EmitterSetWork;
};

class EmitterSetWork : public EmitterSet {
public:
    bool Initialize(SystemWork* system, const EmitterSetFile* file, s32 resourceId, s32 group);
    void Finalize();
    void Calculate(f32 rate);

    s32 GetGroup() const { return m_Group; }
    const EmitterSetFile& GetFile() const { return *static_cast<const EmitterSetFile*>(m_pEmitterSetResource); }
    EmitterWork* GetEmitter(s32 index) const {
        return index >= 0 && index < m_CreatedEmitterCount ? m_Emitters[index] : nullptr;
    }
    bool IsKilled() const { return m_IsKilled; }

    Matrix m_Matrix;
    Vec4 m_ColorScale[2];
    f32 m_EmissionRatio;
    f32 m_EmissionInterval;
    f32 m_LifeScale;
    u32 m_Seed;
    bool m_IsKilled;
    bool m_IsUsed;

private:
    SystemWork* m_System;
    s32 m_Group;
    EmitterWork** m_Emitters;
};

/** What the system has beyond the game's view of it. */
class SystemWork {
public:
    bool Initialize(System* system, const Config& config);
    void Finalize();

    EmitterWork* AllocateEmitter();
    void FreeEmitter(EmitterWork* emitter);
    Heap* GetHeap() const { return m_DynamicHeap; }
    System* GetSystem() const { return m_System; }
    ResourceFile* GetResource(s32 id) const { return id >= 0 && id < m_ResourceCount ? m_Resources[id] : nullptr; }
    EmitterSetWork* GetSet(s32 index) const { return &m_Sets[index]; }
    s32 GetSetCount() const { return m_SetCount; }
    EmitterSetWork* CreateSet(const EmitterSetFile* file, s32 resourceId, s32 group);
    void FreeSet(EmitterSetWork* set);
    /** Collects the draw paths in use, for IsHasRenderingEmitter and its like. */
    void UpdateFlags(s32 group);
    s32 GetUsedEmitterCount() const { return m_UsedEmitters; }

    SystemGraphics* m_Graphics;
    nn::gfx::Device* m_Device;
    Heap* m_SystemHeap;
    size_t m_GpuBufferSize;

private:
    System* m_System;
    Heap* m_DynamicHeap;
    ResourceFile* m_ResourceFiles;
    Resource** m_ResourceTable;
    ResourceFile** m_Resources;
    s32 m_ResourceCount;
    EmitterSetWork* m_Sets;
    s32 m_SetCount;
    EmitterWork* m_Emitters;
    EmitterWork* m_FreeEmitters;
    s32 m_EmitterCount;
    s32 m_UsedEmitters;
    ProcessingFlags* m_Flags;
    s32 m_NextCreateId;
};

/** The library's part of a system: it stands in the padding of the game's class. */
SystemWork* GetWork(const System* system);

/** The particle's scale without its emitter's, its first colour, and its angles at `frame`. */
Vec3 GetParticleScale(const EmitterData& data, const Vec4& scale, const Vec4& random, f32 life, f32 frame);
Vec3 GetKeyColor(const Key* keys, s32 count, u8 type, f32 random, f32 time);
Vec4 GetParticleColor(const EmitterData& data, const Vec4& random, const Vec3& color, f32 alpha, f32 life, f32 frame);
Vec3 GetParticleRotation(const EmitterData& data, const Vec4& rotation, const Vec4& random, f32 frame);

/** Moves particle `index` by `rate` frames, with the calculation of the files' compute shaders. */
void MoveParticle(const EmitterFile& file, const Particles& particles, s32 index, f32 rate, f32 time, f32 gravityScale,
                  const Matrix& emitterMatrix);

}  // namespace detail
}  // namespace vfx
}  // namespace nn
