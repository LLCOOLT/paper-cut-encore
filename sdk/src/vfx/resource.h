#pragma once
// An entered effect file: its emitter sets and emitters, copied out of the file and checked, so that nothing later on
// depends on what a damaged file says.

#include "file_format.h"
#include "maths.h"
#include "nn/vfx/vfx_Emitter.h"
#include "nn/vfx/vfx_Heap.h"
#include "nn/vfx/vfx_System.h"

namespace nn {
namespace vfx {
namespace detail {

struct ResourceGraphics;  // draw_resource.h: textures, shaders and meshes
struct EmitterGraphics;

/** An emitter curve (EA..): its keys' times are frames of the emitter. */
struct Curve {
    const Key* keys = nullptr;
    s32 count = 0;
    bool loops = false;

    explicit operator bool() const { return count > 0; }
    Vec3 Get(f32 frame) const;
};

/** The value of `keys` at `time`: straight lines between them, the first and last value outside. */
Vec3 InterpolateKeys(const Key* keys, s32 count, f32 time);

/** The curves an emitter can have. */
struct EmitterCurves {
    Curve scale;           // EAES
    Curve rotation;        // EAER, degrees
    Curve translation;     // EAET
    Curve color0, alpha0;  // EAC0, EAA0
    Curve color1, alpha1;  // EAC1, EAA1
    Curve rate;            // EATR
    Curve life;            // EAPL
    Curve omniVelocity;    // EAOV
    Curve directionalVelocity;  // EADV
    Curve gravity;         // EAGV
    Curve particleScale;   // EASS
    Curve shapeScale;      // EASL
};

/** The attributes that move particles; null where the emitter has none. */
struct EmitterFields {
    const RandomFieldData* random = nullptr;
    const KickFieldData* kick = nullptr;
    const MagnetFieldData* magnet = nullptr;
    const SpinFieldData* spin = nullptr;
    const ConvergeFieldData* converge = nullptr;
    const PushFieldData* push = nullptr;
    const CollisionFieldData* collision = nullptr;
    const CurlFieldData* curl = nullptr;
};

/** An emitter of a file. The game reads the part it inherits. */
struct EmitterFile : EmitterRuntimeResource {
    EmitterData* data;  // the copy the shaders read too, with the runtime words filled in
    EmitterCurves curves;
    EmitterFields fields;
    size_t customShaderParamSize;
    const void* stripe;  // the attribute of a stripe (EP02 to EP04)
    size_t stripeSize;
    EmitterFile* children;  // a row of `childCount`
    s32 childCount;
    const Vec3* shapePoints;  // the vertices of the primitive its particles start from
    s32 shapePointCount;
    EmitterGraphics* graphics;
};

struct EmitterSetFile : EmitterSetResource {
    char name[NameSize];
    ResEmitterSet data;
    EmitterFile* emitters;  // the first level, m_EmitterCount of them
    s32 totalCount;         // with the children
};

/** Memory from one of the game's heaps. */
template <typename T>
inline T* Allocate(Heap* heap, size_t count, size_t alignment = 16) {
    if (heap == nullptr || count > 0x40000000 / sizeof(T)) {
        return nullptr;
    }
    void* memory = heap->Alloc(count * sizeof(T) + (count == 0), alignment);
    if (memory != nullptr) {
        memset(memory, 0, count * sizeof(T));
    }
    return static_cast<T*>(memory);
}

class ResourceFile : public Resource {
public:
    explicit ResourceFile(nn::gfx::Device* device);
    /**
     * Reads `binary`. False when it is not an effect file, or when memory ran out; the resource is then set up but
     * empty.
     */
    bool Setup(Heap* heap, const void* binary);
    void Clear(Heap* heap);

    s32 FindSet(const char* name) const;
    const EmitterSetFile* GetSet(s32 index) const {
        return index >= 0 && index < m_SetCount ? &m_Sets[index] : nullptr;
    }
    s32 GetSetCount() const { return m_SetCount; }
    ResourceGraphics* GetGraphics() const { return m_Graphics; }
    /** Where a child section with this tag begins on the first level of the file, or 0. */
    size_t FindSection(u32 tag) const;
    const u8* GetBinary() const { return m_Binary; }
    size_t GetSize() const { return m_Size; }
    s32 GetEmitterCount() const { return m_EmitterCount; }
    EmitterFile* GetEmitters() const { return m_Emitters; }
    EmitterData* GetEmitterData() const { return m_Data; }

private:
    struct Counts;
    struct Fill;
    void Visit(size_t section, int depth, Counts* counts) const;
    void ReadEmitters(size_t firstSection, s32 count, EmitterFile* out, int depth, Fill* fill);
    void ReadAttributes(size_t section, EmitterFile* out, Fill* fill);

    const u8* m_Binary;
    size_t m_Size;
    EmitterSetFile* m_Sets;
    s32 m_SetCount;
    EmitterFile* m_Emitters;
    s32 m_EmitterCount;
    EmitterData* m_Data;  // of all emitters, a memory pool of its own
    u8* m_Attributes;
    ResourceGraphics* m_Graphics;
    nn::gfx::Device* m_Device;
};

/** Makes and frees what drawing needs of a resource. Null is a valid result: nothing of it is drawn then. */
ResourceGraphics* CreateGraphics(Heap* heap, nn::gfx::Device* device, ResourceFile* resource);
void DestroyGraphics(Heap* heap, ResourceGraphics* graphics);

/** The size of an EmitterData in the memory pool, so that each can be bound as a uniform block. */
const size_t EmitterDataStride = 0xb00;
const size_t PoolAlignment = 0x1000;

}  // namespace detail
}  // namespace vfx
}  // namespace nn
