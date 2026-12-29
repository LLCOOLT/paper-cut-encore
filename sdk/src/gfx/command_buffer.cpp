// nn::gfx's command buffers: every call adds a record to the list the renderer runs (host/src/vulkan/commands.h).

#include <string.h>

#include <algorithm>

#include "layout.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_DescriptorPool.h"
#include "nvn.h"

#include "pce/look.h"

namespace nn {
namespace gfx {

using namespace pce;
using nvn::Push;
using nvn::PushWord;

struct CommandBufferLayout {
    uint8_t state;
    NVNcommandBuffer commands;
    uint8_t reserved[0xb0 - 8 - sizeof(NVNcommandBuffer)];
    NVNcommandBuffer* nvn;  // 0xb0
};
static_assert(offsetof(CommandBufferLayout, nvn) == 0xb0, "CommandBufferLayout");

/** What the first fields of a colour or depth view are (objects.cpp). */
struct TargetViewLayout {
    uint8_t state;
    const NVNtexture* texture;
    const NVNtextureView* view;
};

template <class Object>
static NVNcommandBuffer* Nvn(const Object* commandBuffer) {
    return reinterpret_cast<const CommandBufferLayout*>(commandBuffer)->nvn;
}
static vk::Texture* TextureOf(const TTexture<DefaultApi>* texture) { return texture->ToData()->pNvnTexture->texture; }

static uint8_t Topology(PrimitiveTopology topology) {
    // nn::gfx's numbers are Vulkan's, but for the triangle fan that only Vulkan has.
    return static_cast<uint8_t>(topology >= 5 ? topology + 1 : topology);
}

template <>
TCommandBuffer<DefaultApi>::TCommandBuffer() {
    memset(m_Storage, 0, sizeof(m_Storage));
}
template <>
TCommandBuffer<DefaultApi>::~TCommandBuffer() {}
template <>
void TCommandBuffer<DefaultApi>::Initialize(TDevice<DefaultApi>*, const CommandBufferInfo&) {
    CommandBufferLayout& data = *reinterpret_cast<CommandBufferLayout*>(m_Storage);
    nvn::InitializeCommandBuffer(&data.commands);
    data.nvn = &data.commands;
    data.state = 1;
}
template <>
void TCommandBuffer<DefaultApi>::Finalize(TDevice<DefaultApi>*) {
    CommandBufferLayout& data = *reinterpret_cast<CommandBufferLayout*>(m_Storage);
    if (data.state != 0) {
        nvn::FinalizeCommandBuffer(&data.commands);
        data.state = 0;
    }
}

// The lists grow by themselves: the memory the game gives is not used, and it is never asked for more.
template <>
size_t TCommandBuffer<DefaultApi>::GetCommandMemoryAlignment(TDevice<DefaultApi>*) {
    return 4;
}
template <>
void TCommandBuffer<DefaultApi>::AddCommandMemory(TMemoryPool<DefaultApi>*, ptrdiff_t, size_t) {}
template <>
void TCommandBuffer<DefaultApi>::AddControlMemory(void*, size_t) {}
template <>
void TCommandBuffer<DefaultApi>::Reset() {}
template <>
void TCommandBuffer<DefaultApi>::Begin() {
    nvn::BeginCommandBuffer(Nvn(this));
}
template <>
void TCommandBuffer<DefaultApi>::End() {
    nvn::EndCommandBuffer(Nvn(this));
}

// --- Bindings ---

static void PushBuffer(NVNcommandBuffer* commandBuffer, vk::Op op, int slot, int stage, const GpuAddress& address, size_t size) {
    auto& c = Push<vk::CmdBuffer>(commandBuffer, op);
    c.stage = static_cast<uint8_t>(stage);
    c.slot = static_cast<uint8_t>(slot);
    c.address = address.ToData()->value;
    c.size = size;
}
static void PushTexture(NVNcommandBuffer* commandBuffer, vk::Op op, int slot, int stage, uint64_t handle) {
    auto& c = Push<vk::CmdTexture>(commandBuffer, op);
    c.stage = static_cast<uint8_t>(stage);
    c.slot = static_cast<uint8_t>(slot);
    c.handle = handle;
}
/** The handle of a slot's texture; all ones for a slot that is not valid. */
static uint64_t HandleOf(const DescriptorSlot& texture, uint32_t sampler) {
    return texture.IsValid() ? nvn::MakeHandle(static_cast<uint32_t>(texture.ToData()->value), sampler) : ~0ull;
}

template <>
void TCommandBuffer<DefaultApi>::SetConstantBuffer(int slot, ShaderStage stage, const GpuAddress& address, size_t size) {
    PushBuffer(Nvn(this), vk::Op::BindUniformBuffer, slot, stage, address, size);
}
template <>
void TCommandBuffer<DefaultApi>::SetTexture(int slot, ShaderStage stage, const DescriptorSlot& texture) {
    PushTexture(Nvn(this), vk::Op::BindTexture, slot, stage, HandleOf(texture, nvn::NO_SAMPLER));
}
template <>
void TCommandBuffer<DefaultApi>::SetTextureAndSampler(int slot, ShaderStage stage, const DescriptorSlot& texture,
                                                      const DescriptorSlot& sampler) {
    PushTexture(Nvn(this), vk::Op::BindTexture, slot, stage,
                HandleOf(texture, sampler.IsValid() ? sampler.GetIndex() : nvn::NO_SAMPLER));
}
template <>
void TCommandBuffer<DefaultApi>::SetImage(int slot, ShaderStage stage, const DescriptorSlot& image) {
    PushTexture(Nvn(this), vk::Op::BindImage, slot, stage, HandleOf(image, 0));
}
template <>
void TCommandBuffer<DefaultApi>::SetShader(const TShader<DefaultApi>* shader, int stageBits) {
    auto& c = Push<vk::CmdProgram>(Nvn(this), vk::Op::BindProgram);
    c.stages = stageBits;
    c.program = reinterpret_cast<vk::ShaderProgram*>(const_cast<TShader<DefaultApi>*>(shader));
    Nvn(this)->recording->Keep(c.program);
}

// --- States ---

template <>
void TCommandBuffer<DefaultApi>::SetBlendState(const TBlendState<DefaultApi>* object) {
    const BlendStateLayout& state = *reinterpret_cast<const BlendStateLayout*>(object);
    NVNcommandBuffer* commandBuffer = Nvn(this);
    for (int i = 0; i < state.count; i++) {
        Push<vk::CmdBlend>(commandBuffer, vk::Op::BindBlend).bits = state.targets[i];
    }
    PushWord(commandBuffer, vk::Op::BindColorState, state.colorState);
    PushWord(commandBuffer, vk::Op::BindChannelMask, state.channelMask);
    memcpy(Push<vk::CmdFloats>(commandBuffer, vk::Op::SetBlendColor).value, state.constant, sizeof(state.constant));
}
template <>
void TCommandBuffer<DefaultApi>::SetDepthStencilState(const TDepthStencilState<DefaultApi>* object) {
    const auto* state = const_cast<TDepthStencilState<DefaultApi>*>(object)->ToData();
    NVNcommandBuffer* commandBuffer = Nvn(this);
    memcpy(&Push<vk::CmdDepthStencil>(commandBuffer, vk::Op::BindDepthStencil).bits, state->nvnDepthStencilState, 8);
    auto stencil = [commandBuffer](int faces, int what, uint32_t value) {
        auto& c = Push<vk::CmdStencil>(commandBuffer, vk::Op::SetStencil);
        c.faces = static_cast<uint8_t>(faces);
        c.what = static_cast<uint8_t>(what);
        c.value = static_cast<uint8_t>(value);
    };
    stencil(NVN_FACE_FRONT_AND_BACK, 0, state->nvnStencilValueMask);
    stencil(NVN_FACE_FRONT_AND_BACK, 1, state->nvnStencilMask);
    stencil(NVN_FACE_FRONT, 2, state->nvnStencilFrontRef);
    stencil(NVN_FACE_BACK, 2, state->nvnStencilBackRef);
}
template <>
void TCommandBuffer<DefaultApi>::SetRasterizerState(const TRasterizerState<DefaultApi>* object) {
    using State = TRasterizerState<DefaultApi>;
    State* state = const_cast<State*>(object);
    uint32_t polygon;
    memcpy(&polygon, state->GetNvnPolygonState(), sizeof(polygon));
    PushWord(Nvn(this), vk::Op::BindPolygon, polygon);
    PushWord(Nvn(this), vk::Op::SetDepthClamp, (state->GetFlags() & State::FLAG_DEPTH_CLIP) == 0);
}
template <>
void TCommandBuffer<DefaultApi>::SetViewportScissorState(const TViewportScissorState<DefaultApi>* object) {
    const auto* state = const_cast<TViewportScissorState<DefaultApi>*>(object)->ToData();
    auto& viewport = Push<vk::CmdViewport>(Nvn(this), vk::Op::SetViewport);
    viewport.x = state->viewport[0];
    viewport.y = state->viewport[1];
    viewport.width = state->viewport[2];
    viewport.height = state->viewport[3];
    viewport.nearDepth = static_cast<float>(state->depthRange[0]);
    viewport.farDepth = static_cast<float>(state->depthRange[1]);
    memcpy(static_cast<void*>(&Push<vk::CmdScissor>(Nvn(this), vk::Op::SetScissor)), state->scissor, sizeof(state->scissor));
}
template <>
void TCommandBuffer<DefaultApi>::SetLineWidth(float width) {
    Push<vk::CmdFloats>(Nvn(this), vk::Op::SetLineWidth).value[0] = width;
}
template <>
void TCommandBuffer<DefaultApi>::SetRenderTargets(int count, const TColorTargetView<DefaultApi>* const* colors,
                                                  const TDepthStencilView<DefaultApi>* depth) {
    const NVNtexture* textures[8] = {};
    const NVNtextureView* views[8] = {};
    count = std::min(count, 8);
    for (int i = 0; i < count; i++) {
        if (const auto* view = reinterpret_cast<const TargetViewLayout*>(colors[i])) {
            textures[i] = view->texture;
            views[i] = view->view;
        }
    }
    const auto* depthView = reinterpret_cast<const TargetViewLayout*>(depth);
    nvn::SetRenderTargets(Nvn(this), count, textures, views, depthView != nullptr ? depthView->texture : nullptr,
                          depthView != nullptr ? depthView->view : nullptr);
}

// --- Clears and copies ---

/** The view of `object`, or the layers `range` of it. */
static vk::CmdClearTexture& PushClear(NVNcommandBuffer* commandBuffer, const void* object, const TextureArrayRange* range) {
    const TargetViewLayout& view = *static_cast<const TargetViewLayout*>(object);
    auto& c = Push<vk::CmdClearTexture>(commandBuffer, vk::Op::ClearTexture);
    c.texture = view.texture->texture;
    c.view = nvn::ViewOf(view.view);
    if (range != nullptr) {
        uint32_t layers[2];  // the first, the count
        memcpy(layers, range, sizeof(layers));
        c.view.layer = static_cast<uint16_t>(layers[0]);
        c.view.layerCount = static_cast<uint16_t>(layers[1]);
    }
    commandBuffer->recording->Keep(c.texture);
    return c;
}
template <>
void TCommandBuffer<DefaultApi>::ClearColor(TColorTargetView<DefaultApi>* view, float red, float green, float blue,
                                            float alpha, const TextureArrayRange* range) {
    auto& c = PushClear(Nvn(this), view, range);
    c.color[0] = red;
    c.color[1] = green;
    c.color[2] = blue;
    c.color[3] = alpha;
}
template <>
void TCommandBuffer<DefaultApi>::ClearDepthStencil(TDepthStencilView<DefaultApi>* view, float depth, int stencil,
                                                   DepthStencilClearMode mode, const TextureArrayRange* range) {
    auto& c = PushClear(Nvn(this), view, range);
    c.color[0] = depth;
    c.color[1] = static_cast<float>(stencil);
    c.color[2] = (mode & 1) != 0 ? 1.0f : 0.0f;
    c.color[3] = (mode & 2) != 0 ? 1.0f : 0.0f;
}

/** The region of a copy, with the level and the first layer in `view`. */
static vk::Region RegionOf(const vk::Texture& texture, const TextureCopyRegion& from, vk::ViewDescription* view) {
    *view = vk::ViewDescription();
    view->level = static_cast<uint8_t>(from.GetMipLevel());
    view->layer = static_cast<uint16_t>(from.GetArrayIndex());
    vk::Region region = {from.GetOffsetU(), from.GetOffsetV(), 0, from.GetWidth(), from.GetHeight(), 1};
    if (texture.description.storageDimension == ImageStorageDimension_3d) {
        region.z = from.GetOffsetW();
        region.depth = std::max(from.GetDepth(), 1);
    } else {
        region.depth = std::max(from.GetArrayLength(), 1);
    }
    return region;
}
static vk::CmdCopyTexture& PushCopy(NVNcommandBuffer* commandBuffer, vk::Texture* to, vk::Texture* from,
                                    const TextureCopyRegion& fromRegion) {
    auto& c = Push<vk::CmdCopyTexture>(commandBuffer, vk::Op::CopyTexture);
    c.from = from;
    c.to = to;
    c.fromRegion = RegionOf(*from, fromRegion, &c.fromView);
    commandBuffer->recording->Keep(from);
    commandBuffer->recording->Keep(to);
    return c;
}
template <>
void TCommandBuffer<DefaultApi>::BlitImage(TTexture<DefaultApi>* to, const TextureCopyRegion& toRegion,
                                           const TTexture<DefaultApi>* from, const TextureCopyRegion& fromRegion, int flags) {
    auto& c = PushCopy(Nvn(this), TextureOf(to), TextureOf(from), fromRegion);
    c.toRegion = RegionOf(*c.to, toRegion, &c.toView);
    c.isLinear = flags & 1;
}
template <>
void TCommandBuffer<DefaultApi>::CopyImage(TTexture<DefaultApi>* to, const TextureSubresource& subresource, int u, int v, int w,
                                           const TTexture<DefaultApi>* from, const TextureCopyRegion& fromRegion) {
    auto& c = PushCopy(Nvn(this), TextureOf(to), TextureOf(from), fromRegion);
    c.toView = vk::ViewDescription();
    c.toView.level = static_cast<uint8_t>(subresource.GetMipLevel());
    c.toView.layer = static_cast<uint16_t>(subresource.GetArrayIndex());
    c.toRegion = c.fromRegion;
    c.toRegion.x = u;
    c.toRegion.y = v;
    c.toRegion.z = w;
    c.isLinear = 0;
}
static void PushBufferCopy(NVNcommandBuffer* commandBuffer, vk::Op op, vk::Texture* texture, const TBuffer<DefaultApi>* buffer,
                           const BufferTextureCopyRegion& region) {
    int32_t header[3];  // the offset, the row length and the rows of a slice
    memcpy(header, &region, sizeof(header));
    auto& c = Push<vk::CmdCopyBuffer>(commandBuffer, op);
    c.texture = texture;
    c.region = RegionOf(*texture, const_cast<BufferTextureCopyRegion&>(region).EditTextureCopyRegion(), &c.view);
    c.address = buffer->GetNvnBuffer()->address + header[0];
    c.rowTexels = header[1];
    c.imageRows = header[2];
    commandBuffer->recording->Keep(texture);
}
template <>
void TCommandBuffer<DefaultApi>::CopyBufferToImage(TTexture<DefaultApi>* to, const TBuffer<DefaultApi>* from,
                                                   const BufferTextureCopyRegion& region) {
    PushBufferCopy(Nvn(this), vk::Op::CopyBufferToTexture, TextureOf(to), from, region);
}
template <>
void TCommandBuffer<DefaultApi>::CopyImageToBuffer(TBuffer<DefaultApi>* to, const TTexture<DefaultApi>* from,
                                                   const BufferTextureCopyRegion& region) {
    PushBufferCopy(Nvn(this), vk::Op::CopyTextureToBuffer, TextureOf(from), to, region);
}

// --- Work ---

template <>
void TCommandBuffer<DefaultApi>::Dispatch(int x, int y, int z) {
    Push<vk::CmdDispatch>(Nvn(this), vk::Op::Dispatch) = {x, y, z};
}
template <>
void TCommandBuffer<DefaultApi>::CallCommandBuffer(const TCommandBuffer<DefaultApi>* nested) {
    vk::CommandStream* stream = Nvn(nested) != nullptr ? Nvn(nested)->finished : nullptr;
    if (stream == nullptr) {
        vk::Log("A command buffer without commands was called");
        return;
    }
    Push<vk::CmdCall>(Nvn(this), vk::Op::Call).stream = stream;
    Nvn(this)->recording->Keep(stream);
}

namespace detail {

template <>
void CommandBufferImpl<DefaultApi>::SetOutOfCommandMemoryEventCallback(OutOfMemoryEventCallback) {}
template <>
void CommandBufferImpl<DefaultApi>::SetOutOfControlMemoryEventCallback(OutOfMemoryEventCallback) {}
template <>
void CommandBufferImpl<DefaultApi>::SetUnorderedAccessBuffer(int slot, ShaderStage stage, const GpuAddress& address, size_t size) {
    PushBuffer(Nvn(this), vk::Op::BindStorageBuffer, slot, stage, address, size);
}
template <>
void CommandBufferImpl<DefaultApi>::SetVertexBuffer(int index, const GpuAddress& address, ptrdiff_t, size_t size) {
    // The stride is the vertex state's.
    PushBuffer(Nvn(this), vk::Op::BindVertexBuffer, index, 0, address, size);
}
template <>
void CommandBufferImpl<DefaultApi>::SetVertexState(const VertexStateImpl<DefaultApi>* object) {
    const VertexStateLayout& state = *reinterpret_cast<const VertexStateLayout*>(object);
    auto& c = Push<vk::CmdVertexLayout>(Nvn(this), vk::Op::BindVertexLayout);
    memset(static_cast<void*>(&c), 0, sizeof(c));
    const auto* attributes = static_cast<const vk::VertexAttribute*>(state.memory);
    const auto* buffers = reinterpret_cast<const VertexBufferLayout*>(attributes + state.attributeCount);
    c.attributeCount = std::min<uint32_t>(state.attributeCount, 16);
    c.bufferCount = std::min<uint32_t>(state.bufferCount, 16);
    std::copy(attributes, attributes + c.attributeCount, c.attributes);
    for (uint32_t i = 0; i < c.bufferCount; i++) {
        c.strides[i] = buffers[i].stride;
        c.divisors[i] = buffers[i].divisor;
    }
}
template <>
void CommandBufferImpl<DefaultApi>::Draw(PrimitiveTopology topology, int count, int first) {
    auto& c = Push<vk::CmdDraw>(Nvn(this), vk::Op::Draw);
    c.topology = Topology(topology);
    c.first = first;
    c.count = count;
    c.instances = 1;
    c.firstInstance = 0;
}
template <>
void CommandBufferImpl<DefaultApi>::DrawIndexed(PrimitiveTopology topology, IndexFormat format, const GpuAddress& indices,
                                                int count, int baseVertex, int instances, int firstInstance) {
    auto& c = Push<vk::CmdDrawIndexed>(Nvn(this), vk::Op::DrawIndexed);
    c.topology = Topology(topology);
    c.indexBytes = format == IndexFormat_Uint32 ? 4 : 2;
    c.count = count;
    c.baseVertex = baseVertex;
    c.instances = instances;
    c.firstInstance = firstInstance;
    c.address = indices.ToData()->value;
}
template <>
void CommandBufferImpl<DefaultApi>::DrawIndexed(PrimitiveTopology topology, IndexFormat format, const GpuAddress& indices,
                                                int count, int baseVertex) {
    DrawIndexed(topology, format, indices, count, baseVertex, 1, 0);
}
// The game leaves these to nvnCommandBufferBarrier; here for whoever calls them.
template <>
void CommandBufferImpl<DefaultApi>::FlushMemory(int) {
    PushWord(Nvn(this), vk::Op::Barrier, 0);
}
template <>
void CommandBufferImpl<DefaultApi>::InvalidateMemory(int) {
    PushWord(Nvn(this), vk::Op::Barrier, 0);
}
template <>
void CommandBufferImpl<DefaultApi>::SetDescriptorPool(const DescriptorPoolImpl<DefaultApi>* object) {
    auto* pool = reinterpret_cast<TDescriptorPool<DefaultApi>*>(const_cast<DescriptorPoolImpl<DefaultApi>*>(object));
    Push<vk::CmdDescriptorPool>(Nvn(this), vk::Op::SetDescriptorPool).pool =
        static_cast<vk::DescriptorPool*>(pool->ToData()->pNvnPool);
}

}  // namespace detail

}  // namespace gfx
}  // namespace nn

