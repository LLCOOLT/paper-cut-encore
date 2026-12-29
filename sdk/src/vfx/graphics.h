#pragma once
// What drawing needs of an entered file: its textures, meshes and shaders (docs/EFFECTS.md, "Drawing").

#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_State.h"
#include "nn/gfx/gfx_Texture.h"
#include "resource.h"

namespace nn {
namespace vfx {
namespace detail {

/** One vertex of every mesh, whatever format the file has it in. */
struct MeshVertex {
    Vec4 position;
    Vec4 normal;
    Vec4 color;
    Vec4 texCoord;  // two sets
};

struct Mesh {
    u64 id;
    MeshVertex* vertices;  // in memory of its own, a pool for the GPU
    u32* indices;          // behind the vertices
    s32 vertexCount;
    s32 indexCount;
    Vec3* points;          // the positions alone, for emitters that start particles there
};

/** A corner of a stripe: the shaders' five "plugin" attributes. */
struct StripeVertex {
    Vec4 position;   // of the middle; w: which side, 1 or -1
    Vec4 direction;  // along the stripe; w: the point's number, or v for StripeType_Connection
    Vec4 outer;      // the direction again, which the camera's is multiplied with; w: the point's number
    Vec4 texCoord;   // v of the two textures
    Vec4 axis;       // what a stripe that does not face the camera is turned about
};

/** What a particle hands to the vertex shader, one row for each instance. */
struct ParticleVertex {
    Vec4 position, velocity, difference, scale, random, rotation, color, matrix[3];
};

// The slots of the uniform blocks (docs/EFFECTS.md, "The uniform blocks").
enum BlockSlot {
    BlockSlot_View = 5,
    BlockSlot_Static = 6,
    BlockSlot_Dynamic = 7,
    BlockSlot_Stripe = 9,
    BlockSlot_CustomParameter = 10,
    BlockSlot_CustomFirst = 11,
};
enum TextureSlot {
    TextureSlot_SceneColor = 3,
    TextureSlot_SceneDepth = 4,
};

/** A draw program of the file: the shader, and what it wants bound. */
struct DrawProgram {
    void* shader;  // of pce::gfx::CreateShader; null: cannot be used
    u32 blocks[2];    // a bit for each slot: vertex, pixel
    u32 textures[2];
    bool isForStripes;
    nn::gfx::VertexState vertexState;
    void* vertexStateMemory;

    bool Uses(BlockSlot slot) const { return ((blocks[0] | blocks[1]) >> slot & 1) != 0; }
};

struct EmitterTexture {
    const nn::gfx::DescriptorSlot* texture;  // null: none
    s32 sampler;  // index into the system's samplers, -1: none
};

struct EmitterGraphics {
    const DrawProgram* program;
    const Mesh* mesh;  // null: the unit square
    EmitterTexture textures[3];
};

struct ResourceGraphics {
    Mesh* meshes;
    s32 meshCount;
    DrawProgram* programs;
    s32 programCount;
    EmitterGraphics* emitters;
    nn::gfx::ResTextureFile* textureFile;
    nn::gfx::DescriptorSlot* textureSlots;
    u64* textureIds;
    s32 textureCount;
    nn::gfx::MemoryPool dataPool;    // the emitters' static blocks
    nn::gfx::MemoryPool* meshPools;  // one for each mesh with a device
    bool hasDataPool;
    nn::gfx::Device* device;
};

/** The smallest memory that can be a pool, and what every pool's size has to be a multiple of. */
const size_t GpuPage = 0x1000;
void InitializePool(nn::gfx::MemoryPool* pool, nn::gfx::Device* device, void* memory, size_t size);

/** Builds `mesh` with room for its vertices and indices. False: out of memory. */
bool AllocateMesh(Heap* heap, Mesh* mesh, s32 vertexCount, s32 indexCount);
size_t GetMeshBytes(s32 vertexCount, s32 indexCount);

}  // namespace detail
}  // namespace vfx
}  // namespace nn
