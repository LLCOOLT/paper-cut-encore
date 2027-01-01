// The NVN functions the game calls itself. On the console it asks the driver for each by name and keeps the pointers;
// here the pointers are filled in from the start.

#include "nvn.h"

#include <string.h>

#include <algorithm>

#include "nv/nv_Graphics.h"
#include "pce/in_between.h"

using namespace pce;
using namespace pce::nvn;

// Not 0 would let the game write into the console's state objects without asking the functions below.
int nvnPrivate0 = 0;

namespace nv {

// The driver takes its own memory.
void SetGraphicsAllocator(AllocateFunction, FreeFunction, ReallocateFunction, void*) {}
void InitializeGraphics(void*, size_t) {}

}  // namespace nv

namespace pce {
namespace nvn {

NVNdevice* GetDevice() {
    static NVNdevice s_Device = {};
    return &s_Device;
}

static_assert(sizeof(vk::SamplerDescription) <= sizeof(NVNsampler), "a sampler fits");
vk::SamplerDescription& SamplerOf(NVNsampler* sampler) { return *reinterpret_cast<vk::SamplerDescription*>(sampler); }
const vk::SamplerDescription& SamplerOf(const NVNsampler* sampler) {
    return *reinterpret_cast<const vk::SamplerDescription*>(sampler);
}

void InitializeCommandBuffer(NVNcommandBuffer* commandBuffer) {
    commandBuffer->recording = new vk::CommandStream;
    commandBuffer->finished = nullptr;
}

void FinalizeCommandBuffer(NVNcommandBuffer* commandBuffer) {
    if (commandBuffer->recording != nullptr) {
        commandBuffer->recording->Release();
    }
    if (commandBuffer->finished != nullptr) {
        commandBuffer->finished->Release();
    }
    commandBuffer->recording = commandBuffer->finished = nullptr;
}

void BeginCommandBuffer(NVNcommandBuffer* commandBuffer) {
    if (commandBuffer->recording == nullptr) {
        // The list of the time before, unless a command buffer that calls it still has it.
        vk::CommandStream* last = commandBuffer->finished;
        commandBuffer->finished = nullptr;
        if (last != nullptr && last->IsShared()) {
            last->Release();
            last = nullptr;
        }
        commandBuffer->recording = last != nullptr ? last : new vk::CommandStream;
    }
    commandBuffer->recording->Clear();
}

void EndCommandBuffer(NVNcommandBuffer* commandBuffer) {
    if (commandBuffer->finished != nullptr) {
        commandBuffer->finished->Release();
    }
    commandBuffer->finished = commandBuffer->recording;
    commandBuffer->recording = nullptr;
}

// Which slots each texture is in is only needed when it goes away; one lock for all of them is enough.
static std::mutex s_SlotMutex;

void RegisterTexture(vk::DescriptorPool* pool, int index, vk::Texture* texture, const vk::ViewDescription& view) {
    std::lock_guard<std::mutex> slots(s_SlotMutex);
    std::lock_guard<std::mutex> lock(pool->mutex);
    if (index < 0 || static_cast<size_t>(index) >= pool->textures.size()) {
        vk::Log("Texture slot %d is outside the pool", index);
        return;
    }
    pool->textures[index].texture = vk::Ref<vk::Texture>(texture);
    pool->textures[index].view = view;
    pool->version++;
    if (texture != nullptr) {
        texture->slots.emplace_back(pool, index);
    }
}

void ReleaseTexture(NVNtexture* object) {
    vk::Texture* texture = object->texture;
    object->texture = nullptr;
    if (texture == nullptr) {
        return;
    }
    {
        // The game leaves the slots as they are; the picture's memory must not stay because of that.
        std::lock_guard<std::mutex> slots(s_SlotMutex);
        for (const std::pair<vk::DescriptorPool*, uint32_t>& slot : texture->slots) {
            std::lock_guard<std::mutex> lock(slot.first->mutex);
            vk::DescriptorPool::TextureSlot& entry = slot.first->textures[slot.second];
            if (entry.texture.get() == texture) {
                entry.texture = vk::Ref<vk::Texture>();
                slot.first->version++;
            }
        }
        texture->slots.clear();
    }
    texture->Release();
}

void SetRenderTargets(NVNcommandBuffer* commandBuffer, int count, const NVNtexture* const* colors,
                      const NVNtextureView* const* views, const NVNtexture* depth, const NVNtextureView* depthView) {
    auto& c = Push<vk::CmdRenderTargets>(commandBuffer, vk::Op::SetRenderTargets);
    vk::CmdRenderTargets targets = {};
    targets.count = static_cast<uint32_t>(std::min(std::max(count, 0), 8));
    for (uint32_t i = 0; i < targets.count; i++) {
        targets.colors[i] = colors[i] != nullptr ? colors[i]->texture : nullptr;
        targets.colorViews[i] = ViewOf(views != nullptr ? views[i] : nullptr);
    }
    targets.depth = depth != nullptr ? depth->texture : nullptr;
    targets.depthView = ViewOf(depthView);
    c = targets;
    for (uint32_t i = 0; i < targets.count; i++) {
        commandBuffer->recording->Keep(targets.colors[i]);
    }
    commandBuffer->recording->Keep(targets.depth);
}

}  // namespace nvn
}  // namespace pce

