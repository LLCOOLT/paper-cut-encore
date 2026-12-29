// nn::gfx's objects, all but the command buffer: thin covers of the NVN objects in nvn.h. The places the game reads
// from outside are the console's (docs/GRAPHICS.md lists them).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>

#include "../g3d/binary_file.h"
#include "layout.h"
#include "nn/gfx/gfx_DescriptorPool.h"
#include "nn/gfx/gfx_Device.h"
#include "nn/gfx/gfx_Initialize.h"
#include "nn/gfx/gfx_Queue.h"
#include "nn/gfx/gfx_SwapChain.h"
#include "nvn.h"
#include "pce/pool_memory.h"

namespace nn {
namespace gfx {

using namespace pce;
using nvn::Renderer;

template <class T>
static void Zero(T* object) {
    memset(static_cast<void*>(object), 0, sizeof(T));
}

// --- Device ---

template <>
TDevice<DefaultApi>::TDevice() {
    Zero(this);
}
template <>
void TDevice<DefaultApi>::Initialize(const DeviceInfo&) {
    if (!Renderer().Initialize()) {
        fprintf(stderr, "No graphics card with Vulkan 1.3 was found, or its driver is too old.\n");
        abort();
    }
    m_pNvnDevice = nvn::GetDevice();
}

// --- Memory pools ---

// A page: what Vulkan imports is whole pages.
static const size_t POOL_ALIGNMENT = 0x1000;

struct PoolLayout {
    vk::MemoryPool* pool;
};
// Four functions below are templates that are then instantiated, not specializations: the inline functions of
// ResTextureFile in the game's header use them before they could be specialized.
static vk::MemoryPool*& PoolOf(TMemoryPool<DefaultApi>* pool) { return reinterpret_cast<PoolLayout*>(pool)->pool; }

template <>
TMemoryPool<DefaultApi>::TMemoryPool() {
    Zero(this);
}
template <>
TMemoryPool<DefaultApi>::~TMemoryPool() {}
template <>
size_t TMemoryPool<DefaultApi>::GetPoolMemoryAlignment(TDevice<DefaultApi>*, const MemoryPoolInfo&) {
    return POOL_ALIGNMENT;
}
template <>
size_t TMemoryPool<DefaultApi>::GetPoolMemorySizeGranularity(TDevice<DefaultApi>*, const MemoryPoolInfo&) {
    return POOL_ALIGNMENT;
}
template <class TTarget>
void TMemoryPool<TTarget>::Initialize(TDevice<TTarget>*, const MemoryPoolInfo& info) {
    const auto& from = View<MemoryPoolInfoLayout>(info);
    PoolOf(this) = Renderer().memory.CreatePool(from.memory, from.size, from.properties);
}
template void TMemoryPool<DefaultApi>::Initialize(TDevice<DefaultApi>*, const MemoryPoolInfo& info);
template <class TTarget>
void TMemoryPool<TTarget>::Finalize(TDevice<TTarget>*) {
    if (PoolOf(this) != nullptr) {
        Renderer().memory.DestroyPool(PoolOf(this));
        PoolOf(this) = nullptr;
    }
}
template void TMemoryPool<DefaultApi>::Finalize(TDevice<DefaultApi>*);
}  // namespace gfx
}  // namespace nn

namespace pce {
namespace gfx {
void* TakePoolMemory(size_t size, size_t alignment) { return vk::Renderer::Get().memory.TakeShared(size, alignment); }
bool IsPoolMemory(const void* memory) { return vk::Renderer::Get().memory.IsShared(memory); }
}  // namespace gfx
}  // namespace pce