namespace pce {
namespace gfx {

void DrawLook(void* commandBuffer, const void* target, const void* depth, const Look& look) {
    using View = nn::gfx::TargetViewLayout;
    const View* targetView = static_cast<const View*>(target);
    const View* depthView = static_cast<const View*>(depth);
    if (targetView == nullptr || depthView == nullptr || targetView->texture == nullptr || depthView->texture == nullptr) {
        return;
    }
    NVNcommandBuffer* commands = static_cast<const nn::gfx::CommandBufferLayout*>(commandBuffer)->nvn;
    vk::CmdLook& c = nvn::Push<vk::CmdLook>(commands, vk::Op::Look);
    c.target = targetView->texture->texture;
    c.depth = depthView->texture->texture;
    vk::LookData& data = c.data;
    memcpy(data.inverse, look.inverse, sizeof(data.inverse));
    const auto set = [](float* to, const float* xyz, float w) {
        memcpy(to, xyz, 3 * sizeof(float));
        to[3] = w;
    };
    set(data.eye, look.eye, look.focus);
    set(data.forward, look.forward, 0.0f);
    set(data.light, look.light, look.weight);
    set(data.shadow, look.shadow, look.saturation);
    set(data.lift, look.lift, look.haze);
    set(data.glow, look.glow, look.glowAmount);
    set(data.sky, look.sky, look.skyAmount);
    data.misc[0] = look.keep;
    data.misc[1] = look.stars;
    data.misc[2] = look.nearShare;
    data.misc[3] = 0.0f;
    const size_t count = std::min<size_t>(look.glasses.size(), vk::LookData::GLASSES_LIMIT);
    data.size[0] = look.width;
    data.size[1] = look.height;
    data.size[2] = static_cast<int32_t>(count);
    data.size[3] = look.isForest;
    for (size_t i = 0; i < count; i++) {
        set(data.glasses[i][0], look.glasses[i].center, 0.0f);
        set(data.glasses[i][1], look.glasses[i].right, 0.0f);
        set(data.glasses[i][2], look.glasses[i].up, 0.0f);
    }
    const Remaster& r = look.remaster;
    memcpy(data.onto, look.onto, sizeof(data.onto));
    const auto put = [](float* to, float x, float y, float z, float w) {
        to[0] = x;
        to[1] = y;
        to[2] = z;
        to[3] = w;
    };
    put(data.corners, r.corners, r.cornersReach, 0.0f, 0.0f);
    put(data.rim, r.rim, r.rimWay[0], r.rimWay[1], 1.5f);
    set(data.rimColor, r.rimColor, 90.0f);
    put(data.blur, r.blur, r.sharpAt, 0.0f, 0.0f);
    put(data.grade, r.grade, r.saturation, r.contrast, 0.0f);
    set(data.darkTint, r.darkTint, 0.0f);
    set(data.lightTint, r.lightTint, 0.0f);
    // The soft light's amounts are Paper Cut's (rt_lighting), its High with more rays and with the bounce; its lengths are ten
    // times this game's.
    const bool isHigh = r.softLight >= 2;
    set(data.toLamp, r.toLamp, 0.35f);
    put(data.soft, r.softLight <= 0 ? 0.0f : isHigh ? 0.7f : 0.6f, isHigh ? 3.0f : 2.2f, isHigh ? 0.45f : 0.0f,
        isHigh ? 1.4f : 1.2f);
    put(data.softSteps, isHigh ? 10.0f : 6.0f, isHigh ? 8.0f : 6.0f, isHigh ? 16.0f : 10.0f, 3.6f);
    commands->recording->Keep(targetView->texture->texture);
    commands->recording->Keep(depthView->texture->texture);
}

}  // namespace gfx
}  // namespace pce