// --- Device, queue, window ---

static void DeviceSetDepthMode(NVNdevice* device, int mode) {
    // 1, the only one the game uses: depths from 0 (near) to 1. Vulkan has no other.
    device->depthMode = mode;
}
static void DeviceGetInteger(const NVNdevice*, int name, int* value) {
    switch (name) {
    case 0x11:  // descriptors that the driver keeps for itself at the start of a texture pool...
    case 0x12:  // ...and of a sampler pool
        *value = 256;
        break;
    case 0x52:  // the least command memory of a queue
        *value = 0x10000;
        break;
    default:
        vk::Log("nvnDeviceGetInteger: 0x%x is not known", name);
        *value = 0;
        break;
    }
}
static NVNtextureHandle DeviceGetTextureHandle(const NVNdevice*, int texture, int sampler) {
    Renderer().NoteTextureHandle(texture);
    // (Such a handle only goes into the data of shaders. The slots get theirs from MakeHandle itself.)
    const NVNtextureHandle handle =
        Renderer().device.hasSmallTables ? Renderer().MakeSmallHandle(texture, sampler) : MakeHandle(texture, sampler);
    pce::gfx::TellHandle(static_cast<uint32_t>(handle));
    return handle;
}
// Hints for the console's compressed targets.
static void DeviceRegisterFastClearColor(NVNdevice*, const float*, int) {}
static void DeviceRegisterFastClearDepth(NVNdevice*, float) {}

// The queue's memory is the game's to give; nothing here needs it.
static void QueueBuilderSetDevice(NVNqueueBuilder* builder, NVNdevice* device) {
    memcpy(builder->reserved, &device, sizeof(device));
}
static void QueueBuilderSetDefaults(NVNqueueBuilder*) {}
static void QueueBuilderSetCommandMemorySize(NVNqueueBuilder*, size_t) {}
static void QueueBuilderSetCommandFlushThreshold(NVNqueueBuilder*, size_t) {}
static size_t QueueBuilderGetQueueMemorySize(const NVNqueueBuilder*) { return 0x1000; }
static void QueueBuilderSetQueueMemory(NVNqueueBuilder*, void*, size_t) {}
static int QueueInitialize(NVNqueue* queue, const NVNqueueBuilder* builder) {
    memcpy(&queue->device, builder->reserved, sizeof(queue->device));
    return 1;
}
static void WindowSetCrop(NVNwindow* window, int x, int y, int width, int height) {
    window->buffers.crop = {x, y, 0, width, height, 1};
}

// --- State objects ---

using vk::BlendBits;
using vk::ColorBits;
using vk::DepthStencilBits;
using vk::PolygonBits;

template <class Word, class Object>
static Word Load(const Object* object) {
    Word word;
    memcpy(&word, object, sizeof(word));
    return word;
}
template <class Word, class Object>
static void Store(Object* object, Word word) {
    memcpy(object, &word, sizeof(word));
}