namespace nn {
namespace gfx {

// --- Buffers ---

struct BufferLayout {
    uint8_t state;
    NVNbuffer* nvn;  // 0x08
    NVNbuffer buffer;
};
static_assert(sizeof(BufferLayout) <= sizeof(TBuffer<DefaultApi>), "fits");
static BufferLayout& Data(TBuffer<DefaultApi>* buffer) { return *reinterpret_cast<BufferLayout*>(buffer); }

template <>
TBuffer<DefaultApi>::TBuffer() {
    Zero(this);
}
template <>
TBuffer<DefaultApi>::~TBuffer() {}
template <>
size_t TBuffer<DefaultApi>::GetBufferAlignment(TDevice<DefaultApi>*, const BufferInfo& info) {
    // The most any graphics card asks for what shaders read; NVIDIA's take 64 and 16 bytes.
    const uint32_t access = View<BufferInfoLayout>(info).access;
    return (access & (GpuAccess_ConstantBuffer | GpuAccess_UnorderedAccessBuffer)) != 0 ? 0x100 : 0x20;
}
template <>
void TBuffer<DefaultApi>::Initialize(TDevice<DefaultApi>*, const BufferInfo& info, TMemoryPool<DefaultApi>* pool,
                                     ptrdiff_t offset, size_t) {
    BufferLayout& data = Data(this);
    data.buffer.pool = PoolOf(pool);
    data.buffer.address = reinterpret_cast<uint64_t>(data.buffer.pool->memory) + offset;
    data.buffer.size = info.GetSize();
    data.nvn = &data.buffer;
    data.state = 1;
    Renderer().memory.AddBuffer(data.buffer.pool, data.buffer.address, data.buffer.size);
}
template <>
void TBuffer<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    BufferLayout& data = Data(this);
    if (data.state != 0) {
        Renderer().memory.RemoveBuffer(data.buffer.pool, data.buffer.address);
        data.state = 0;
    }
}
template <>
void* TBuffer<DefaultApi>::Map() {
    return reinterpret_cast<void*>(Data(this).buffer.address);
}
template <>
void TBuffer<DefaultApi>::Unmap() {}
template <>
void TBuffer<DefaultApi>::FlushMappedRange(ptrdiff_t, size_t) {}  // the GPU reads the CPU's caches
template <>
void TBuffer<DefaultApi>::GetGpuAddress(GpuAddress* address) const {
    address->ToData()->value = Data(const_cast<TBuffer*>(this)).buffer.address;
    address->ToData()->reserved = 0;
}

// --- Textures ---

struct TextureLayout {
    uint8_t state;
    NVNtexture* nvn;  // 0x08
    NVNtexture texture;
};
static_assert(sizeof(TextureLayout) <= sizeof(TTexture<DefaultApi>), "fits");

struct TextureViewLayout {
    uint8_t state;
    NVNtexture* texture;    // 0x08
    NVNtextureView* view;   // 0x10
    NVNtextureView storage;
};
static_assert(sizeof(TextureViewLayout) <= 0x40, "before the user pointer");

static vk::TextureDescription DescriptionOf(const TextureInfo& object) {
    const auto& info = View<TextureInfoLayout>(object);
    vk::TextureDescription d;
    d.format = info.format;
    d.gpuAccess = info.access;
    d.storageDimension = info.storageDimension;
    d.width = std::max(info.width, 1u);
    d.height = std::max(info.height, 1u);
    d.depth = info.storageDimension == ImageStorageDimension_3d ? std::max(info.depth, 1u) : 1;
    d.layers = std::max(info.arrayLength, 1u);
    d.levels = std::max<uint32_t>(info.mipCount, 1);
    d.samples = std::max(info.samples, 1u);
    if ((info.flags & 1) != 0) {
        // Files say how their pictures are laid out.
        d.gobHeightLog2 = info.layout & 7;
        d.gobDepthLog2 = info.layout >> 4 & 7;
    }
    return d;
}

template <>
TTexture<DefaultApi>::TTexture() {
    Zero(this);
}
template <>
TTexture<DefaultApi>::~TTexture() {}
template <>
void TTexture<DefaultApi>::CalculateMipDataSizeAndAlignment(size_t* size, size_t* alignment, TDevice<DefaultApi>*,
                                                            const TextureInfo& info) {
    const vk::TileLayout layout = vk::LayoutOf(DescriptionOf(info));
    *size = layout.size;
    *alignment = layout.alignment;
}
template <>
size_t TTexture<DefaultApi>::CalculateMipDataSize(TDevice<DefaultApi>*, const TextureInfo& info) {
    return vk::LayoutOf(DescriptionOf(info)).size;
}
template <>
size_t TTexture<DefaultApi>::CalculateMipDataAlignment(TDevice<DefaultApi>*, const TextureInfo& info) {
    return vk::LayoutOf(DescriptionOf(info)).alignment;
}
namespace detail {
template <>
void TextureImpl<DefaultApi>::Initialize(DeviceImpl<DefaultApi>*, const TextureInfo& info, MemoryPoolImpl<DefaultApi>* object,
                                         ptrdiff_t offset, size_t) {
    vk::MemoryPool* pool = PoolOf(reinterpret_cast<TMemoryPool<DefaultApi>*>(object));
    const vk::TextureDescription description = DescriptionOf(info);
    // The compressible pool and everything that is drawn into start as whatever was in the memory before.
    const bool hasContents = (pool->properties & vk::POOL_COMPRESSIBLE) == 0 &&
                             (description.gpuAccess & (vk::ACCESS_COLOR | vk::ACCESS_DEPTH)) == 0;
    TextureLayout& data = *reinterpret_cast<TextureLayout*>(this);
    data.texture.texture = new vk::Texture(description, pool->memory + offset, hasContents);
    data.nvn = &data.texture;
    data.state = 1;
}
}  // namespace detail
template <class TTarget>
void TTexture<TTarget>::Finalize(TDevice<TTarget>*) {
    TextureLayout& data = *reinterpret_cast<TextureLayout*>(this);
    if (data.state != 0) {
        nvn::ReleaseTexture(&data.texture);
        data.state = 0;
    }
}
template void TTexture<DefaultApi>::Finalize(TDevice<DefaultApi>*);

/** The view, or the whole texture's format and size where the description leaves them open. */
static void StoreTextureView(TextureViewLayout* data, const void* texture, const vk::ViewDescription& view) {
    data->texture = const_cast<NVNtexture*>(&static_cast<const TextureLayout*>(texture)->texture);
    data->view = &data->storage;
    nvn::StoreView(&data->storage, view);
    data->state = 1;
}

template <>
TTextureView<DefaultApi>::TTextureView() {
    Zero(this);
}
template <>
TTextureView<DefaultApi>::~TTextureView() {}
namespace detail {
template <>
void TextureViewImpl<DefaultApi>::Initialize(DeviceImpl<DefaultApi>*, const TextureViewInfo& info) {
    const auto& from = View<TextureViewInfoLayout>(info);
    vk::ViewDescription view;
    view.format = static_cast<uint16_t>(from.format);
    view.dimension = from.dimension;
    view.readsStencil = from.depthStencilMode == DepthStencilFetchMode_StencilIndex;
    view.level = static_cast<uint8_t>(from.firstLevel);
    view.levelCount = static_cast<uint8_t>(from.levelCount);
    view.layer = static_cast<uint16_t>(from.firstLayer);
    view.layerCount = static_cast<uint16_t>(from.layerCount);
    memcpy(view.swizzle, from.channels, 4);
    StoreTextureView(reinterpret_cast<TextureViewLayout*>(this), from.texture, view);
}
}  // namespace detail
template <class TTarget>
void TTextureView<TTarget>::Finalize(TDevice<TTarget>*) {
    reinterpret_cast<TextureViewLayout*>(this)->state = 0;
}
template void TTextureView<DefaultApi>::Finalize(TDevice<DefaultApi>*);

static void InitializeTargetView(void* object, const TargetViewInfo& info) {
    const auto& from = View<TargetViewInfoLayout>(info);
    vk::ViewDescription view;
    view.format = static_cast<uint16_t>(from.format);
    view.dimension = from.dimension;
    view.level = static_cast<uint8_t>(from.level);
    view.levelCount = 1;
    view.layer = static_cast<uint16_t>(from.firstLayer);
    view.layerCount = static_cast<uint16_t>(from.layerCount);
    StoreTextureView(static_cast<TextureViewLayout*>(object), from.texture, view);
}
template <>
TColorTargetView<DefaultApi>::TColorTargetView() {
    Zero(this);
}
template <>
TColorTargetView<DefaultApi>::~TColorTargetView() {}
template <>
void TColorTargetView<DefaultApi>::Initialize(TDevice<DefaultApi>*, const ColorTargetViewInfo& info) {
    InitializeTargetView(this, info);
}
template <>
void TColorTargetView<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    reinterpret_cast<TextureViewLayout*>(this)->state = 0;
}
template <>
TDepthStencilView<DefaultApi>::TDepthStencilView() {
    Zero(this);
}
template <>
TDepthStencilView<DefaultApi>::~TDepthStencilView() {}
template <>
void TDepthStencilView<DefaultApi>::Initialize(TDevice<DefaultApi>*, const DepthStencilViewInfo& info) {
    InitializeTargetView(this, info);
}
template <>
void TDepthStencilView<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    reinterpret_cast<TextureViewLayout*>(this)->state = 0;
}

