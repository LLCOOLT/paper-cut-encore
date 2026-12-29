#pragma once
// The NVN objects of the port: what the game's pointers to NVN things lead to. nn::gfx's objects hold these, at the
// places where the console's SDK holds its own (docs/GRAPHICS.md).

#include <mutex>
#include <vector>

#include "../../../host/src/vulkan/renderer.h"
#include "../../../host/src/vulkan/state_bits.h"
#include "nn/gfx/gfx_Nvn.h"

struct NVNdevice {
    int depthMode;
};

struct NVNbuffer {
    pce::vk::MemoryPool* pool;
    uint64_t address;
    uint64_t size;
};

struct NVNtexture {
    pce::vk::Texture* texture;  // holds a reference
};

struct NVNcommandBuffer {
    pce::vk::CommandStream* recording;  // both hold a reference
    pce::vk::CommandStream* finished;
};

struct NVNqueue {
    NVNdevice* device;
};

struct NVNwindow {
    pce::vk::ScanBuffers buffers;
};

namespace pce {
namespace nvn {

inline vk::Renderer& Renderer() { return vk::Renderer::Get(); }

/** The one device there is. */
NVNdevice* GetDevice();

/** A view as it is in an NVNtextureView; the texture as a whole for null. */
inline vk::ViewDescription ViewOf(const NVNtextureView* view) {
    vk::ViewDescription result;
    if (view != nullptr) {
        memcpy(static_cast<void*>(&result), view, sizeof(result));
    }
    return result;
}
inline void StoreView(NVNtextureView* to, const vk::ViewDescription& view) {
    memset(to, 0, sizeof(*to));
    memcpy(to, &view, sizeof(view));
}
static_assert(sizeof(vk::ViewDescription) <= sizeof(NVNtextureView), "a view fits");

vk::SamplerDescription& SamplerOf(NVNsampler* sampler);
const vk::SamplerDescription& SamplerOf(const NVNsampler* sampler);

/** Writes one record into what `commandBuffer` is recording. */
template <class T>
T& Push(NVNcommandBuffer* commandBuffer, vk::Op op) {
    return commandBuffer->recording->Push<T>(op);
}
inline void PushWord(NVNcommandBuffer* commandBuffer, vk::Op op, uint32_t value) {
    Push<vk::CmdWord>(commandBuffer, op).value = value;
}

void InitializeCommandBuffer(NVNcommandBuffer* commandBuffer);
void FinalizeCommandBuffer(NVNcommandBuffer* commandBuffer);
void BeginCommandBuffer(NVNcommandBuffer* commandBuffer);
void EndCommandBuffer(NVNcommandBuffer* commandBuffer);

/** Puts a texture's view in a slot of a pool, and takes a texture out of all slots it is in. */
void RegisterTexture(vk::DescriptorPool* pool, int index, vk::Texture* texture, const vk::ViewDescription& view);
void ReleaseTexture(NVNtexture* texture);

void SetRenderTargets(NVNcommandBuffer* commandBuffer, int count, const NVNtexture* const* colors,
                      const NVNtextureView* const* views, const NVNtexture* depth, const NVNtextureView* depthView);

/** The handle a shader's slot takes: the texture's index and the sampler's. */
const uint32_t NO_SAMPLER = 0xfff;
inline uint64_t MakeHandle(uint32_t texture, uint32_t sampler) { return texture | uint64_t(sampler) << 20; }

}  // namespace nvn
}  // namespace pce