static void PolygonStateSetCullFace(NVNpolygonState* state, int face) {
    Store(state, vk::PutBits<PolygonBits::CULL, 2>(Load<uint32_t>(state), face));
}
static void PolygonStateSetPolygonMode(NVNpolygonState* state, NVNpolygonMode mode) {
    Store(state, vk::PutBits<PolygonBits::MODE, 2>(Load<uint32_t>(state), mode));
}
static void DepthStencilStateSetDefaults(NVNdepthStencilState* state) { Store(state, DepthStencilBits::Defaults()); }
static void DepthStencilStateSetDepthTestEnable(NVNdepthStencilState* state, NVNboolean enable) {
    Store(state, vk::PutBits<0, 1>(Load<uint64_t>(state), enable != 0));
}
static void DepthStencilStateSetDepthWriteEnable(NVNdepthStencilState* state, NVNboolean enable) {
    Store(state, vk::PutBits<1, 1>(Load<uint64_t>(state), enable != 0));
}
static void DepthStencilStateSetStencilTestEnable(NVNdepthStencilState* state, NVNboolean enable) {
    Store(state, vk::PutBits<2, 1>(Load<uint64_t>(state), enable != 0));
}
static void DepthStencilStateSetDepthFunc(NVNdepthStencilState* state, NVNdepthFunc function) {
    Store(state, vk::PutBits<4, 4>(Load<uint64_t>(state), function));
}
static void DepthStencilStateSetStencilFunc(NVNdepthStencilState* state, NVNface faces, int function) {
    uint64_t bits = Load<uint64_t>(state);
    for (int side = 0; side < 2; side++) {
        if ((faces >> side & 1) != 0) {
            bits = DepthStencilBits::PutSide(bits, side, 0, function);
        }
    }
    Store(state, bits);
}
static void DepthStencilStateSetStencilOp(NVNdepthStencilState* state, NVNface faces, NVNstencilOp stencilFail,
                                          NVNstencilOp depthFail, NVNstencilOp pass) {
    uint64_t bits = Load<uint64_t>(state);
    for (int side = 0; side < 2; side++) {
        if ((faces >> side & 1) != 0) {
            bits = DepthStencilBits::PutSide(bits, side, 1, stencilFail);
            bits = DepthStencilBits::PutSide(bits, side, 2, depthFail);
            bits = DepthStencilBits::PutSide(bits, side, 3, pass);
        }
    }
    Store(state, bits);
}
// Four bits for each target. They take 4 bytes: what follows them in nn::gfx's blend state is the blend constant.
static void ChannelMaskStateSetDefaults(NVNchannelMaskState* state) { Store(state, ~uint32_t(0)); }
static void ChannelMaskStateSetChannelMask(NVNchannelMaskState* state, int index, NVNboolean red, NVNboolean green,
                                           NVNboolean blue, NVNboolean alpha) {
    const int shift = (index & 7) * 4;
    const uint32_t mask = (red != 0) | (green != 0) << 1 | (blue != 0) << 2 | (alpha != 0) << 3;
    Store(state, (Load<uint32_t>(state) & ~(0xfu << shift)) | mask << shift);
}
static void ColorStateSetBlendEnable(NVNcolorState* state, int index, NVNboolean enable) {
    const uint32_t bit = 1u << (index & 7);
    const uint32_t bits = Load<uint32_t>(state);
    Store(state, enable != 0 ? bits | bit : bits & ~bit);
}
static void BlendStateSetBlendTarget(NVNblendState* state, int target) {
    Store(state, vk::PutBits<BlendBits::TARGET, 3>(Load<uint64_t>(state), target));
}

// --- Samplers ---