ResTextureFile* ResTextureFile::ResCast(void* file) {
    if (!pce::g3d::RelocateBinaryFile(file, "BNTX")) {
        vk::Log("A texture file is damaged");
        return nullptr;
    }
    return static_cast<ResTextureFile*>(file);
}

// --- Samplers ---

template <>
TSampler<DefaultApi>::TSampler() {
    Zero(this);
}
template <>
TSampler<DefaultApi>::~TSampler() {}
template <>
void TSampler<DefaultApi>::Initialize(TDevice<DefaultApi>*, const SamplerInfo& info) {
    const auto& from = View<SamplerInfoLayout>(info);
    Data* data = ToData();
    data->pNvnSampler = reinterpret_cast<NVNsampler*>(data->nvnSampler);
    memset(data->nvnSampler, 0, sizeof(data->nvnSampler));
    vk::SamplerDescription d;
    // Two bits each, 1 nearest and 2 linear.
    const int mip = from.filterMode & 3, mag = from.filterMode >> 2 & 3, min = from.filterMode >> 4 & 3;
    d.minFilter = static_cast<uint8_t>((min == 2 ? 1 : 0) + (mip == 2 ? 4 : mip == 1 ? 2 : 0));
    d.magFilter = mag == 2;
    memcpy(d.wrap, from.address, 3);  // the numbers are Vulkan's
    d.minLod = from.minLod;
    d.maxLod = from.maxLod;
    d.lodBias = from.lodBias;
    d.maxAnisotropy = (from.filterMode & 0x40) != 0 ? std::max<float>(from.maxAnisotropy, 1.0f) : 1.0f;
    d.compareFunction = from.comparison;
    if (from.borderColor == TextureBorderColorType_White) {
        std::fill(d.border, d.border + 4, 1.0f);
    } else if (from.borderColor == TextureBorderColorType_OpaqueBlack) {
        d.border[3] = 1.0f;
    }
    nvn::SamplerOf(data->pNvnSampler) = d;
    data->state = 1;
}
template <>
void TSampler<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    ToData()->state = 0;
}

