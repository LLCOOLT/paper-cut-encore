#pragma once
// What the tests share: checks, and the set-up of the graphics layer the way gfx::Manager does it.

#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <functional>
#include <algorithm>
#include <vector>

#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_DescriptorPool.h"
#include "nn/gfx/gfx_Device.h"
#include "nn/gfx/gfx_Initialize.h"
#include "nn/gfx/gfx_Nvn.h"
#include "nn/gfx/gfx_Queue.h"
#include "nn/gfx/gfx_Sampler.h"
#include "nn/gfx/gfx_State.h"
#include "nn/gfx/gfx_SwapChain.h"
#include "nn/gfx/gfx_Texture.h"
#include "pce/gfx.h"
#include "test_shaders.h"

extern int g_Failures;
#define CHECK(condition, ...)                                   \
    do {                                                        \
        if (!(condition)) {                                     \
            g_Failures++;                                       \
            printf("  FAILED %s:%d: ", __FILE__, __LINE__);     \
            printf(__VA_ARGS__);                                \
            printf("\n");                                       \
        }                                                       \
    } while (0)

// manager.cpp declares it for itself.
namespace gfx {
extern void (*pfnc_nvnSamplerPoolRegisterSampler)(const void* samplerPool, int id, const NVNsampler* sampler);
}

using namespace nn::gfx;

/** A memory pool with an allocator that only goes up. */
struct Pool {
    MemoryPool pool;
    uint8_t* memory;
    size_t size, used = 0;
    Pool(Device* device, int properties, size_t poolSize) : size(poolSize) {
        memory = static_cast<uint8_t*>(_aligned_malloc(size, 0x10000));
        memset(memory, 0xcd, size);
        MemoryPoolInfo info;
        info.SetDefault();
        info.SetMemoryPoolProperty(properties);
        info.SetPoolMemory(memory, size);
        pool.Initialize(device, info);
    }
    ptrdiff_t Allocate(size_t bytes, size_t alignment) {
        used = (used + alignment - 1) / alignment * alignment;
        ptrdiff_t at = used;
        used += bytes;
        if (used > size) {
            printf("the test's pool is too small\n");
            exit(1);
        }
        return at;
    }
};

struct TestTexture {
    Texture texture;
    TextureView view;
    ColorTargetView color;
    DepthStencilView depth;
    TextureInfo info;
    DescriptorSlot slot;
    uint8_t* memory;
    size_t size;
};

struct Screen {
    Device device;
    Queue queue;
    Pool *visible, *invisible;
    DescriptorPool textures, samplers;
    CommandBuffer commands;
    Fence fence;
    int nextTexture = 256, nextSampler = 256;

    explicit Screen(bool validation = true);
    ~Screen() {}

    Buffer* MakeBuffer(const void* data, size_t size, int access, Pool* pool = nullptr);
    /** `fill` writes the texture's memory before anything uses it. */
    TestTexture* MakeTexture(ImageFormat format, int width, int height, int access, int levels = 1, int layers = 1,
                             int depth = 1, Pool* pool = nullptr);
    void MakeView(TestTexture* texture, ImageFormat format, ImageDimension dimension, int level, int levels, int layer,
                  int layers, const int* channels = nullptr);
    DescriptorSlot MakeSampler(FilterMode filter, TextureAddressMode address = TextureAddressMode_ClampToEdge);

    void Begin();
    /** Ends, submits and waits. */
    void Run();
    /** Targets, viewport and scissor over all of `color`, no blending, no depth test, no culling. */
    void SetTarget(TestTexture* color, TestTexture* depth = nullptr);
    void SetViewport(float x, float y, float width, float height, CommandBuffer* to = nullptr);
    void SetBlend(const std::function<void(BlendTargetStateInfo&)>& setup, CommandBuffer* to = nullptr);
    void SetDepth(const std::function<void(DepthStencilStateInfo&)>& setup, CommandBuffer* to = nullptr);
    void SetRaster(const std::function<void(RasterizerStateInfo&)>& setup, CommandBuffer* to = nullptr);
    /** Binds a buffer of vertices with float attributes of these sizes in a row. */
    void SetVertices(Buffer* buffer, const std::vector<int>& sizes, CommandBuffer* to = nullptr);

    std::vector<uint8_t> Read(TestTexture* texture, int bytesPerTexel, int level = 0, int layer = 0);
};

/** A shader of SPIR-V words, for the ShaderSource that Screen sets: the "code" is the SPIR-V. */
template <size_t V, size_t P>
const TShader<DefaultApi>* MakeShader(const uint32_t (&vertex)[V], const uint32_t (&pixel)[P]) {
    pce::gfx::ShaderCode stages[6];
    stages[0] = {vertex, sizeof(vertex), nullptr, 0};
    stages[4] = {pixel, sizeof(pixel), nullptr, 0};
    return static_cast<const TShader<DefaultApi>*>(pce::gfx::CreateShader(stages));
}
template <size_t C>
const TShader<DefaultApi>* MakeComputeShader(const uint32_t (&code)[C]) {
    pce::gfx::ShaderCode stages[6];
    stages[5] = {code, sizeof(code), nullptr, 0};
    return static_cast<const TShader<DefaultApi>*>(pce::gfx::CreateShader(stages));
}

/** Prints the result; what main returns. */
int Finish();