static void SamplerBuilderSetDefaults(NVNsamplerBuilder* builder) {
    memset(static_cast<void*>(builder), 0, sizeof(*builder));
    vk::SamplerDescription description;
    description.wrap[0] = description.wrap[1] = description.wrap[2] = 0;  // repeat
    Store(builder, description);
}
static vk::SamplerDescription& Edit(NVNsamplerBuilder* builder) {
    return *reinterpret_cast<vk::SamplerDescription*>(builder);
}
static void SamplerBuilderSetDevice(NVNsamplerBuilder*, NVNdevice*) {}
static void SamplerBuilderSetMinMagFilter(NVNsamplerBuilder* builder, NVNminFilter min, NVNmagFilter mag) {
    Edit(builder).minFilter = static_cast<uint8_t>(min);
    Edit(builder).magFilter = static_cast<uint8_t>(mag);
}
static void SamplerBuilderSetWrapMode(NVNsamplerBuilder* builder, NVNwrapMode s, NVNwrapMode t, NVNwrapMode r) {
    Edit(builder).wrap[0] = static_cast<uint8_t>(s);
    Edit(builder).wrap[1] = static_cast<uint8_t>(t);
    Edit(builder).wrap[2] = static_cast<uint8_t>(r);
}
static void SamplerBuilderSetLodClamp(NVNsamplerBuilder* builder, float min, float max) {
    Edit(builder).minLod = min;
    Edit(builder).maxLod = max;
}
static void SamplerBuilderSetLodBias(NVNsamplerBuilder* builder, float bias) { Edit(builder).lodBias = bias; }
static void SamplerBuilderSetCompare(NVNsamplerBuilder* builder, NVNcompareMode mode, NVNcompareFunc function) {
    Edit(builder).compares = static_cast<uint8_t>(mode);
    Edit(builder).compareFunction = static_cast<uint8_t>(function);
}
static void SamplerBuilderSetBorderColor(NVNsamplerBuilder* builder, const float* color) {
    memcpy(Edit(builder).border, color, sizeof(Edit(builder).border));
}
static void SamplerBuilderSetMaxAnisotropy(NVNsamplerBuilder* builder, float value) { Edit(builder).maxAnisotropy = value; }
static void SamplerBuilderSetReductionFilter(NVNsamplerBuilder* builder, NVNsamplerReduction filter) {
    Edit(builder).reduction = static_cast<uint8_t>(filter);
}
static NVNboolean SamplerInitialize(NVNsampler* sampler, const NVNsamplerBuilder* builder) {
    static_assert(sizeof(*sampler) == sizeof(*builder), "the same contents");
    memcpy(static_cast<void*>(sampler), builder, sizeof(*sampler));
    return 1;
}
static void SamplerGetMinMagFilter(const NVNsampler* sampler, NVNminFilter* min, NVNmagFilter* mag) {
    *min = static_cast<NVNminFilter>(SamplerOf(sampler).minFilter);
    *mag = static_cast<NVNmagFilter>(SamplerOf(sampler).magFilter);
}
static void SamplerGetWrapMode(const NVNsampler* sampler, NVNwrapMode* s, NVNwrapMode* t, NVNwrapMode* r) {
    *s = static_cast<NVNwrapMode>(SamplerOf(sampler).wrap[0]);
    *t = static_cast<NVNwrapMode>(SamplerOf(sampler).wrap[1]);
    *r = static_cast<NVNwrapMode>(SamplerOf(sampler).wrap[2]);
}
static void SamplerGetLodClamp(const NVNsampler* sampler, float* min, float* max) {
    *min = SamplerOf(sampler).minLod;
    *max = SamplerOf(sampler).maxLod;
}
static float SamplerGetLodBias(const NVNsampler* sampler) { return SamplerOf(sampler).lodBias; }
static void SamplerGetCompare(const NVNsampler* sampler, NVNcompareMode* mode, NVNcompareFunc* function) {
    *mode = static_cast<NVNcompareMode>(SamplerOf(sampler).compares);
    *function = static_cast<NVNcompareFunc>(SamplerOf(sampler).compareFunction);
}
static void SamplerGetBorderColor(const NVNsampler* sampler, float* color) {
    memcpy(color, SamplerOf(sampler).border, sizeof(SamplerOf(sampler).border));
}
static float SamplerGetMaxAnisotropy(const NVNsampler* sampler) { return SamplerOf(sampler).maxAnisotropy; }
static NVNsamplerReduction SamplerGetReductionFilter(const NVNsampler* sampler) {
    return static_cast<NVNsamplerReduction>(SamplerOf(sampler).reduction);
}
static NVNboolean SamplerCompare(const NVNsampler* a, const NVNsampler* b) {
    return memcmp(&SamplerOf(a), &SamplerOf(b), sizeof(vk::SamplerDescription)) == 0;
}
static void SamplerPoolRegisterSampler(const void* object, int id, const NVNsampler* sampler) {
    vk::DescriptorPool* pool = static_cast<vk::DescriptorPool*>(const_cast<void*>(object));
    VkSampler made = Renderer().GetSampler(SamplerOf(sampler));
    std::lock_guard<std::mutex> lock(pool->mutex);
    if (id < 0 || static_cast<size_t>(id) >= pool->samplers.size()) {
        vk::Log("Sampler slot %d is outside the pool", id);
        return;
    }
    pool->samplers[id] = made;
    pool->version++;
}