// --- Descriptor pools ---

static vk::DescriptorPool* PoolOf(const TDescriptorPool<DefaultApi>* pool) {
    return static_cast<vk::DescriptorPool*>(const_cast<TDescriptorPool<DefaultApi>*>(pool)->ToData()->pNvnPool);
}

template <>
TDescriptorPool<DefaultApi>::TDescriptorPool() {
    Zero(this);
}
template <>
size_t TDescriptorPool<DefaultApi>::GetDescriptorPoolMemorySize(TDevice<DefaultApi>*, const DescriptorPoolInfo& info) {
    return size_t(View<DescriptorPoolInfoLayout>(info).count) * 32;  // as on the console; not used
}
template <>
size_t TDescriptorPool<DefaultApi>::GetDescriptorPoolMemoryAlignment(TDevice<DefaultApi>*, const DescriptorPoolInfo&) {
    return 32;
}
template <>
void TDescriptorPool<DefaultApi>::Initialize(TDevice<DefaultApi>*, const DescriptorPoolInfo& info, TMemoryPool<DefaultApi>*,
                                             ptrdiff_t, size_t) {
    const auto& from = View<DescriptorPoolInfoLayout>(info);
    vk::DescriptorPool* pool = new vk::DescriptorPool;
    pool->isSamplers = from.type == DescriptorPoolType_Sampler;
    if (pool->isSamplers) {
        pool->samplers.resize(from.count);
    } else {
        pool->textures.resize(from.count);
    }
    ToData()->pNvnPool = pool;
}
template <>
void TDescriptorPool<DefaultApi>::BeginUpdate() {}
template <>
void TDescriptorPool<DefaultApi>::EndUpdate() {}
template <>
void TDescriptorPool<DefaultApi>::SetTextureView(s32 index, const TTextureView<DefaultApi>* object) {
    const auto* view = reinterpret_cast<const TextureViewLayout*>(object);
    nvn::RegisterTexture(PoolOf(this), index, view->texture->texture, nvn::ViewOf(view->view));
}
template <>
void TDescriptorPool<DefaultApi>::SetImage(s32 index, const TTextureView<DefaultApi>* view) {
    SetTextureView(index, view);
}
template <>
void TDescriptorPool<DefaultApi>::GetDescriptorSlot(DescriptorSlot* slot, s32 index) const {
    slot->ToData()->value = static_cast<u64>(index);
}
template <>
s32 TDescriptorPool<DefaultApi>::GetDescriptorSlotIndex(const DescriptorSlot& slot) const {
    return slot.GetIndex();
}

