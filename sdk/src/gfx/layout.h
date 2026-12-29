#pragma once
// The fields of nn::gfx's descriptions, whose own members are private in the game's headers, and of objects of ours
// that more than one file looks into. The game's headers check the sizes of the originals.

#include <stdint.h>

#include "nn/gfx/gfx_State.h"
#include "nn/gfx/gfx_Texture.h"

namespace nn {
namespace gfx {

/** `object` seen through its layout. */
template <class Layout, class Object>
const Layout& View(const Object& object) {
    static_assert(sizeof(Layout) <= sizeof(Object), "the layout is of something larger");
    return reinterpret_cast<const Layout&>(object);
}

struct MemoryPoolInfoLayout {
    uint32_t properties;
    uint32_t size;
    void* memory;
};
struct BufferInfoLayout {
    uint32_t size;
    uint32_t access;
};
struct TextureInfoLayout {
    uint8_t flags;  // bit 0: `layout` is set
    uint8_t storageDimension;
    uint16_t tileMode;
    uint16_t swizzle;
    uint16_t mipCount;
    uint32_t samples;
    uint32_t format;
    uint32_t access;
    uint32_t width, height, depth;
    uint32_t arrayLength;
    uint32_t layout;  // 0x24: bits 0-2 the block height, bits 4-6 the block depth, as powers of two
};
struct TextureViewInfoLayout {
    uint8_t dimension;
    uint8_t depthStencilMode;
    uint8_t reserved02[2];
    uint32_t format;
    uint8_t channels[4];
    uint8_t reserved0c[4];
    uint16_t firstLevel, levelCount;  // 0x10
    uint8_t reserved14[0xc];
    uint32_t firstLayer, layerCount;  // 0x20
    uint8_t reserved28[8];
    const void* texture;  // 0x30
};
struct TargetViewInfoLayout {
    uint8_t dimension;
    uint8_t reserved01;
    uint16_t level;
    uint32_t format;
    uint32_t firstLayer, layerCount;
    uint8_t reserved10[8];
    const void* texture;  // 0x18
};
struct SamplerInfoLayout {
    uint8_t address[3];
    uint8_t comparison;
    uint8_t borderColor;
    uint8_t maxAnisotropy;
    uint16_t filterMode;
    float minLod, maxLod, lodBias;
};
struct DescriptorPoolInfoLayout {
    uint8_t type;
    uint8_t reserved[3];
    int32_t count;
};
struct SwapChainInfoLayout {
    uint8_t count;
    uint8_t reserved[3];
    uint32_t format;
    int32_t width, height;
};
struct BlendTargetLayout {
    uint8_t flags;  // bit 0: blends
    uint8_t sourceColor, destinationColor, colorFunction;
    uint8_t sourceAlpha, destinationAlpha, alphaFunction;
    uint8_t channelMask;
    uint8_t reserved[0x18];
};
static_assert(sizeof(BlendTargetLayout) == sizeof(BlendTargetStateInfo), "BlendTargetLayout");
struct BlendStateInfoLayout {
    uint8_t count;
    uint8_t logicOperation;
    uint16_t flags;
    float constant[4];
    uint8_t reserved[4];
    const BlendTargetLayout* targets;  // 0x18
};
struct StencilStateInfoLayout {
    uint8_t stencilFail, depthFail, pass, comparison;
    uint8_t reference;
    uint8_t reserved[11];
};
struct DepthStencilStateInfoLayout {
    uint8_t depthComparison;
    uint8_t readMask, writeMask;
    uint8_t reserved3;
    uint16_t flags;  // bit 0 tests the depth, 1 writes it, 2 tests the stencil
    uint8_t reserved6[2];
    StencilStateInfoLayout stencil[2];  // front, back
};
struct RasterizerStateInfoLayout {
    uint8_t fillMode, frontFace, cullMode, topologyType;
    uint16_t flags;
};
struct VertexAttributeInfoLayout {
    uint8_t semanticIndex;
    uint8_t reserved1;
    int16_t slot;
    uint16_t buffer;
    uint8_t reserved6[2];
    uint32_t offset;
    uint32_t format;
    const char* name;
    uint8_t reserved18[0x10];
};
static_assert(sizeof(VertexAttributeInfoLayout) == sizeof(VertexAttributeStateInfo), "VertexAttributeInfoLayout");
struct VertexBufferInfoLayout {
    int32_t stride;
    uint32_t divisor;
    uint8_t reserved[8];
};
static_assert(sizeof(VertexBufferInfoLayout) == sizeof(VertexBufferStateInfo), "VertexBufferInfoLayout");
struct VertexStateInfoLayout {
    uint16_t attributeCount, bufferCount;
    uint8_t reserved4[4];
    const VertexAttributeInfoLayout* attributes;
    const VertexBufferInfoLayout* buffers;
};
struct ViewportInfoLayout {
    float x, y, width, height;
    float nearDepth, farDepth;
};
struct ViewportScissorStateInfoLayout {
    uint8_t flags;
    uint8_t reserved1;
    uint16_t viewportCount, scissorCount;
    uint8_t reserved6[2];
    const ViewportInfoLayout* viewports;
    const int32_t* scissors;
};

// --- Objects ---

/** The first 0x20 bytes are where the game expects them (EffectDrawObj binds the parts by hand). */
struct BlendStateLayout {
    uint64_t* targets;     // 0x00: an NVNblendState for each target
    uint32_t colorState;   // 0x08
    uint32_t channelMask;  // 0x0c
    float constant[4];     // 0x10
    uint8_t count;         // 0x20
    uint8_t state;
};
static_assert(sizeof(BlendStateLayout) == sizeof(BlendState), "BlendStateLayout");

struct VertexBufferLayout {
    int32_t stride;
    uint32_t divisor;
};
struct VertexStateLayout {
    uint8_t state;
    uint8_t attributeCount, bufferCount;
    uint8_t reserved[0xc - 3];
    uint32_t memorySize;
    void* memory;  // 0x10: the attributes (vk::VertexAttribute), then the buffers
};
static_assert(offsetof(VertexStateLayout, memory) == 0x10, "VertexStateLayout");

}  // namespace gfx
}  // namespace nn