// --- Buffers and textures ---

static NVNbufferAddress BufferGetAddress(const NVNbuffer* buffer) { return buffer->address; }

static vk::Region RegionOf(const NVNcopyRegion& r) {
    return {r.xoffset, r.yoffset, r.zoffset, r.width, r.height, r.depth};
}
static void TextureViewSetDefaults(NVNtextureView* view) { StoreView(view, vk::ViewDescription()); }
static void TextureViewSetLevels(NVNtextureView* view, int base, int count) {
    vk::ViewDescription description = ViewOf(view);
    description.level = static_cast<uint8_t>(base);
    description.levelCount = static_cast<uint8_t>(count);
    StoreView(view, description);
}
// ReadTexels waits for the GPU and WriteTexels copies: there is no cache to look after.
static void TextureInvalidateTexels(const NVNtexture*, const NVNtextureView*, const NVNcopyRegion*) {}
static void TextureFlushTexels(const NVNtexture*, const NVNtextureView*, const NVNcopyRegion*) {}
static void TextureReadTexels(const NVNtexture* texture, const NVNtextureView* view, const NVNcopyRegion* region, void* data) {
    Renderer().ReadTexels(texture->texture, ViewOf(view), RegionOf(*region), data);
}
static void TextureWriteTexels(const NVNtexture* texture, const NVNtextureView* view, const NVNcopyRegion* region,
                               const void* data) {
    Renderer().WriteTexels(texture->texture, ViewOf(view), RegionOf(*region), data);
}
static void TextureSetDebugLabel(NVNtexture* texture, const char* label) {
    if (texture != nullptr && texture->texture != nullptr && label != nullptr) {
        texture->texture->name = label;
    }
}

// --- Commands ---

static const uint8_t STAGES[] = {vk::STAGE_VERTEX, vk::STAGE_PIXEL, vk::STAGE_GEOMETRY,
                                 vk::STAGE_HULL,   vk::STAGE_DOMAIN, vk::STAGE_COMPUTE};