// --- States ---

namespace detail {

template <>
BlendStateImpl<DefaultApi>::BlendStateImpl() {
    Zero(this);
}
template <>
BlendStateImpl<DefaultApi>::~BlendStateImpl() {}
template <>
size_t BlendStateImpl<DefaultApi>::GetRequiredMemorySize(const BlendStateInfo& info) {
    return View<BlendStateInfoLayout>(info).count * sizeof(NVNblendState);
}
template <>
void BlendStateImpl<DefaultApi>::SetMemory(void* memory, size_t) {
    reinterpret_cast<BlendStateLayout*>(this)->targets = static_cast<uint64_t*>(memory);
}
template <>
void* BlendStateImpl<DefaultApi>::GetMemory() {
    return reinterpret_cast<BlendStateLayout*>(this)->targets;
}
template <>
void BlendStateImpl<DefaultApi>::Initialize(DeviceImpl<DefaultApi>*, const BlendStateInfo& info) {
    using vk::BlendBits;
    const auto& from = View<BlendStateInfoLayout>(info);
    BlendStateLayout& data = *reinterpret_cast<BlendStateLayout*>(this);
    data.count = std::min<uint8_t>(from.count, 8);
    data.colorState = uint32_t(from.logicOperation) << vk::ColorBits::LOGIC_OPERATION;
    if ((from.flags & BlendStateInfo::Flag_LogicOperationEnable) != 0) {
        data.colorState |= 1u << vk::ColorBits::LOGIC_ENABLED;
    }
    data.channelMask = ~0u;
    memcpy(data.constant, from.constant, sizeof(data.constant));
    for (int i = 0; i < data.count; i++) {
        const BlendTargetLayout& target = from.targets[i];
        data.colorState |= (target.flags & 1u) << i;
        data.channelMask = (data.channelMask & ~(0xfu << (4 * i))) | (target.channelMask & 0xfu) << (4 * i);
        data.targets[i] = uint64_t(i) << BlendBits::TARGET | uint64_t(target.sourceColor) << BlendBits::SOURCE_COLOR |
                          uint64_t(target.destinationColor) << BlendBits::DESTINATION_COLOR |
                          uint64_t(target.colorFunction) << BlendBits::COLOR_FUNCTION |
                          uint64_t(target.sourceAlpha) << BlendBits::SOURCE_ALPHA |
                          uint64_t(target.destinationAlpha) << BlendBits::DESTINATION_ALPHA |
                          uint64_t(target.alphaFunction) << BlendBits::ALPHA_FUNCTION;
    }
    data.state = 1;
}
template <>
void BlendStateImpl<DefaultApi>::Finalize(DeviceImpl<DefaultApi>*) {
    reinterpret_cast<BlendStateLayout*>(this)->state = 0;
}

template <>
DepthStencilStateImpl<DefaultApi>::DepthStencilStateImpl() {
    Zero(this);
}
template <>
DepthStencilStateImpl<DefaultApi>::~DepthStencilStateImpl() {}
template <>
void DepthStencilStateImpl<DefaultApi>::Initialize(DeviceImpl<DefaultApi>*, const DepthStencilStateInfo& info) {
    using Bits = vk::DepthStencilBits;
    const auto& from = View<DepthStencilStateInfoLayout>(info);
    uint64_t bits = vk::PutBits<4, 4>(uint64_t(from.flags & 7), from.depthComparison + 1);
    for (int side = 0; side < 2; side++) {
        // NVN counts comparisons and operations from 1.
        const StencilStateInfoLayout& stencil = from.stencil[side];
        bits = Bits::PutSide(bits, side, 0, stencil.comparison + 1);
        bits = Bits::PutSide(bits, side, 1, stencil.stencilFail + 1);
        bits = Bits::PutSide(bits, side, 2, stencil.depthFail + 1);
        bits = Bits::PutSide(bits, side, 3, stencil.pass + 1);
    }
    auto* data = reinterpret_cast<TDepthStencilState<DefaultApi>*>(this)->ToData();
    memcpy(data->nvnDepthStencilState, &bits, sizeof(bits));
    data->nvnStencilValueMask = from.readMask;
    data->nvnStencilMask = from.writeMask;
    data->nvnStencilFrontRef = from.stencil[0].reference;
    data->nvnStencilBackRef = from.stencil[1].reference;
}
template <>
void DepthStencilStateImpl<DefaultApi>::Finalize(DeviceImpl<DefaultApi>*) {}

template <>
RasterizerStateImpl<DefaultApi>::RasterizerStateImpl() {
    Zero(this);
}
template <>
RasterizerStateImpl<DefaultApi>::~RasterizerStateImpl() {}
template <>
void RasterizerStateImpl<DefaultApi>::Initialize(DeviceImpl<DefaultApi>*, const RasterizerStateInfo& info) {
    using State = TRasterizerState<DefaultApi>;
    const auto& from = View<RasterizerStateInfoLayout>(info);
    uint32_t bits = uint32_t(from.cullMode & 3) << vk::PolygonBits::CULL;
    bits |= (from.frontFace == 0 ? 1u : 0u) << vk::PolygonBits::COUNTER_CLOCKWISE;
    bits |= uint32_t(from.fillMode & 3) << vk::PolygonBits::MODE;
    memcpy(m_Storage, &bits, sizeof(bits));
    const bool clips = (from.flags & RasterizerStateInfo::Flag_DepthClipEnable) != 0;
    reinterpret_cast<State*>(this)->GetFlags() = clips ? State::FLAG_DEPTH_CLIP : 0;
}
template <>
void RasterizerStateImpl<DefaultApi>::Finalize(DeviceImpl<DefaultApi>*) {}

template <>
void VertexStateImpl<DefaultApi>::SetMemory(void* memory, size_t size) {
    auto* data = reinterpret_cast<TVertexState<DefaultApi>*>(this)->ToData();
    data->pWorkMemory = memory;
    data->memorySize = static_cast<u32>(size);
}
template <>
void* VertexStateImpl<DefaultApi>::GetMemory() {
    return reinterpret_cast<TVertexState<DefaultApi>*>(this)->ToData()->pWorkMemory;
}

}  // namespace detail