static void CommandBufferDrawArrays(NVNcommandBuffer* commandBuffer, NVNdrawPrimitive mode, int first, int count) {
    // NVN's primitives have OpenGL's numbers.
    static const uint8_t TOPOLOGIES[] = {
        VK_PRIMITIVE_TOPOLOGY_POINT_LIST,    VK_PRIMITIVE_TOPOLOGY_LINE_LIST,      VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,
        VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,    VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,  VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN};
    auto& c = Push<vk::CmdDraw>(commandBuffer, vk::Op::Draw);
    c.topology = static_cast<uint32_t>(mode) < sizeof(TOPOLOGIES) ? TOPOLOGIES[mode] : VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
    c.first = first;
    c.count = count;
    c.instances = 1;
    c.firstInstance = 0;
}
static void CommandBufferBarrier(NVNcommandBuffer* commandBuffer, int bits) { PushWord(commandBuffer, vk::Op::Barrier, bits); }
static void CommandBufferSetRenderTargets(NVNcommandBuffer* commandBuffer, int count, const NVNtexture* const* colors,
                                          const NVNtextureView* const* views, const NVNtexture* depth,
                                          const NVNtextureView* depthView) {
    SetRenderTargets(commandBuffer, count, colors, views, depth, depthView);
}
static void ClearTarget(NVNcommandBuffer* commandBuffer, int index, vk::ClearKind kind, const void* value, int mask) {
    auto& c = Push<vk::CmdClearTarget>(commandBuffer, vk::Op::ClearTarget);
    c.index = index;
    c.kind = kind;
    c.mask = mask;
    memcpy(c.value, value, sizeof(c.value));
}
static void CommandBufferClearColor(NVNcommandBuffer* commandBuffer, int index, const float* color, int mask) {
    ClearTarget(commandBuffer, index, vk::ClearKind::Float, color, mask);
}
static void CommandBufferClearColori(NVNcommandBuffer* commandBuffer, int index, const int* color, int mask) {
    ClearTarget(commandBuffer, index, vk::ClearKind::Int, color, mask);
}
static void CommandBufferClearColorui(NVNcommandBuffer* commandBuffer, int index, const unsigned int* color, int mask) {
    ClearTarget(commandBuffer, index, vk::ClearKind::Uint, color, mask);
}
static void CommandBufferInsertDebugMarker(NVNcommandBuffer* commandBuffer, const char* text) {
    auto& c = Push<vk::CmdMarker>(commandBuffer, vk::Op::Marker);
    strncpy(c.text, text, sizeof(c.text) - 1);
    c.text[sizeof(c.text) - 1] = '\0';
}
static void CommandBufferSetPatchSize(NVNcommandBuffer* commandBuffer, int size) {
    PushWord(commandBuffer, vk::Op::SetPatchSize, size);
}
static void CommandBufferSetInnerTessellationLevels(NVNcommandBuffer* commandBuffer, const float* levels) {
    auto& c = Push<vk::CmdTessellationLevels>(commandBuffer, vk::Op::SetTessellationLevels);
    c.first = 4;
    c.count = 2;
    memcpy(c.levels, levels, 2 * sizeof(float));
}
static void CommandBufferSetOuterTessellationLevels(NVNcommandBuffer* commandBuffer, const float* levels) {
    auto& c = Push<vk::CmdTessellationLevels>(commandBuffer, vk::Op::SetTessellationLevels);
    c.first = 0;
    c.count = 4;
    memcpy(c.levels, levels, 4 * sizeof(float));
}
static void CommandBufferCopyTextureToTexture(NVNcommandBuffer* commandBuffer, const NVNtexture* from,
                                              const NVNtextureView* fromView, const NVNcopyRegion* fromRegion,
                                              const NVNtexture* to, const NVNtextureView* toView,
                                              const NVNcopyRegion* toRegion, int flags) {
    auto& c = Push<vk::CmdCopyTexture>(commandBuffer, vk::Op::CopyTexture);
    c.from = from->texture;
    c.to = to->texture;
    c.fromView = ViewOf(fromView);
    c.toView = ViewOf(toView);
    c.fromRegion = RegionOf(*fromRegion);
    c.toRegion = RegionOf(*toRegion);
    c.isLinear = flags & 1;
    commandBuffer->recording->Keep(from->texture);
    commandBuffer->recording->Keep(to->texture);
}
// The console's shaders spill registers there; the driver has its own.
static void CommandBufferSetShaderScratchMemory(NVNcommandBuffer*, const NVNmemoryPool*, int64_t, size_t) {}
static void CommandBufferBindUniformBuffer(NVNcommandBuffer* commandBuffer, int stage, int index, NVNbufferAddress address,
                                           size_t size) {
    auto& c = Push<vk::CmdBuffer>(commandBuffer, vk::Op::BindUniformBuffer);
    c.stage = STAGES[stage];
    c.slot = index;
    c.address = address;
    c.size = size;
}
static void CommandBufferBindVertexBuffer(NVNcommandBuffer* commandBuffer, int index, NVNbufferAddress address, size_t size) {
    auto& c = Push<vk::CmdBuffer>(commandBuffer, vk::Op::BindVertexBuffer);
    c.slot = index;
    c.address = address;
    c.size = size;
}
static void CommandBufferBindDepthStencilState(NVNcommandBuffer* commandBuffer, const NVNdepthStencilState* state) {
    Push<vk::CmdDepthStencil>(commandBuffer, vk::Op::BindDepthStencil).bits = Load<uint64_t>(state);
}
static void CommandBufferBindChannelMaskState(NVNcommandBuffer* commandBuffer, const NVNchannelMaskState* state) {
    PushWord(commandBuffer, vk::Op::BindChannelMask, Load<uint32_t>(state));
}
static void CommandBufferBindBlendState(NVNcommandBuffer* commandBuffer, const NVNblendState* state) {
    Push<vk::CmdBlend>(commandBuffer, vk::Op::BindBlend).bits = Load<uint64_t>(state);
}
static void CommandBufferBindColorState(NVNcommandBuffer* commandBuffer, const NVNcolorState* state) {
    PushWord(commandBuffer, vk::Op::BindColorState, Load<uint32_t>(state));
}
static void CommandBufferBindPolygonState(NVNcommandBuffer* commandBuffer, const NVNpolygonState* state) {
    PushWord(commandBuffer, vk::Op::BindPolygon, Load<uint32_t>(state));
}
static void PushStencil(NVNcommandBuffer* commandBuffer, NVNface faces, int what, int value) {
    auto& c = Push<vk::CmdStencil>(commandBuffer, vk::Op::SetStencil);
    c.faces = faces;
    c.what = what;
    c.value = value;
}
static void CommandBufferSetStencilValueMask(NVNcommandBuffer* commandBuffer, NVNface faces, int mask) {
    PushStencil(commandBuffer, faces, 0, mask);
}
static void CommandBufferSetStencilMask(NVNcommandBuffer* commandBuffer, NVNface faces, int mask) {
    PushStencil(commandBuffer, faces, 1, mask);
}
static void CommandBufferSetStencilRef(NVNcommandBuffer* commandBuffer, NVNface faces, int value) {
    PushStencil(commandBuffer, faces, 2, value);
}
static void CommandBufferSetConservativeRasterEnable(NVNcommandBuffer* commandBuffer, NVNboolean enable) {
    PushWord(commandBuffer, vk::Op::SetConservativeRaster, enable);
}
static void CommandBufferSetConservativeRasterDilate(NVNcommandBuffer* commandBuffer, float dilate) {
    Push<vk::CmdFloats>(commandBuffer, vk::Op::SetConservativeDilate).value[0] = dilate;
}
static void CommandBufferBeginQuery(NVNcommandBuffer* commandBuffer, int target) {
    Push<vk::CmdQuery>(commandBuffer, vk::Op::BeginQuery).target = target;
}
static void CommandBufferEndQuery(NVNcommandBuffer* commandBuffer, int target, NVNbufferAddress address) {
    auto& c = Push<vk::CmdQuery>(commandBuffer, vk::Op::EndQuery);
    c.target = target;
    c.address = address;
}

// --- The pointers ---

#define NVN_POINTER(name) decltype(pfnc_nvn##name) pfnc_nvn##name = name;
NVN_POINTER(BlendStateSetBlendTarget)
NVN_POINTER(BufferGetAddress)
NVN_POINTER(ChannelMaskStateSetChannelMask)
NVN_POINTER(ChannelMaskStateSetDefaults)
NVN_POINTER(ColorStateSetBlendEnable)
NVN_POINTER(CommandBufferBarrier)
NVN_POINTER(CommandBufferBindChannelMaskState)
NVN_POINTER(CommandBufferBindDepthStencilState)
NVN_POINTER(CommandBufferBindUniformBuffer)
NVN_POINTER(CommandBufferClearColor)
NVN_POINTER(CommandBufferClearColori)
NVN_POINTER(CommandBufferClearColorui)
NVN_POINTER(CommandBufferCopyTextureToTexture)
NVN_POINTER(CommandBufferDrawArrays)
NVN_POINTER(CommandBufferInsertDebugMarker)
NVN_POINTER(CommandBufferSetInnerTessellationLevels)
NVN_POINTER(CommandBufferSetOuterTessellationLevels)
NVN_POINTER(CommandBufferSetPatchSize)
NVN_POINTER(CommandBufferSetRenderTargets)
NVN_POINTER(CommandBufferSetShaderScratchMemory)
NVN_POINTER(CommandBufferSetStencilMask)
NVN_POINTER(CommandBufferSetStencilRef)
NVN_POINTER(CommandBufferSetStencilValueMask)
NVN_POINTER(DepthStencilStateSetDefaults)
NVN_POINTER(DepthStencilStateSetDepthFunc)
NVN_POINTER(DepthStencilStateSetDepthTestEnable)
NVN_POINTER(DepthStencilStateSetDepthWriteEnable)
NVN_POINTER(DepthStencilStateSetStencilFunc)
NVN_POINTER(DepthStencilStateSetStencilOp)
NVN_POINTER(DepthStencilStateSetStencilTestEnable)
NVN_POINTER(DeviceGetInteger)
NVN_POINTER(DeviceGetTextureHandle)
NVN_POINTER(DeviceRegisterFastClearColor)
NVN_POINTER(DeviceRegisterFastClearDepth)
NVN_POINTER(DeviceSetDepthMode)
NVN_POINTER(PolygonStateSetCullFace)
NVN_POINTER(PolygonStateSetPolygonMode)
NVN_POINTER(QueueBuilderGetQueueMemorySize)
NVN_POINTER(QueueBuilderSetCommandFlushThreshold)
NVN_POINTER(QueueBuilderSetCommandMemorySize)
NVN_POINTER(QueueBuilderSetDefaults)
NVN_POINTER(QueueBuilderSetDevice)
NVN_POINTER(QueueBuilderSetQueueMemory)
NVN_POINTER(QueueInitialize)
NVN_POINTER(SamplerBuilderSetBorderColor)
NVN_POINTER(SamplerBuilderSetCompare)
NVN_POINTER(SamplerBuilderSetDefaults)
NVN_POINTER(SamplerBuilderSetDevice)
NVN_POINTER(SamplerBuilderSetLodBias)
NVN_POINTER(SamplerBuilderSetLodClamp)
NVN_POINTER(SamplerBuilderSetMaxAnisotropy)
NVN_POINTER(SamplerBuilderSetMinMagFilter)
NVN_POINTER(SamplerBuilderSetReductionFilter)
NVN_POINTER(SamplerBuilderSetWrapMode)
NVN_POINTER(SamplerGetBorderColor)
NVN_POINTER(SamplerGetCompare)
NVN_POINTER(SamplerGetLodBias)
NVN_POINTER(SamplerGetLodClamp)
NVN_POINTER(SamplerGetMaxAnisotropy)
NVN_POINTER(SamplerGetMinMagFilter)
NVN_POINTER(SamplerGetReductionFilter)
NVN_POINTER(SamplerGetWrapMode)
NVN_POINTER(SamplerInitialize)
NVN_POINTER(TextureFlushTexels)
NVN_POINTER(TextureInvalidateTexels)
NVN_POINTER(TextureReadTexels)
NVN_POINTER(TextureSetDebugLabel)
NVN_POINTER(TextureViewSetDefaults)
NVN_POINTER(TextureViewSetLevels)
NVN_POINTER(TextureWriteTexels)
NVN_POINTER(WindowSetCrop)
#undef NVN_POINTER