template <>
TVertexState<DefaultApi>::TVertexState() {
    Zero(this);
}
template <>
TVertexState<DefaultApi>::~TVertexState() {}
template <>
size_t TVertexState<DefaultApi>::GetRequiredMemorySize(const VertexStateInfo& info) {
    const auto& from = View<VertexStateInfoLayout>(info);
    return from.attributeCount * sizeof(vk::VertexAttribute) + from.bufferCount * sizeof(VertexBufferLayout);
}
template <>
void TVertexState<DefaultApi>::Initialize(TDevice<DefaultApi>*, const VertexStateInfo& info, const TShader<DefaultApi>*) {
    // The attributes, then the buffers.
    const auto& from = View<VertexStateInfoLayout>(info);
    VertexStateLayout& data = *reinterpret_cast<VertexStateLayout*>(this);
    data.attributeCount = 0;
    auto* attributes = static_cast<vk::VertexAttribute*>(data.memory);
    for (int i = 0; i < from.attributeCount; i++) {
        const VertexAttributeInfoLayout& a = from.attributes[i];
        if (a.slot < 0) {
            continue;  // to be found by its name, which nobody does; or one the shader lacks
        }
        attributes[data.attributeCount++] = {a.format, static_cast<uint16_t>(a.offset), static_cast<uint8_t>(a.buffer),
                                             static_cast<uint8_t>(a.slot)};
    }
    data.bufferCount = static_cast<uint8_t>(from.bufferCount);
    auto* buffers = reinterpret_cast<VertexBufferLayout*>(attributes + data.attributeCount);
    for (int i = 0; i < from.bufferCount; i++) {
        buffers[i] = {from.buffers[i].stride, from.buffers[i].divisor};
    }
    data.state = 1;
}
template <>
void TVertexState<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    ToData()->state = 0;
}

template <>
TViewportScissorState<DefaultApi>::TViewportScissorState() {
    Zero(this);
}
template <>
TViewportScissorState<DefaultApi>::~TViewportScissorState() {}
template <>
size_t TViewportScissorState<DefaultApi>::GetRequiredMemorySize(const ViewportScissorStateInfo&) {
    return 0;  // the first viewport is in the object, and the game never has a second one
}
template <>
void TViewportScissorState<DefaultApi>::SetMemory(void* memory, size_t) {
    ToData()->workMemory = memory;
}
template <>
void TViewportScissorState<DefaultApi>::Initialize(TDevice<DefaultApi>*, const ViewportScissorStateInfo& info) {
    const auto& from = View<ViewportScissorStateInfoLayout>(info);
    Data* data = ToData();
    if (from.viewportCount > 1) {
        vk::LogOnce(0xc000000001, "Only the first of %d viewports is used", from.viewportCount);
    }
    data->viewportCount = from.viewportCount;
    if (from.viewportCount != 0) {
        memcpy(data->viewport, from.viewports, sizeof(data->viewport));
        data->depthRange[0] = from.viewports[0].nearDepth;
        data->depthRange[1] = from.viewports[0].farDepth;
    }
    data->flag = from.flags & ViewportScissorStateInfo::Flag_ScissorEnable;
    if (data->flag != 0 && from.scissorCount != 0) {
        memcpy(data->scissor, from.scissors, sizeof(data->scissor));
    } else {
        data->scissor[0] = data->scissor[1] = 0;
        data->scissor[2] = data->scissor[3] = 0x7fff;
    }
    data->state = 1;
}
template <>
void TViewportScissorState<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    ToData()->state = 0;
}

// --- Fences, semaphores, the queue ---

struct FenceLayout {
    uint8_t state;
    uint64_t serial;  // of the submission it stands for; 0: nothing to wait for
};

template <>
TFence<DefaultApi>::TFence() {
    Zero(this);
}
template <>
void TFence<DefaultApi>::Initialize(TDevice<DefaultApi>*, const FenceInfo&) {
    *reinterpret_cast<FenceLayout*>(this) = {1, 0};
}
template <>
SyncResult TFence<DefaultApi>::Sync(TimeSpan timeout) const {
    const uint64_t serial = reinterpret_cast<const FenceLayout*>(this)->serial;
    const int64_t nanoseconds = timeout.GetNanoSeconds();
    // 0: done, 1: the time is over.
    return static_cast<SyncResult>(Renderer().Wait(serial, nanoseconds < 0 ? 0 : nanoseconds) ? 0 : 1);
}
template <>
TSemaphore<DefaultApi>::TSemaphore() {
    Zero(this);
}
template <>
void TSemaphore<DefaultApi>::Initialize(TDevice<DefaultApi>*, const SemaphoreInfo&) {}

template <>
TQueue<DefaultApi>::TQueue() {
    Zero(this);
}
template <>
void TQueue<DefaultApi>::ExecuteCommand(TCommandBuffer<DefaultApi>* commandBuffer, TFence<DefaultApi>* fence) {
    const NVNcommandBuffer* commands = commandBuffer->GetNvnCommandBuffer();
    if (commands == nullptr || commands->finished == nullptr) {
        vk::Log("A command buffer without commands was submitted");
        return;
    }
    const uint64_t serial = Renderer().Submit(*commands->finished);
    if (fence != nullptr) {
        reinterpret_cast<FenceLayout*>(fence)->serial = serial;
    }
}
template <>
void TQueue<DefaultApi>::Sync() const {
    Renderer().WaitIdle();
}
// Everything goes to one queue in order, and what was submitted is already on its way.
template <>
void TQueue<DefaultApi>::SyncSemaphore(const TSemaphore<DefaultApi>*) {}
template <>
void TQueue<DefaultApi>::Flush() const {}
template <>
void TQueue<DefaultApi>::Present(TSwapChain<DefaultApi>* swapChain, int interval) {
    Renderer().Present(swapChain->GetNvnWindow()->buffers, interval);
}

// --- The swap chain ---

struct SwapChainLayout {
    uint8_t state;
    NVNwindow* window;  // 0x08
    TTexture<DefaultApi>* textures;
    TColorTargetView<DefaultApi>* views;
    uint8_t reserved[0x194 - 0x20];
    int32_t acquired;  // 0x194
};
static_assert(sizeof(SwapChainLayout) == sizeof(TSwapChain<DefaultApi>), "SwapChainLayout");