// Those that only single files of the game declare.
extern "C" { decltype(&CommandBufferBeginQuery) pfnc_nvnCommandBufferBeginQuery = CommandBufferBeginQuery; }
extern "C" { decltype(&CommandBufferBindBlendState) pfnc_nvnCommandBufferBindBlendState = CommandBufferBindBlendState; }
extern "C" { decltype(&CommandBufferBindColorState) pfnc_nvnCommandBufferBindColorState = CommandBufferBindColorState; }
extern "C" { decltype(&CommandBufferBindPolygonState) pfnc_nvnCommandBufferBindPolygonState = CommandBufferBindPolygonState; }
extern "C" { decltype(&CommandBufferBindVertexBuffer) pfnc_nvnCommandBufferBindVertexBuffer = CommandBufferBindVertexBuffer; }
extern "C" { decltype(&CommandBufferEndQuery) pfnc_nvnCommandBufferEndQuery = CommandBufferEndQuery; }
extern "C" { decltype(&CommandBufferSetConservativeRasterDilate) pfnc_nvnCommandBufferSetConservativeRasterDilate = CommandBufferSetConservativeRasterDilate; }
extern "C" { decltype(&CommandBufferSetConservativeRasterEnable) pfnc_nvnCommandBufferSetConservativeRasterEnable = CommandBufferSetConservativeRasterEnable; }
namespace gfx {
decltype(&SamplerCompare) pfnc_nvnSamplerCompare = SamplerCompare;
decltype(&SamplerPoolRegisterSampler) pfnc_nvnSamplerPoolRegisterSampler = SamplerPoolRegisterSampler;
}  // namespace gfx