static TextureInfo ScanBufferInfo(const SwapChainInfo& info) {
    const auto& from = View<SwapChainInfoLayout>(info);
    TextureInfo result;
    result.SetDefault();
    result.SetWidth(from.width);
    result.SetHeight(from.height);
    result.SetImageFormat(static_cast<ImageFormat>(from.format));
    result.SetGpuAccessFlags(GpuAccess_ColorBuffer | GpuAccess_Texture);
    return result;
}
static size_t ScanBufferStride(const TextureInfo& info) {
    size_t size, alignment;
    TTexture<DefaultApi>::CalculateMipDataSizeAndAlignment(&size, &alignment, nullptr, info);
    return (size + POOL_ALIGNMENT - 1) / POOL_ALIGNMENT * POOL_ALIGNMENT;
}

template <>
TSwapChain<DefaultApi>::TSwapChain() {
    Zero(this);
}
template <>
size_t TSwapChain<DefaultApi>::CalculateScanBufferSize(TDevice<DefaultApi>*, const SwapChainInfo& info) {
    return ScanBufferStride(ScanBufferInfo(info)) * View<SwapChainInfoLayout>(info).count;
}
template <>
size_t TSwapChain<DefaultApi>::CalculateScanBufferAlignment(TDevice<DefaultApi>*, const SwapChainInfo&) {
    return POOL_ALIGNMENT;
}
template <>
void TSwapChain<DefaultApi>::Initialize(TDevice<DefaultApi>* device, const SwapChainInfo& info, TMemoryPool<DefaultApi>* pool,
                                        ptrdiff_t offset, size_t size) {
    // Ordinary textures: they are copied to the window when they are presented.
    SwapChainLayout& data = *reinterpret_cast<SwapChainLayout*>(this);
    const int count = View<SwapChainInfoLayout>(info).count;
    const TextureInfo textureInfo = ScanBufferInfo(info);
    data.window = new NVNwindow;
    data.textures = new TTexture<DefaultApi>[count];
    data.views = new TColorTargetView<DefaultApi>[count];
    for (int i = 0; i < count; i++) {
        const size_t stride = ScanBufferStride(textureInfo);
        data.textures[i].Initialize(device, textureInfo, pool, offset + i * stride, stride);
        ColorTargetViewInfo viewInfo;
        viewInfo.SetDefault();
        viewInfo.SetImageFormat(textureInfo.GetImageFormat());
        viewInfo.SetTexturePtr(&data.textures[i]);
        data.views[i].Initialize(device, viewInfo);
        data.window->buffers.textures.emplace_back(data.textures[i].ToData()->pNvnTexture->texture);
    }
    data.state = 1;
}
template <>
void TSwapChain<DefaultApi>::GetScanBuffers(TTexture<DefaultApi>** buffers, int count) {
    const SwapChainLayout& data = *reinterpret_cast<SwapChainLayout*>(this);
    for (int i = 0; i < count; i++) {
        buffers[i] = &data.textures[i];
    }
}
template <>
void TSwapChain<DefaultApi>::GetScanBufferViews(TColorTargetView<DefaultApi>** views, int count) {
    const SwapChainLayout& data = *reinterpret_cast<SwapChainLayout*>(this);
    for (int i = 0; i < count; i++) {
        views[i] = &data.views[i];
    }
}
template <>
AcquireScanBufferResult TSwapChain<DefaultApi>::AcquireNextScanBufferIndex(int* index, TSemaphore<DefaultApi>*,
                                                                           TFence<DefaultApi>* fence) {
    SwapChainLayout& data = *reinterpret_cast<SwapChainLayout*>(this);
    vk::ScanBuffers& buffers = data.window->buffers;
    buffers.acquired = buffers.next;
    buffers.next = (buffers.next + 1) % static_cast<int>(buffers.textures.size());
    data.acquired = buffers.acquired;
    *index = buffers.acquired;
    if (fence != nullptr) {
        // The copy to the window is on the same queue: the buffer can be drawn into at once.
        reinterpret_cast<FenceLayout*>(fence)->serial = 0;
    }
    return static_cast<AcquireScanBufferResult>(0);
}

}  // namespace gfx
}  // namespace nn
