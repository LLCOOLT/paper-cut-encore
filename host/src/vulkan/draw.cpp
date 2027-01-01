// The part of the renderer that runs a command list: state, render passes, draws and copies.

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <cmath>

#include "look.h"
#include "renderer.h"
#include "state_bits.h"

namespace pce {
namespace vk {

// Every image stays in this layout. Graphics cards for PCs gain next to nothing from the others, and the game samples
// targets it draws into, which no other layout allows without extensions.
static const VkImageLayout LAYOUT = VK_IMAGE_LAYOUT_GENERAL;

// Uniform slots from this one on are not the game's (tools/shaders/tool/Translation.cs).
static const int FIRST_OWN_BLOCK = 14;

template <class T>
static const T& Read(const uint64_t* record) {
    return *reinterpret_cast<const T*>(record);
}

void Renderer::Skip(uint64_t key, const char* why) {
    m_Current.skippedDraws++;
    LogOnce(0xa000000000000000ull ^ key, "A draw was left out: %s", why);
}

// --- Render passes ---

void Renderer::Synchronize() {
    EndPass();
    if (m_NeedsBarrier) {
        MemoryBarrier(m_Context->commands);
        m_NeedsBarrier = false;
    }
}

void Renderer::FlushPendingClears() {
    if ((m_PendingClearColors != 0 || m_PendingClearDepth || m_PendingClearStencil) && !m_InPass) {
        if (BeginPass()) {
            EndPass();
        } else {
            m_PendingClearColors = 0;
            m_PendingClearDepth = false;
            m_PendingClearStencil = false;
        }
    }
}

void Renderer::BeginQuerySegment() {
    if (m_QueryRuns) {
        return;
    }
    if (m_Context->usedQueries >= QUERY_LIMIT) {
        LogOnce(0x9100000001, "More sample counts in a frame than expected: some are left out");
        return;
    }
    if (m_Query.count == 0) {
        m_Query.first = m_Context->usedQueries;
    }
    vkCmdBeginQuery(m_Context->commands, m_Context->queries, m_Context->usedQueries++,
                    device.features.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
    m_Query.count++;
    m_QueryRuns = true;
}

void Renderer::EndQuerySegment() {
    if (m_QueryRuns) {
        vkCmdEndQuery(m_Context->commands, m_Context->queries, m_Context->usedQueries - 1);
        m_QueryRuns = false;
    }
}

bool Renderer::BeginPass() {
    if (m_InPass) {
        return true;
    }
    VkRenderingAttachmentInfo colors[8], depth, stencil;
    VkExtent2D extent = {~0u, ~0u};
    uint32_t layers = ~0u;
    auto attach = [&](Texture* texture, const ViewDescription& view, VkRenderingAttachmentInfo* to) {
        *to = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        to->imageLayout = LAYOUT;
        to->loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        to->storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (texture == nullptr) {
            return;
        }
        to->imageView = texture->GetView(view, Texture::USE_TARGET);
        if (to->imageView == VK_NULL_HANDLE) {
            return;
        }
        extent.width = std::min(extent.width, texture->Width(view.level));
        extent.height = std::min(extent.height, texture->Height(view.level));
        const uint32_t all = texture->description.storageDimension == 3 ? texture->Depth(view.level) : texture->description.layers;
        layers = std::min(layers, view.layerCount != 0 ? view.layerCount : std::max(all, view.layer + 1u) - view.layer);
    };
    for (uint32_t i = 0; i < m_State.targetCount; i++) {
        attach(m_State.colors[i].get(), m_State.colorViews[i], &colors[i]);
        if ((m_PendingClearColors >> i & 1) != 0 && colors[i].imageView != VK_NULL_HANDLE) {
            colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            colors[i].clearValue.color = m_PendingColorValues[i];
        }
    }
    attach(m_State.depth.get(), m_State.depthView, &depth);
    stencil = depth;
    if (depth.imageView != VK_NULL_HANDLE) {
        if (m_PendingClearDepth) {
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depth.clearValue.depthStencil.depth = m_PendingDepthValue.depth;
        }
        if (m_PendingClearStencil) {
            stencil.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            stencil.clearValue.depthStencil.stencil = m_PendingDepthValue.stencil;
        }
    }
    m_PendingClearColors = 0;
    m_PendingClearDepth = false;
    m_PendingClearStencil = false;
    if (extent.width == ~0u) {
        return false;
    }
    Synchronize();
    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent = extent;
    info.layerCount = layers;
    info.colorAttachmentCount = m_State.targetCount;
    info.pColorAttachments = colors;
    if (depth.imageView != VK_NULL_HANDLE) {
        const VkImageAspectFlags aspects = m_State.depth->format->aspects;
        info.pDepthAttachment = (aspects & VK_IMAGE_ASPECT_DEPTH_BIT) != 0 ? &depth : nullptr;
        info.pStencilAttachment = (aspects & VK_IMAGE_ASPECT_STENCIL_BIT) != 0 ? &stencil : nullptr;
    }
    vkCmdBeginRendering(m_Context->commands, &info);
    m_InPass = true;
    m_PassExtent = extent;
    m_Current.renderPasses++;
    m_Dirty |= DIRTY_VIEWPORT;
    if (m_HasQuery) {
        BeginQuerySegment();
    }
    return true;
}

void Renderer::EndPass() {
    if (!m_InPass) {
        return;
    }
    EndQuerySegment();
    vkCmdEndRendering(m_Context->commands);
    m_InPass = false;
    m_NeedsBarrier = true;
}

// --- Clears ---

/** The part of the targets inside the scissor rectangle. */
static VkRect2D ClipScissor(const CmdScissor& s, VkExtent2D extent) {
    int64_t left = std::max<int64_t>(s.x, 0), top = std::max<int64_t>(s.y, 0);
    int64_t right = std::min<int64_t>(int64_t(s.x) + s.width, extent.width);
    int64_t bottom = std::min<int64_t>(int64_t(s.y) + s.height, extent.height);
    VkRect2D rect = {};
    if (right > left && bottom > top) {
        rect.offset = {static_cast<int32_t>(left), static_cast<int32_t>(top)};
        rect.extent = {static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top)};
    }
    return rect;
}

static float LinearFromSrgb(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }
static float SrgbFromLinear(float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f; }

void Renderer::ClearTarget(const CmdClearTarget& clear) {
    if (clear.index >= m_State.targetCount || !m_State.colors[clear.index]) {
        return;
    }
    Texture* texture = m_State.colors[clear.index].get();
    const ViewDescription& view = m_State.colorViews[clear.index];
    const uint32_t formatId = view.format != 0 ? view.format : texture->description.format;
    VkClearColorValue value;
    memcpy(&value, clear.value, sizeof(value));
    ClearKind kind = clear.kind;
    if (kind != ClearKind::Float && !IsIntegerFormat(formatId)) {
        // Integers for a target that holds none: the game only does so with zero.
        for (float& v : value.float32) {
            int32_t integer;
            memcpy(&integer, &v, 4);
            v = static_cast<float>(integer);
        }
        kind = ClearKind::Float;
    }
    if (!m_InPass && (clear.mask & 0xf) == 0xf) {
        const int64_t tw = texture->Width(view.level);
        const int64_t th = texture->Height(view.level);
        const bool fullScissor = m_State.scissor.x <= 0 && m_State.scissor.y <= 0 &&
                                 int64_t(m_State.scissor.x) + m_State.scissor.width >= tw &&
                                 int64_t(m_State.scissor.y) + m_State.scissor.height >= th;
        if (fullScissor && texture->Prepare()) {
            m_PendingClearColors |= static_cast<uint8_t>(1u << clear.index);
            m_PendingColorValues[clear.index] = value;
            return;
        }
    }
    if (!BeginPass()) {
        return;
    }
    const VkRect2D rect = ClipScissor(m_State.scissor, m_PassExtent);
    if (rect.extent.width == 0) {
        return;
    }
    if ((clear.mask & 0xf) == 0xf) {
        VkClearAttachment attachment = {VK_IMAGE_ASPECT_COLOR_BIT, clear.index, {}};
        attachment.clearValue.color = value;
        VkClearRect area = {rect, 0, 1};
        vkCmdClearAttachments(m_Context->commands, 1, &attachment, 1, &area);
        return;
    }
    // Some of the channels: a triangle over everything, in a pass with this target alone.
    FlushPendingClears();
    Synchronize();
    VkRenderingAttachmentInfo color = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = texture->GetView(view, Texture::USE_TARGET);
    color.imageLayout = LAYOUT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    if (color.imageView == VK_NULL_HANDLE) {
        return;
    }
    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = rect;
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    PipelineKey key;
    memset(&key, 0, sizeof(key));
    std::array<const ShaderModule*, STAGE_COUNT> modules = {};
    modules[STAGE_VERTEX] = m_ClearModules[0].get();
    modules[STAGE_PIXEL] = m_ClearModules[1 + static_cast<int>(kind)].get();
    Program& program = *MakeProgram(modules);
    key.modules[STAGE_VERTEX] = modules[STAGE_VERTEX]->id;
    key.modules[STAGE_PIXEL] = modules[STAGE_PIXEL]->id;
    const FormatInfo* format = FindFormat(formatId);
    key.colors[0] = (format != nullptr ? format : texture->format)->format;
    key.colorCount = 1;
    key.channelMask = clear.mask & 0xf;
    key.topologyClass = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    key.polygonMode = VK_POLYGON_MODE_FILL;
    key.samples = std::max(texture->description.samples, 1u);
    auto it = m_Pipelines.find(key);
    VkPipeline pipeline = it != m_Pipelines.end() ? it->second : m_Pipelines[key] = BuildPipeline(key, program);

    VkCommandBuffer commands = m_Context->commands;
    vkCmdBeginRendering(commands, &info);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    VkViewport viewport = {0, 0, static_cast<float>(m_PassExtent.width), static_cast<float>(m_PassExtent.height), 0, 1};
    vkCmdSetViewportWithCount(commands, 1, &viewport);
    vkCmdSetScissorWithCount(commands, 1, &rect);
    vkCmdSetCullMode(commands, VK_CULL_MODE_NONE);
    vkCmdSetFrontFace(commands, VK_FRONT_FACE_COUNTER_CLOCKWISE);
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    if (!device.hasPortabilitySubset) {
        vkCmdSetPrimitiveRestartEnable(commands, VK_FALSE);
    }
    vkCmdSetDepthTestEnable(commands, VK_FALSE);
    vkCmdSetDepthWriteEnable(commands, VK_FALSE);
    vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_ALWAYS);
    vkCmdSetStencilTestEnable(commands, VK_FALSE);
    vkCmdSetStencilOp(commands, VK_STENCIL_FACE_FRONT_AND_BACK, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP,
                      VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS);
    vkCmdSetDepthBiasEnable(commands, VK_FALSE);
    vkCmdSetLineWidth(commands, 1.0f);
    vkCmdPushConstants(commands, program.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, &value);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRendering(commands);
    m_NeedsBarrier = true;
    m_BoundPipeline = VK_NULL_HANDLE;
    m_BoundTopology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    memset(m_BoundGraphicsSets, 0, sizeof(m_BoundGraphicsSets));
    m_Dirty = DIRTY_ALL;
}

void Renderer::ClearDepthStencil(const CmdClearDepthStencil& clear) {
    if (!m_State.depth) {
        return;
    }
    if (!m_InPass) {
        const VkImageAspectFlags aspects = m_State.depth->format != nullptr ? m_State.depth->format->aspects : 0;
        const bool wantDepth = clear.clearsDepth != 0 && (aspects & VK_IMAGE_ASPECT_DEPTH_BIT) != 0;
        const bool wantFullStencil = clear.stencilMask == 0xff && (aspects & VK_IMAGE_ASPECT_STENCIL_BIT) != 0;
        const bool partialStencil = clear.stencilMask != 0 && clear.stencilMask != 0xff &&
                                    (aspects & VK_IMAGE_ASPECT_STENCIL_BIT) != 0;
        const int64_t tw = m_State.depth->Width(m_State.depthView.level);
        const int64_t th = m_State.depth->Height(m_State.depthView.level);
        const bool fullScissor = m_State.scissor.x <= 0 && m_State.scissor.y <= 0 &&
                                 int64_t(m_State.scissor.x) + m_State.scissor.width >= tw &&
                                 int64_t(m_State.scissor.y) + m_State.scissor.height >= th;
        if (fullScissor && !partialStencil && (wantDepth || wantFullStencil) && m_State.depth->Prepare()) {
            if (wantDepth) {
                m_PendingClearDepth = true;
                m_PendingDepthValue.depth = clear.depth;
            }
            if (wantFullStencil) {
                m_PendingClearStencil = true;
                m_PendingDepthValue.stencil = static_cast<uint32_t>(clear.stencil);
            }
            return;
        }
    }
    if (!BeginPass()) {
        return;
    }
    const VkRect2D rect = ClipScissor(m_State.scissor, m_PassExtent);
    if (rect.extent.width == 0) {
        return;
    }
    VkClearAttachment attachment = {};
    attachment.aspectMask = (clear.clearsDepth != 0 ? VK_IMAGE_ASPECT_DEPTH_BIT : 0u) |
                            (clear.stencilMask != 0 ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
    attachment.aspectMask &= m_State.depth->format->aspects;
    attachment.clearValue.depthStencil = {clear.depth, static_cast<uint32_t>(clear.stencil)};
    VkClearRect area = {rect, 0, 1};
    if (attachment.aspectMask != 0) {
        vkCmdClearAttachments(m_Context->commands, 1, &attachment, 1, &area);
    }
}

void Renderer::ClearTexture(const CmdClearTexture& clear) {
    Texture* const cleared = Seen(clear.texture, true);
    if (!cleared->Prepare()) {
        return;
    }
    FlushPendingClears();
    Synchronize();
    m_NeedsBarrier = true;
    const Texture& texture = *cleared;
    const bool is3d = texture.description.storageDimension == 3;
    VkImageSubresourceRange range = {};
    range.baseMipLevel = clear.view.level;
    range.levelCount = 1;
    range.baseArrayLayer = is3d ? 0 : clear.view.layer;
    range.layerCount = is3d ? 1 : clear.view.layerCount != 0 ? clear.view.layerCount : VK_REMAINING_ARRAY_LAYERS;
    if (texture.format->IsDepth()) {
        range.aspectMask = clear.color[2] != 0.0f ? VK_IMAGE_ASPECT_DEPTH_BIT : 0u;
        range.aspectMask |= clear.color[3] != 0.0f ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u;
        range.aspectMask &= texture.format->aspects;
        VkClearDepthStencilValue value = {clear.color[0], static_cast<uint32_t>(clear.color[1])};
        if (range.aspectMask != 0) {
            vkCmdClearDepthStencilImage(m_Context->commands, texture.image, LAYOUT, &value, 1, &range);
        }
        return;
    }
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    VkClearColorValue value;
    memcpy(&value, clear.color, sizeof(value));
    const FormatInfo* seen = clear.view.format != 0 ? FindFormat(clear.view.format) : texture.format;
    if (IsIntegerFormat(texture.description.format)) {
        for (int i = 0; i < 4; i++) {
            value.int32[i] = static_cast<int32_t>(clear.color[i]);
        }
    } else if (seen != nullptr && seen->linear != seen->srgb) {
        // The value is for the view's format, the command takes the image's.
        const bool viewCurve = seen->format == seen->srgb, imageCurve = texture.format->format == texture.format->srgb;
        for (int i = 0; i < 3 && viewCurve != imageCurve; i++) {
            value.float32[i] = viewCurve ? SrgbFromLinear(value.float32[i]) : LinearFromSrgb(value.float32[i]);
        }
    }
    vkCmdClearColorImage(m_Context->commands, texture.image, LAYOUT, &value, 1, &range);
}

// --- Copies ---

static VkImageSubresourceLayers LayersOf(const Texture& texture, const ViewDescription& view, const Region& region) {
    const bool is3d = texture.description.storageDimension == 3;
    return {texture.format->aspects, view.level, is3d ? 0u : view.layer + static_cast<uint32_t>(region.z),
            is3d ? 1u : static_cast<uint32_t>(std::max(region.depth, 1))};
}

void Renderer::CopyTexture(const CmdCopyTexture& c) {
    Texture& from = *Seen(c.from);
    Texture& to = *Seen(c.to, true);
    if (!from.Prepare() || !to.Prepare()) {
        return;
    }
    FlushPendingClears();
    Synchronize();
    m_NeedsBarrier = true;
    // A copy past an edge is cut on the console and not allowed in Vulkan.
    Region a = c.fromRegion, b = c.toRegion;
    const bool sameSize = a.width == b.width && a.height == b.height && a.depth == b.depth;
    if (sameSize) {
        auto cut = [](int32_t& x, int32_t& other, int32_t& size, int32_t limit, int32_t otherLimit) {
            const int32_t before = std::max(std::max(-x, -other), 0);
            x += before;
            other += before;
            size = std::min(size - before, std::min(limit - x, otherLimit - other));
        };
        cut(a.x, b.x, a.width, from.Width(c.fromView.level), to.Width(c.toView.level));
        cut(a.y, b.y, a.height, from.Height(c.fromView.level), to.Height(c.toView.level));
        if (a.width <= 0 || a.height <= 0) {
            return;
        }
        b.width = a.width;
        b.height = a.height;
    }
    const VkImageSubresourceLayers fromLayers = LayersOf(from, c.fromView, a), toLayers = LayersOf(to, c.toView, b);
    const bool from3d = from.description.storageDimension == 3, to3d = to.description.storageDimension == 3;
    const bool fromSwAstc = from.format->IsUnpacked(device.hasAstc);
    const bool toSwAstc = to.format->IsUnpacked(device.hasAstc);
    const bool fromCompressed = from.format->IsCompressed() && !fromSwAstc;
    const bool toCompressed = to.format->IsCompressed() && !toSwAstc;
    const VkFormat fromFormat = from.format->IsDepth() ? from.imageFormat : from.format->ResolvedFormat(device.hasAstc, true);
    const VkFormat toFormat = to.format->IsDepth() ? to.imageFormat : to.format->ResolvedFormat(device.hasAstc, true);
    if (sameSize && (fromFormat == toFormat || (from.format->ResolvedImageBytes(device.hasAstc) == to.format->ResolvedImageBytes(device.hasAstc) &&
                                                fromCompressed == toCompressed &&
                                                (fromCompressed || IsIntegerFormat(from.description.format) != IsIntegerFormat(to.description.format)) &&
                                                !from.format->IsDepth() && !to.format->IsDepth()))) {
        VkImageCopy copy = {};
        copy.srcSubresource = fromLayers;
        copy.dstSubresource = toLayers;
        copy.srcOffset = {a.x, a.y, from3d ? a.z : 0};
        copy.dstOffset = {b.x, b.y, to3d ? b.z : 0};
        copy.extent = {static_cast<uint32_t>(a.width), static_cast<uint32_t>(a.height),
                       from3d || to3d ? static_cast<uint32_t>(std::max(a.depth, 1)) : 1};
        vkCmdCopyImage(m_Context->commands, from.image, LAYOUT, to.image, LAYOUT, 1, &copy);
        return;
    }
    if (from.format->IsDepth() != to.format->IsDepth() || (from.format->IsDepth() && fromFormat != toFormat) ||
        fromCompressed || toCompressed) {
        LogOnce(0x9200000000 | from.description.format << 16 | to.description.format,
                "A copy from format 0x%x to 0x%x is not written yet", from.description.format, to.description.format);
        return;
    }
    // Another size or format. Edges outside the images are left as they are: the game's regions are inside.
    VkImageBlit blit = {};
    blit.srcSubresource = fromLayers;
    blit.dstSubresource = toLayers;
    blit.srcOffsets[0] = {a.x, a.y, from3d ? a.z : 0};
    blit.srcOffsets[1] = {a.x + a.width, a.y + a.height, from3d ? a.z + std::max(a.depth, 1) : 1};
    blit.dstOffsets[0] = {b.x, b.y, to3d ? b.z : 0};
    blit.dstOffsets[1] = {b.x + b.width, b.y + b.height, to3d ? b.z + std::max(b.depth, 1) : 1};
    const bool linear = c.isLinear != 0 && !from.format->IsDepth() && !IsIntegerFormat(from.description.format);
    vkCmdBlitImage(m_Context->commands, from.image, LAYOUT, to.image, LAYOUT, 1, &blit,
                   linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
}

void Renderer::CopyBuffer(const CmdCopyBuffer& c, bool toTexture) {
    if (!toTexture && m_Recording != nullptr) {
        return;  // the game reads the bytes of its own frame
    }
    Texture& texture = *Seen(c.texture, toTexture);
    if (!texture.Prepare()) {
        return;
    }
    if (texture.format->IsUnpacked(device.hasAstc)) {
        LogOnce(0x9300000001, "A copy between a buffer and a texture that is unpacked is not written yet");
        return;
    }
    const BufferPlace place = Locate(c.address, 0);
    if (place.buffer == VK_NULL_HANDLE) {
        LogOnce(0x9300000002, "A copy names a buffer outside the memory pools");
        return;
    }
    FlushPendingClears();
    Synchronize();
    m_NeedsBarrier = true;
    VkBufferImageCopy copy = {};
    copy.bufferOffset = place.offset;
    copy.bufferRowLength = c.rowTexels > static_cast<uint32_t>(c.region.width) ? c.rowTexels : 0;
    copy.bufferImageHeight = c.imageRows > static_cast<uint32_t>(c.region.height) ? c.imageRows : 0;
    copy.imageSubresource = LayersOf(texture, c.view, c.region);
    if (texture.format->IsDepth()) {
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    }
    const bool is3d = texture.description.storageDimension == 3;
    copy.imageOffset = {c.region.x, c.region.y, is3d ? c.region.z : 0};
    // Cut at the edge, like the console.
    const int32_t width = std::min<int32_t>(c.region.width, texture.Width(c.view.level) - c.region.x);
    const int32_t height = std::min<int32_t>(c.region.height, texture.Height(c.view.level) - c.region.y);
    if (width <= 0 || height <= 0 || c.region.x < 0 || c.region.y < 0) {
        return;
    }
    if (width < c.region.width && copy.bufferRowLength == 0) {
        copy.bufferRowLength = c.region.width;
    }
    if (height < c.region.height && copy.bufferImageHeight == 0) {
        copy.bufferImageHeight = c.region.height;
    }
    copy.imageExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height),
                        is3d ? static_cast<uint32_t>(std::max(c.region.depth, 1)) : 1};
    if (toTexture) {
        vkCmdCopyBufferToImage(m_Context->commands, place.buffer, texture.image, LAYOUT, 1, &copy);
    } else {
        vkCmdCopyImageToBuffer(m_Context->commands, texture.image, LAYOUT, place.buffer, 1, &copy);
    }
}

// --- Programs and pipelines ---

Renderer::Program* Renderer::MakeProgram(const std::array<const ShaderModule*, STAGE_COUNT>& modules) {
    std::unique_ptr<Program>& slot = m_Programs[modules];
    if (slot) {
        return slot.get();
    }
    slot.reset(new Program);
    Program& program = *slot;
    program.modules = modules;
    for (const ShaderModule* module : modules) {
        if (module == nullptr) {
            continue;
        }
        for (const ShaderBinding& b : module->bindings) {
            program.sets[b.set].bindings.push_back(b);
            program.setCount = std::max(program.setCount, b.set + 1);
            program.usesTables |= b.kind == BindingKind::TextureTable || b.kind == BindingKind::SamplerTable;
        }
    }
    VkDescriptorSetLayout layouts[6];
    for (int i = 0; i < program.setCount; i++) {
        Program::Set& set = program.sets[i];
        if (i >= 4) {
            set.layout = layouts[i] = TableLayout(i - 4);
            continue;
        }
        if (i == SMALL_TABLE_SET && program.usesTables) {
            set.layout = layouts[i] = TableLayout(2);
            for (const ShaderBinding& b : set.bindings) {
                if (b.kind == BindingKind::Image) {
                    Log("A program has images and small tables in one set: its images are missing");
                }
            }
            continue;
        }
        std::sort(set.bindings.begin(), set.bindings.end(),
                  [](const ShaderBinding& a, const ShaderBinding& b) { return a.binding < b.binding; });
        // A module can name one binding twice, with different types of the same contents.
        set.bindings.erase(std::unique(set.bindings.begin(), set.bindings.end(),
                                       [](const ShaderBinding& a, const ShaderBinding& b) { return a.binding == b.binding; }),
                           set.bindings.end());
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        for (const ShaderBinding& b : set.bindings) {
            bindings.push_back({b.binding, b.type, std::max(b.count, 1u), static_cast<VkShaderStageFlags>(StageFlag(b.stage)), nullptr});
        }
        VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        Check(vkCreateDescriptorSetLayout(device.device, &info, nullptr, &set.layout), "vkCreateDescriptorSetLayout");
        layouts[i] = set.layout;
    }
    VkPipelineLayoutCreateInfo info = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    info.setLayoutCount = static_cast<uint32_t>(program.setCount);
    info.pSetLayouts = layouts;
    VkPushConstantRange push = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16};
    if (modules[STAGE_PIXEL] != nullptr) {
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &push;
    }
    Check(vkCreatePipelineLayout(device.device, &info, nullptr, &program.layout), "vkCreatePipelineLayout");
    return &program;
}

Renderer::Program* Renderer::FindProgram(bool compute) {
    std::array<const ShaderModule*, STAGE_COUNT> modules = {};
    const ShaderProgram::Code* codes[STAGE_COUNT] = {};
    for (int i = 0; i < STAGE_COUNT; i++) {
        if ((i == STAGE_COMPUTE) == compute && m_State.programs[i] && m_State.programs[i]->stages[i].code != nullptr) {
            codes[i] = &m_State.programs[i]->stages[i];
        }
    }
    if (codes[compute ? STAGE_COMPUTE : STAGE_VERTEX] == nullptr) {
        return nullptr;
    }
    if (codes[STAGE_DOMAIN] != nullptr && codes[STAGE_HULL] == nullptr) {
        // The console passes the patch on by itself; Vulkan needs a hull shader made for these two stages.
        LogOnce(0x9400000002, "Tessellation without a hull shader is not written yet");
        return nullptr;
    }
    for (int i = 0; i < STAGE_COUNT; i++) {
        if (codes[i] != nullptr) {
            modules[i] = shaders.Find(codes, i);
            if (modules[i] == nullptr) {
                return nullptr;
            }
        }
    }
    Program* program = MakeProgram(modules);
    if (program->usesTables && !device.hasTables) {
        LogOnce(0x9400000001, "This graphics card cannot do textures by handle");
        return nullptr;
    }
    return program;
}

/** The class a pipeline is made for; the topology itself is set for each draw. */
static uint32_t ClassOf(VkPrimitiveTopology topology) {
    switch (topology) {
    case VK_PRIMITIVE_TOPOLOGY_POINT_LIST: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:
    case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:
    case VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY:
    case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case VK_PRIMITIVE_TOPOLOGY_PATCH_LIST: return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
    default: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

VkPipeline Renderer::FindPipeline(Program& program, VkPrimitiveTopology topology) {
    PipelineKey key;
    memset(&key, 0, sizeof(key));
    for (int i = 0; i < STAGE_COMPUTE; i++) {
        key.modules[i] = program.modules[i] != nullptr ? program.modules[i]->id : 0;
    }
    const uint32_t outputs = program.modules[STAGE_PIXEL] != nullptr ? program.modules[STAGE_PIXEL]->outputs : 0;
    key.colorCount = m_State.targetCount;
    key.samples = 1;
    for (uint32_t i = 0; i < m_State.targetCount; i++) {
        const Texture* texture = m_State.colors[i].get();
        if (texture == nullptr || texture->format == nullptr) {
            continue;
        }
        const uint32_t id = m_State.colorViews[i].format != 0 ? m_State.colorViews[i].format : texture->description.format;
        const FormatInfo* format = FindFormat(id);
        key.colors[i] = (format != nullptr ? format : texture->format)->format;
        key.samples = std::max(texture->description.samples, 1u);
        // What the shader does not write would be undefined; it is left alone instead.
        key.channelMask |= (outputs >> i & 1) != 0 ? m_State.channelMask & 0xfu << (4 * i) : 0;
        if ((m_State.colorState >> i & 1) != 0 && !IsIntegerFormat(id)) {
            key.colorState |= 1u << i;
            key.blend[i] = m_State.blend[i] >> 8 << 8;
        }
    }
    if ((m_State.colorState >> ColorBits::LOGIC_ENABLED & 1) != 0) {
        key.colorState |= m_State.colorState & ~0xffu;
    }
    if (m_State.depth && m_State.depth->format != nullptr) {
        key.depth = m_State.depth->imageFormat;
        key.samples = std::max(m_State.depth->description.samples, 1u);
    }
    key.topologyClass = ClassOf(topology);
    key.patchSize = topology == VK_PRIMITIVE_TOPOLOGY_PATCH_LIST ? m_State.patchSize : 0;
    const uint32_t mode = m_State.polygon >> PolygonBits::MODE & 3;
    key.polygonMode = !device.features.fillModeNonSolid || mode == 2 ? VK_POLYGON_MODE_FILL : mode == 1 ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_POINT;
    key.depthClamp = m_State.depthClamp && device.features.depthClamp;
    if (m_State.conservative && device.hasConservativeRaster) {
        key.conservative = 1;
        key.dilate = std::min(m_State.dilate, device.maxOverestimation);
    }
    const uint32_t inputs = program.modules[STAGE_VERTEX]->inputs;
    uint32_t described = 0;
    for (uint32_t i = 0; i < m_State.layout.attributeCount; i++) {
        const VertexAttribute& attribute = m_State.layout.attributes[i];
        if (attribute.location < 32 && (inputs >> attribute.location & 1) != 0 && (described >> attribute.location & 1) == 0) {
            described |= 1u << attribute.location;
            key.attributes[key.attributeCount++] = attribute;
            if (attribute.buffer < 16 && m_State.layout.divisors[attribute.buffer] != 0) {
                key.divisors |= 1u << attribute.buffer;
            }
            if (!device.hasDynamicStride && attribute.buffer < 16 && attribute.buffer < m_State.layout.bufferCount) {
                key.strides[attribute.buffer] = static_cast<uint32_t>(m_State.layout.strides[attribute.buffer]);
            }
        }
    }
    auto it = m_Pipelines.find(key);
    if (it != m_Pipelines.end()) {
        return it->second;
    }
    const bool hadDynamicStride = device.hasDynamicStride;
    const VkPipeline pipeline = BuildPipeline(key, program);
    if (hadDynamicStride && !device.hasDynamicStride) {
        return FindPipeline(program, topology);  // once: the driver has just refused strides that are set with the buffer
    }
    return m_Pipelines[key] = pipeline;
}

VkPipeline Renderer::BuildPipeline(const PipelineKey& key, Program& program) {
    VkPipelineShaderStageCreateInfo stages[STAGE_COUNT];
    uint32_t stageCount = 0;
    for (int i = 0; i < STAGE_COMPUTE; i++) {
        if (program.modules[i] != nullptr) {
            VkPipelineShaderStageCreateInfo& stage = stages[stageCount++];
            stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            stage.stage = StageFlag(i);
            stage.module = program.modules[i]->module;
            stage.pName = "main";
        }
    }

    // The vertex inputs. One that the layout lacks reads zeros from a buffer of ours, the last binding.
    const uint32_t MISSING_BUFFER = 16;
    std::vector<VkVertexInputAttributeDescription> attributes;
    std::vector<VkVertexInputBindingDescription> buffers;
    uint32_t used = 0, described = 0;
    const uint32_t integers = program.modules[STAGE_VERTEX]->integerInputs;
    for (uint32_t i = 0; i < key.attributeCount; i++) {
        const VertexAttribute& a = key.attributes[i];
        VkFormat format = FindVertexFormat(a.format);
        if (format == VK_FORMAT_UNDEFINED) {
            LogOnce(0x9500000000 | a.format, "Vertex format 0x%x is not known", a.format);
            format = VK_FORMAT_R32G32B32A32_SFLOAT;
        }
        if (IsIntegerFormat(a.format) != ((integers >> a.location & 1) != 0)) {
            // The whole layout and the shader, since the two do not belong together: the wrong one of them has to be found.
            std::string layout;
            for (uint32_t k = 0; k < key.attributeCount; k++) {
                char text[48];
                snprintf(text, sizeof(text), " %u:0x%x", key.attributes[k].location, key.attributes[k].format);
                layout += text;
            }
            LogOnce(0x9500010000 | a.format, "Vertex format 0x%x at location %u: the shader %016llx reads it as %s (layout%s)", a.format,
                    a.location, static_cast<unsigned long long>(program.modules[STAGE_VERTEX]->code),
                    IsIntegerFormat(a.format) ? "floats" : "integers", layout.c_str());
        }
        attributes.push_back({a.location, a.buffer, format, a.offset});
        described |= 1u << a.location;
        used |= 1u << a.buffer;
    }
    for (uint32_t i = 0; i < 32; i++) {
        if ((program.modules[STAGE_VERTEX]->inputs >> i & 1) != 0 && (described >> i & 1) == 0) {
            attributes.push_back({i, MISSING_BUFFER,
                                  (integers >> i & 1) != 0 ? VK_FORMAT_R32G32B32A32_UINT : VK_FORMAT_R32G32B32A32_SFLOAT, 0});
            used |= 1u << MISSING_BUFFER;
        }
    }
    for (uint32_t i = 0; i <= MISSING_BUFFER; i++) {
        if ((used >> i & 1) != 0) {
            // The stride is set with the buffer, where the driver can do that.
            buffers.push_back({i, i < 16 ? key.strides[i] : 0, (key.divisors >> i & 1) != 0 ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX});
        }
    }
    VkPipelineVertexInputStateCreateInfo vertexInput = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
    vertexInput.pVertexAttributeDescriptions = attributes.data();
    vertexInput.vertexBindingDescriptionCount = static_cast<uint32_t>(buffers.size());
    vertexInput.pVertexBindingDescriptions = buffers.data();

    VkPipelineInputAssemblyStateCreateInfo assembly = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = static_cast<VkPrimitiveTopology>(key.topologyClass);
    VkPipelineTessellationStateCreateInfo tessellation = {VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO};
    tessellation.patchControlPoints = std::max(key.patchSize, 1u);
    VkPipelineViewportStateCreateInfo viewport = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};

    VkPipelineRasterizationStateCreateInfo raster = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = static_cast<VkPolygonMode>(key.polygonMode);
    raster.depthClampEnable = key.depthClamp;
    raster.lineWidth = 1.0f;
    VkPipelineRasterizationConservativeStateCreateInfoEXT conservative = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_CONSERVATIVE_STATE_CREATE_INFO_EXT};
    if (key.conservative != 0) {
        conservative.conservativeRasterizationMode = VK_CONSERVATIVE_RASTERIZATION_MODE_OVERESTIMATE_EXT;
        conservative.extraPrimitiveOverestimationSize = key.dilate;
        raster.pNext = &conservative;
    }
    VkPipelineMultisampleStateCreateInfo multisample = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = static_cast<VkSampleCountFlagBits>(key.samples);
    VkPipelineDepthStencilStateCreateInfo depthStencil = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};

    VkPipelineColorBlendAttachmentState targets[8] = {};
    for (uint32_t i = 0; i < key.colorCount; i++) {
        const uint64_t bits = key.blend[i];
        targets[i].colorWriteMask = key.channelMask >> (4 * i) & 0xf;
        if ((key.colorState >> i & 1) != 0) {
            targets[i].blendEnable = VK_TRUE;
            targets[i].srcColorBlendFactor = static_cast<VkBlendFactor>(bits >> BlendBits::SOURCE_COLOR & 0xff);
            targets[i].dstColorBlendFactor = static_cast<VkBlendFactor>(bits >> BlendBits::DESTINATION_COLOR & 0xff);
            targets[i].srcAlphaBlendFactor = static_cast<VkBlendFactor>(bits >> BlendBits::SOURCE_ALPHA & 0xff);
            targets[i].dstAlphaBlendFactor = static_cast<VkBlendFactor>(bits >> BlendBits::DESTINATION_ALPHA & 0xff);
            targets[i].colorBlendOp = static_cast<VkBlendOp>(bits >> BlendBits::COLOR_FUNCTION & 0xf);
            targets[i].alphaBlendOp = static_cast<VkBlendOp>(bits >> BlendBits::ALPHA_FUNCTION & 0xf);
        }
    }
    VkPipelineColorBlendStateCreateInfo blend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.logicOpEnable = (key.colorState >> ColorBits::LOGIC_ENABLED & 1) != 0 && device.features.logicOp;
    blend.logicOp = static_cast<VkLogicOp>(key.colorState >> ColorBits::LOGIC_OPERATION & 0xf);
    blend.attachmentCount = key.colorCount;
    blend.pAttachments = targets;

    VkDynamicState states[20];
    uint32_t stateCount = 0;
    states[stateCount++] = VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT;
    states[stateCount++] = VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT;
    states[stateCount++] = VK_DYNAMIC_STATE_LINE_WIDTH;
    states[stateCount++] = VK_DYNAMIC_STATE_DEPTH_BIAS;
    states[stateCount++] = VK_DYNAMIC_STATE_BLEND_CONSTANTS;
    states[stateCount++] = VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK;
    states[stateCount++] = VK_DYNAMIC_STATE_STENCIL_WRITE_MASK;
    states[stateCount++] = VK_DYNAMIC_STATE_STENCIL_REFERENCE;
    states[stateCount++] = VK_DYNAMIC_STATE_CULL_MODE;
    states[stateCount++] = VK_DYNAMIC_STATE_FRONT_FACE;
    states[stateCount++] = VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY;
    states[stateCount++] = VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE;
    states[stateCount++] = VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE;
    states[stateCount++] = VK_DYNAMIC_STATE_DEPTH_COMPARE_OP;
    states[stateCount++] = VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE;
    states[stateCount++] = VK_DYNAMIC_STATE_STENCIL_OP;
    states[stateCount++] = VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE;
    if (!device.hasPortabilitySubset) {
        states[stateCount++] = VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE;
    }
    if (!buffers.empty() && device.hasDynamicStride) {
        states[stateCount++] = VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE;
    }
    VkPipelineDynamicStateCreateInfo dynamic = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = stateCount;
    dynamic.pDynamicStates = states;

    VkPipelineRenderingCreateInfo rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = key.colorCount;
    rendering.pColorAttachmentFormats = key.colors;
    rendering.depthAttachmentFormat = key.depth;
    const bool hasStencil = key.depth == VK_FORMAT_D24_UNORM_S8_UINT || key.depth == VK_FORMAT_D32_SFLOAT_S8_UINT;
    rendering.stencilAttachmentFormat = hasStencil ? key.depth : VK_FORMAT_UNDEFINED;

    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering};
    info.stageCount = stageCount;
    info.pStages = stages;
    info.pVertexInputState = &vertexInput;
    info.pInputAssemblyState = &assembly;
    info.pTessellationState = key.patchSize != 0 ? &tessellation : nullptr;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depthStencil;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = program.layout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkResult result = vkCreateGraphicsPipelines(device.device, m_PipelineCache, 1, &info, nullptr, &pipeline);
    if (result == VK_ERROR_FEATURE_NOT_PRESENT && !buffers.empty() && device.hasDynamicStride) {
        Log("This driver takes no strides with the buffers: they go into the pipelines");
        device.hasDynamicStride = false;
        m_Dirty |= DIRTY_VERTEX_BUFFERS;
        return VK_NULL_HANDLE;
    }
    if (result != VK_SUCCESS) {
        Log("A pipeline could not be built: VkResult %d, vertex %016llx, pixel %016llx%s", static_cast<int>(result),
            static_cast<unsigned long long>(program.modules[STAGE_VERTEX] != nullptr ? program.modules[STAGE_VERTEX]->code : 0),
            static_cast<unsigned long long>(program.modules[STAGE_PIXEL] != nullptr ? program.modules[STAGE_PIXEL]->code : 0),
            program.usesTables ? ", with textures by handle" : "");
        pipeline = VK_NULL_HANDLE;
    }
    m_Current.pipelinesBuilt++;
    m_PipelinesBuiltSinceSave++;
    return pipeline;
}

// --- Descriptors ---

VkDescriptorSet Renderer::AllocateSet(VkDescriptorSetLayout layout) {
    Context& context = *m_Context;
    for (int attempt = 0; attempt < 2; attempt++) {
        if (context.usedPools < context.descriptorPools.size()) {
            VkDescriptorSetAllocateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            info.descriptorPool = context.descriptorPools[context.usedPools];
            info.descriptorSetCount = 1;
            info.pSetLayouts = &layout;
            VkDescriptorSet set;
            if (vkAllocateDescriptorSets(device.device, &info, &set) == VK_SUCCESS) {
                return set;
            }
            context.usedPools++;
        }
        if (context.usedPools >= context.descriptorPools.size()) {
            const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8192},
                                                  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2048},
                                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8192},
                                                  {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, device.hasSmallTables ? 16 * 1024u : 1024u},
                                                  {VK_DESCRIPTOR_TYPE_SAMPLER, device.hasSmallTables ? 2048u : 1024u},
                                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 512}};
            VkDescriptorPoolCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            info.maxSets = 2048;
            info.poolSizeCount = sizeof(sizes) / sizeof(sizes[0]);
            info.pPoolSizes = sizes;
            VkDescriptorPool pool;
            Check(vkCreateDescriptorPool(device.device, &info, nullptr, &pool), "vkCreateDescriptorPool");
            context.descriptorPools.push_back(pool);
        }
    }
    Log("No descriptor set");
    abort();
}

bool Renderer::BindDescriptors(Program& program, bool compute) {
    // The game registers textures at any time; new contents of its pools count as a change.
    DescriptorPool* textures = m_State.textures.get();
    DescriptorPool* samplers = m_State.samplers.get();
    uint32_t versions = (textures != nullptr ? textures->version.load() : 0) * 31 + (samplers != nullptr ? samplers->version.load() : 0);
    uint32_t& dirty = compute ? m_ComputeSets : m_GraphicsSets;
    uint32_t& seen = compute ? m_ComputeVersions : m_GraphicsVersions;
    if (versions != seen) {
        seen = versions;
        dirty |= 1u << 2 | 1u << 3;
    }
    const VkPipelineBindPoint point = compute ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS;
    union Info {
        VkDescriptorBufferInfo buffer;
        VkDescriptorImageInfo image;
    };
    Info infos[96];
    VkWriteDescriptorSet writes[96];
    VkDescriptorSet* boundSets = compute ? m_BoundComputeSets : m_BoundGraphicsSets;
    if (program.usesTables && device.hasSmallTables) {
        UpdateSmallTables();
    } else if (program.usesTables) {
        UpdateTables();
    }
    for (int s = 0; s < program.setCount; s++) {
        const Program::Set& set = program.sets[s];
        if (s == SMALL_TABLE_SET && program.usesTables && device.hasSmallTables) {
            if (boundSets[s] != m_Context->tables.small) {
                boundSets[s] = m_Context->tables.small;
                vkCmdBindDescriptorSets(m_Context->commands, point, program.layout, s, 1, &boundSets[s], 0, nullptr);
            }
            continue;
        }
        if ((dirty >> s & 1) == 0) {
            continue;
        }
        if (s >= 4) {
            VkDescriptorSet tableSet = m_Context->tables.sets[s - 4];
            if (boundSets[s] != tableSet) {
                boundSets[s] = tableSet;
                vkCmdBindDescriptorSets(m_Context->commands, point, program.layout, s, 1, &tableSet, 0, nullptr);
            }
            continue;
        }
        std::unique_lock<std::mutex> texLock;
        std::unique_lock<std::mutex> smpLock;
        if ((s == 2 || s == 3) && textures != nullptr) {
            texLock = std::unique_lock<std::mutex>(textures->mutex);
            if (s == 2 && samplers != nullptr) {
                smpLock = std::unique_lock<std::mutex>(samplers->mutex);
            }
        }
        size_t count = 0;
        for (const ShaderBinding& b : set.bindings) {
            if (count == 96) {
                break;
            }
            Info& info = infos[count];
            memset(&info, 0, sizeof(info));
            switch (b.kind) {
            case BindingKind::Uniform:
            case BindingKind::UniformAsStorage:
            case BindingKind::Storage: {
                const VkPhysicalDeviceLimits& limits = device.properties.limits;
                const VkDeviceSize zeroSize = b.kind == BindingKind::Uniform
                                                  ? std::min<VkDeviceSize>(m_ZeroBuffer.size, limits.maxUniformBufferRange)
                                                  : m_ZeroBuffer.size;
                BoundBuffer bound;
                if (b.kind == BindingKind::Storage) {
                    bound = m_State.storage[b.stage][b.slot];
                } else if (b.kind == BindingKind::Uniform && b.slot >= FIRST_OWN_BLOCK) {
                    info.buffer = {m_ZeroBuffer.buffer, 0, zeroSize};
                    break;
                } else {
                    bound = m_State.uniforms[b.stage][b.slot];
                }
                BufferPlace place;
                if (bound.address != 0 && bound.size != 0) {
                    place = Locate(bound.address, bound.size, b.kind == BindingKind::Storage && b.isWritten);
                }
                if (place.buffer == VK_NULL_HANDLE) {
                    const uint64_t age = m_NextSerial.load() - bound.serial;
                    // A model without bones of its own binds no matrices, and its shader doesn't read them: the slot still
                    // names those of the model before it, which may be gone by now.
                    const int MATRICES = 5;
                    const bool isLeftover = b.kind != BindingKind::Storage && b.stage == STAGE_VERTEX && b.slot == MATRICES && age != 0;
                    if (bound.address != 0 && !isLeftover) {
                        LogOnce(0x9600000100 + (static_cast<uint64_t>(b.stage) << 6 | b.slot << 1 | (b.kind == BindingKind::Storage)) + (age == 0 ? 0x10000 : 0),
                                "A shader's buffer is outside the memory pools: %s %d of stage %d in shader %llu, %llu bytes, bound %llu submissions ago",
                                b.kind == BindingKind::Storage ? "storage" : "uniforms", b.slot, b.stage,
                                static_cast<unsigned long long>(program.modules[b.stage] != nullptr ? program.modules[b.stage]->id : 0),
                                static_cast<unsigned long long>(bound.size), static_cast<unsigned long long>(age));
                    }
                    info.buffer = {m_ZeroBuffer.buffer, 0, zeroSize};
                    break;
                }
                const VkDeviceSize alignment = b.kind != BindingKind::Uniform ? limits.minStorageBufferOffsetAlignment
                                                                              : limits.minUniformBufferOffsetAlignment;
                if (place.offset % alignment != 0) {
                    LogOnce(0x9600000001 + s, "A shader's buffer starts at a place this graphics card cannot use (alignment %u)",
                            static_cast<unsigned>(alignment));
                    info.buffer = {m_ZeroBuffer.buffer, 0, zeroSize};
                    break;
                }
                VkDeviceSize size = std::min(bound.size, place.available);
                if (b.kind == BindingKind::Uniform) {
                    size = std::min<VkDeviceSize>(size, limits.maxUniformBufferRange);
                    if (size == 0) {
                        info.buffer = {m_ZeroBuffer.buffer, 0, zeroSize};
                        break;
                    }
                } else {
                    size = std::min<VkDeviceSize>((size + 3) & ~VkDeviceSize(3), place.available);
                    if (size < 4) {
                        info.buffer = {m_ZeroBuffer.buffer, 0, zeroSize};
                        break;
                    }
                }
                info.buffer = {place.buffer, place.offset, size};
                break;
            }
            case BindingKind::Texture:
            case BindingKind::ImageAsTexture:
            case BindingKind::Image: {
                info.image.imageLayout = LAYOUT;
                info.image.sampler = b.kind == BindingKind::Image ? VK_NULL_HANDLE : m_DefaultSampler;
                info.image.imageView = GetDummyView(b.viewType);
                const uint64_t handle = b.kind != BindingKind::Texture ? m_State.imageHandles[b.stage][b.slot]
                                                                     : m_State.textureHandles[b.stage][b.slot];
                if (handle == ~0ull) {
                    break;
                }
                // A handle is a texture's index with a sampler's above it, as in the console's hardware.
                const uint32_t textureIndex = handle & 0xfffff, samplerIndex = handle >> 20 & 0xfff;
                Texture* texture = nullptr;
                ViewDescription view;
                if (textures != nullptr && textureIndex < textures->textures.size()) {
                    texture = textures->textures[textureIndex].texture.get();
                    view = textures->textures[textureIndex].view;
                }
                texture = Seen(texture, b.kind == BindingKind::Image && b.isWritten);
                if (texture != nullptr) {
                    const VkImageView resolved = texture->GetView(
                        view, b.kind == BindingKind::Image ? Texture::USE_STORAGE : Texture::USE_SAMPLED, b.viewType);
                    if (resolved != VK_NULL_HANDLE) {
                        info.image.imageView = resolved;
                    }
                }
                // Integers cannot be filtered; the default sampler does not.
                const uint32_t format = texture == nullptr ? 0 : view.format != 0 ? view.format : texture->description.format;
                if (samplers != nullptr && b.kind == BindingKind::Texture && !IsIntegerFormat(format)) {
                    if (samplerIndex < samplers->samplers.size() && samplers->samplers[samplerIndex] != VK_NULL_HANDLE) {
                        info.image.sampler = Tune(samplers->samplers[samplerIndex]);
                    }
                }
                break;
            }
            default: return false;
            }
            VkWriteDescriptorSet& write = writes[count];
            write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstBinding = b.binding;
            write.descriptorCount = 1;
            write.descriptorType = b.type;
            write.pBufferInfo = &info.buffer;
            write.pImageInfo = &info.image;
            count++;
        }
        // Sets with the same contents are shared within a submission.
        uint64_t hash = reinterpret_cast<uint64_t>(set.layout) * 0x9e3779b97f4a7c15ull;
        const uint64_t* words = reinterpret_cast<const uint64_t*>(infos);
        for (size_t i = 0; i < count * sizeof(Info) / 8; i++) {
            hash = (hash ^ words[i]) * 0xff51afd7ed558ccdull;
            hash ^= hash >> 32;
        }
        VkDescriptorSet& cached = m_Context->sets[hash];
        if (cached == VK_NULL_HANDLE) {
            cached = AllocateSet(set.layout);
            for (size_t i = 0; i < count; i++) {
                writes[i].dstSet = cached;
            }
            vkUpdateDescriptorSets(device.device, static_cast<uint32_t>(count), writes, 0, nullptr);
        }
        if (boundSets[s] != cached) {
            boundSets[s] = cached;
            vkCmdBindDescriptorSets(m_Context->commands, point, program.layout, s, 1, &cached, 0, nullptr);
        }
    }
    dirty = 0;
    return true;
}

// --- Draws ---

void Renderer::ApplyDynamicState(VkPrimitiveTopology topology) {
    VkCommandBuffer commands = m_Context->commands;
    if (topology != m_BoundTopology) {
        vkCmdSetPrimitiveTopology(commands, topology);
        m_BoundTopology = topology;
    }
    if (m_Dirty == 0) {
        return;
    }
    if ((m_Dirty & DIRTY_VIEWPORT) != 0) {
        const CmdViewport& v = m_State.viewport;
        // Row 0 is at clip y = -1, as on the console; presenting turns the picture over. Sizes of zero are not allowed.
        const float height = v.height != 0.0f ? v.height : 1.0f;
        const float width = v.width > 0.0f ? v.width : 1.0f;
        VkViewport viewport = {v.x, v.y, width, height, std::min(std::max(v.nearDepth, 0.0f), 1.0f),
                               std::min(std::max(v.farDepth, 0.0f), 1.0f)};
        vkCmdSetViewportWithCount(commands, 1, &viewport);
        VkRect2D scissor = ClipScissor(m_State.scissor, m_PassExtent);
        vkCmdSetScissorWithCount(commands, 1, &scissor);
    }
    if ((m_Dirty & DIRTY_RASTER) != 0) {
        const uint32_t polygon = m_State.polygon;
        // NVN's faces: 1 front, 2 back; Vulkan's bits are the same.
        vkCmdSetCullMode(commands, polygon >> PolygonBits::CULL & 3);
        // The game's directions are for y up, Vulkan's for y down.
        vkCmdSetFrontFace(commands, (polygon >> PolygonBits::COUNTER_CLOCKWISE & 1) != 0 ? VK_FRONT_FACE_CLOCKWISE
                                                                                         : VK_FRONT_FACE_COUNTER_CLOCKWISE);
        const float* bias = m_State.depthBias;
        vkCmdSetDepthBiasEnable(commands, bias[0] != 0.0f || bias[2] != 0.0f);
        vkCmdSetDepthBias(commands, bias[0], device.features.depthBiasClamp ? bias[1] : 0.0f, bias[2]);
        const float* range = device.properties.limits.lineWidthRange;
        vkCmdSetLineWidth(commands, device.features.wideLines ? std::min(std::max(m_State.lineWidth, range[0]), range[1]) : 1.0f);
        if (!device.hasPortabilitySubset) {
            vkCmdSetPrimitiveRestartEnable(commands, VK_FALSE);
        }
    }
    if ((m_Dirty & DIRTY_DEPTH_STENCIL) != 0) {
        const uint64_t w = m_State.depthStencil;
        // NVN counts comparisons and operations from 1.
        auto compare = [](uint32_t function) { return static_cast<VkCompareOp>(function >= 1 && function <= 8 ? function - 1 : 7); };
        auto operation = [](uint32_t op) { return static_cast<VkStencilOp>(op >= 1 && op <= 8 ? op - 1 : 0); };
        vkCmdSetDepthTestEnable(commands, DepthStencilBits::DepthTest(w) != 0);
        vkCmdSetDepthWriteEnable(commands, DepthStencilBits::DepthWrite(w) != 0);
        vkCmdSetDepthCompareOp(commands, compare(static_cast<uint32_t>(DepthStencilBits::DepthFunc(w))));
        vkCmdSetStencilTestEnable(commands, DepthStencilBits::StencilTest(w) != 0);
        for (int side = 0; side < 2; side++) {
            vkCmdSetStencilOp(commands, side == 0 ? VK_STENCIL_FACE_FRONT_BIT : VK_STENCIL_FACE_BACK_BIT,
                              operation(DepthStencilBits::Side(w, side, 1)), operation(DepthStencilBits::Side(w, side, 3)),
                              operation(DepthStencilBits::Side(w, side, 2)), compare(DepthStencilBits::Side(w, side, 0)));
        }
    }
    if ((m_Dirty & DIRTY_STENCIL_VALUES) != 0) {
        for (int side = 0; side < 2; side++) {
            const VkStencilFaceFlags face = side == 0 ? VK_STENCIL_FACE_FRONT_BIT : VK_STENCIL_FACE_BACK_BIT;
            vkCmdSetStencilCompareMask(commands, face, m_State.stencil[0][side]);
            vkCmdSetStencilWriteMask(commands, face, m_State.stencil[1][side]);
            vkCmdSetStencilReference(commands, face, m_State.stencil[2][side]);
        }
    }
    if ((m_Dirty & DIRTY_BLEND_COLOR) != 0) {
        vkCmdSetBlendConstants(commands, m_State.blendColor);
    }
    const bool hasInputs = m_DrawProgram->modules[STAGE_VERTEX]->inputs != 0;
    if ((m_Dirty & DIRTY_VERTEX_BUFFERS) != 0 && hasInputs) {
        for (uint32_t mask = m_DirtyVertexSlots & 0xffffu; mask != 0; mask &= mask - 1) {
            const int i = __builtin_ctz(mask);
            const BoundBuffer& bound = m_State.vertexBuffers[i];
            BufferPlace place;
            if (bound.address != 0 && bound.size != 0) {
                place = Locate(bound.address, bound.size);
            }
            if (place.buffer != VK_NULL_HANDLE) {
                m_VertexBuffers[i] = place.buffer;
                m_VertexOffsets[i] = place.offset;
                m_VertexSizes[i] = std::min(bound.size, place.available);
            } else {
                m_VertexBuffers[i] = m_ZeroBuffer.buffer;
                m_VertexOffsets[i] = 0;
                m_VertexSizes[i] = m_ZeroBuffer.size;
            }
        }
        m_DirtyVertexSlots = 0;
        for (int i = 0; i < 16; i++) {
            m_VertexStrides[i] = static_cast<uint32_t>(i) < m_State.layout.bufferCount ? m_State.layout.strides[i] : 0;
        }
        m_VertexBuffers[16] = m_ZeroBuffer.buffer;
        m_VertexOffsets[16] = 0;
        m_VertexSizes[16] = m_ZeroBuffer.size;
        m_VertexStrides[16] = 0;
        vkCmdBindVertexBuffers2(commands, 0, 17, m_VertexBuffers, m_VertexOffsets, m_VertexSizes,
                                device.hasDynamicStride ? m_VertexStrides : nullptr);
    }
    m_Dirty &= DIRTY_PIPELINE | DIRTY_PROGRAM | (hasInputs ? 0 : DIRTY_VERTEX_BUFFERS);
}

bool Renderer::PrepareDraw(VkPrimitiveTopology topology) {
    if ((m_Dirty & DIRTY_PROGRAM) != 0) {
        Program* program = FindProgram(false);
        m_Dirty &= ~DIRTY_PROGRAM;
        m_Dirty |= DIRTY_PIPELINE;
        if (program != m_DrawProgram) {
            m_DrawProgram = program;
            m_GraphicsSets = ~0u;
            memset(m_BoundGraphicsSets, 0, sizeof(m_BoundGraphicsSets));
        }
    }
    if (m_DrawProgram == nullptr) {
        Skip(1, "its shaders are missing");
        return false;
    }
    // A pass without any target is of no use here: the game always has one.
    if (!BeginPass()) {
        Skip(2, "it has no render target");
        return false;
    }
    if ((m_Dirty & DIRTY_PIPELINE) != 0 || ClassOf(topology) != m_BoundClass) {
        VkPipeline pipeline = FindPipeline(*m_DrawProgram, topology);
        if (pipeline == VK_NULL_HANDLE) {
            Skip(3, "its pipeline could not be built");
            return false;
        }
        if (pipeline != m_BoundPipeline) {
            vkCmdBindPipeline(m_Context->commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            m_BoundPipeline = pipeline;
            if (m_DrawProgram->modules[STAGE_VERTEX]->inputs == 0) {
                // It has no dynamic stride: the buffers are not bound for it, and those from before do not outlast it.
                m_Dirty |= DIRTY_VERTEX_BUFFERS;
            }
        }
        m_BoundClass = ClassOf(topology);
        m_Dirty &= ~DIRTY_PIPELINE;
    }
    ApplyDynamicState(topology);
    if (!BindDescriptors(*m_DrawProgram, false)) {
        Skip(4, "its textures cannot be bound");
        return false;
    }
    m_Current.draws++;
    return true;
}

void Renderer::Draw(const CmdDraw& draw) {
    if (!options.draws) {
        return;
    }
    if (draw.count > 0 && draw.instances > 0 && PrepareDraw(static_cast<VkPrimitiveTopology>(draw.topology))) {
        const bool isShifted = !device.hasDrawOffsets && draw.firstInstance != 0;
        if (isShifted) {
            ShiftVertexBuffers(0, draw.firstInstance);
        }
        vkCmdDraw(m_Context->commands, draw.count, draw.instances, draw.first, isShifted ? 0 : draw.firstInstance);
        if (isShifted) {
            ShiftVertexBuffers(0, 0);
        }
    }
}

/** For a driver without draws that start elsewhere than at 0: the buffers start there instead. (0, 0) puts them back. */
void Renderer::ShiftVertexBuffers(int32_t vertices, int32_t instances) {
    if (m_DrawProgram->modules[STAGE_VERTEX]->inputs == 0) {
        return;
    }
    VkDeviceSize offsets[17], sizes[17];
    for (int i = 0; i < 17; i++) {
        const uint32_t divisor = i < 16 ? m_State.layout.divisors[i] : 0;
        const int64_t shift = static_cast<int64_t>(m_VertexStrides[i]) * (divisor != 0 ? instances / static_cast<int32_t>(divisor) : vertices);
        const bool isInside = shift >= 0 && static_cast<VkDeviceSize>(shift) < m_VertexSizes[i];
        offsets[i] = m_VertexOffsets[i] + (isInside ? shift : 0);
        sizes[i] = m_VertexSizes[i] - (isInside ? shift : 0);
    }
    vkCmdBindVertexBuffers2(m_Context->commands, 0, 17, m_VertexBuffers, offsets, sizes, device.hasDynamicStride ? m_VertexStrides : nullptr);
}

void Renderer::DrawIndexed(const CmdDrawIndexed& draw) {
    if (!options.draws) {
        return;
    }
    if (draw.count <= 0 || draw.instances <= 0 || !PrepareDraw(static_cast<VkPrimitiveTopology>(draw.topology))) {
        return;
    }
    const BufferPlace place = memory.Resolve(draw.address);
    if (place.buffer == VK_NULL_HANDLE) {
        Skip(5, "its indices are outside the memory pools");
        return;
    }
    const VkIndexType indexType = draw.indexBytes == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
    if (m_BoundIndexBuffer != place.buffer || m_BoundIndexOffset != place.offset || m_BoundIndexType != indexType) {
        m_BoundIndexBuffer = place.buffer;
        m_BoundIndexOffset = place.offset;
        m_BoundIndexType = indexType;
        vkCmdBindIndexBuffer(m_Context->commands, place.buffer, place.offset, indexType);
    }
    if (!device.hasDrawOffsets && (draw.baseVertex != 0 || draw.firstInstance != 0)) {
        ShiftVertexBuffers(draw.baseVertex, draw.firstInstance);
        vkCmdDrawIndexed(m_Context->commands, draw.count, draw.instances, 0, 0, 0);
        ShiftVertexBuffers(0, 0);
        return;
    }
    vkCmdDrawIndexed(m_Context->commands, draw.count, draw.instances, 0, draw.baseVertex, draw.firstInstance);
}

void Renderer::Dispatch(const CmdDispatch& dispatch) {
    if (!options.draws) {
        return;
    }
    if (m_ComputeDirty) {
        m_ComputeDirty = false;
        m_ComputeProgram = FindProgram(true);
        m_ComputeSets = ~0u;
        memset(m_BoundComputeSets, 0, sizeof(m_BoundComputeSets));
        if (m_ComputeProgram != nullptr && m_ComputeProgram->compute == VK_NULL_HANDLE) {
            VkComputePipelineCreateInfo info = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            info.stage.module = m_ComputeProgram->modules[STAGE_COMPUTE]->module;
            info.stage.pName = "main";
            info.layout = m_ComputeProgram->layout;
            vkCreateComputePipelines(device.device, m_PipelineCache, 1, &info, nullptr, &m_ComputeProgram->compute);
            m_Current.pipelinesBuilt++;
            m_PipelinesBuiltSinceSave++;
        }
    }
    if (m_ComputeProgram == nullptr || m_ComputeProgram->compute == VK_NULL_HANDLE) {
        Skip(6, "a compute shader is missing");
        return;
    }
    FlushPendingClears();
    Synchronize();
    vkCmdBindPipeline(m_Context->commands, VK_PIPELINE_BIND_POINT_COMPUTE, m_ComputeProgram->compute);
    if (!BindDescriptors(*m_ComputeProgram, true)) {
        Skip(7, "a compute shader's textures cannot be bound");
        return;
    }
    vkCmdDispatch(m_Context->commands, dispatch.x, dispatch.y, dispatch.z);
    m_NeedsBarrier = true;
    m_Current.dispatches++;
}

// --- The commands ---

void Renderer::Execute(const CommandStream& stream, int depth) {
    if (depth > 8) {
        LogOnce(0x9700000001, "Command buffers call each other too deeply");
        return;
    }
    State& s = m_State;
    const uint64_t* const end = stream.End();
    for (const uint64_t* at = stream.Begin(); at < end;) {
        const CommandStream::Header header = *reinterpret_cast<const CommandStream::Header*>(at);
        const uint64_t* record = at + 1;
        at = record + header.words;
        switch (header.op) {
        case Op::SetDescriptorPool: {
            DescriptorPool* pool = Read<CmdDescriptorPool>(record).pool;
            (pool->isSamplers ? s.samplers : s.textures) = Ref<DescriptorPool>(pool);
            m_GraphicsVersions = m_ComputeVersions = ~0u;
            break;
        }
        case Op::SetRenderTargets: {
            CmdRenderTargets c = Read<CmdRenderTargets>(record);
            if (m_Recording != nullptr) {
                for (uint32_t i = 0; i < c.count; i++) {
                    c.colors[i] = Seen(c.colors[i]);
                }
                c.depth = Seen(c.depth);
            }
            bool same = c.count == s.targetCount && c.depth == s.depth.get() && (c.depth == nullptr || c.depthView == s.depthView);
            for (uint32_t i = 0; i < c.count && same; i++) {
                same = c.colors[i] == s.colors[i].get() && c.colorViews[i] == s.colorViews[i];
            }
            if (same) {
                break;
            }
            FlushPendingClears();
            EndPass();
            for (uint32_t i = 0; i < 8; i++) {
                s.colors[i] = Ref<Texture>(i < c.count ? c.colors[i] : nullptr);
                s.colorViews[i] = c.colorViews[i];
            }
            s.targetCount = c.count;
            s.depth = Ref<Texture>(c.depth);
            s.depthView = c.depthView;
            m_Dirty |= DIRTY_PIPELINE | DIRTY_VIEWPORT;
            break;
        }
        case Op::ClearTarget: ClearTarget(Read<CmdClearTarget>(record)); break;
        case Op::ClearDepthStencil: ClearDepthStencil(Read<CmdClearDepthStencil>(record)); break;
        case Op::ClearTexture: ClearTexture(Read<CmdClearTexture>(record)); break;
        case Op::BindBlend: {
            const uint64_t bits = Read<CmdBlend>(record).bits;
            const uint32_t slot = static_cast<uint32_t>(bits & 7);
            if (s.blend[slot] != bits) {
                s.blend[slot] = bits;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::BindColorState: {
            const uint32_t val = Read<CmdWord>(record).value;
            if (s.colorState != val) {
                s.colorState = val;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::BindChannelMask: {
            const uint32_t val = Read<CmdWord>(record).value;
            if (s.channelMask != val) {
                s.channelMask = val;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::BindDepthStencil: {
            const uint64_t val = Read<CmdDepthStencil>(record).bits;
            if (s.depthStencil != val) {
                s.depthStencil = val;
                m_Dirty |= DIRTY_DEPTH_STENCIL;
            }
            break;
        }
        case Op::BindPolygon: {
            const uint32_t val = Read<CmdWord>(record).value;
            if (s.polygon != val) {
                s.polygon = val;
                m_Dirty |= DIRTY_RASTER | DIRTY_PIPELINE;
            }
            break;
        }
        case Op::SetBlendColor: {
            const auto& c = Read<CmdFloats>(record).value;
            if (memcmp(s.blendColor, c, sizeof(s.blendColor)) != 0) {
                memcpy(s.blendColor, c, sizeof(s.blendColor));
                m_Dirty |= DIRTY_BLEND_COLOR;
            }
            break;
        }
        case Op::SetStencil: {
            const auto& c = Read<CmdStencil>(record);
            bool changed = false;
            for (int side = 0; side < 2; side++) {
                if ((c.faces >> side & 1) != 0 && s.stencil[c.what][side] != c.value) {
                    s.stencil[c.what][side] = c.value;
                    changed = true;
                }
            }
            if (changed) {
                m_Dirty |= DIRTY_STENCIL_VALUES;
            }
            break;
        }
        case Op::SetViewport: {
            const auto& vp = Read<CmdViewport>(record);
            if (memcmp(&s.viewport, &vp, sizeof(vp)) != 0) {
                s.viewport = vp;
                m_Dirty |= DIRTY_VIEWPORT;
            }
            break;
        }
        case Op::SetScissor: {
            const auto& sc = Read<CmdScissor>(record);
            if (memcmp(&s.scissor, &sc, sizeof(sc)) != 0) {
                s.scissor = sc;
                m_Dirty |= DIRTY_VIEWPORT;
            }
            break;
        }
        case Op::SetLineWidth: {
            const float w = Read<CmdFloats>(record).value[0];
            if (s.lineWidth != w) {
                s.lineWidth = w;
                m_Dirty |= DIRTY_RASTER;
            }
            break;
        }
        case Op::SetDepthClamp: {
            const bool v = Read<CmdWord>(record).value != 0;
            if (s.depthClamp != v) {
                s.depthClamp = v;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::SetDepthBias: {
            const auto& c = Read<CmdFloats>(record).value;
            if (memcmp(s.depthBias, c, sizeof(s.depthBias)) != 0) {
                memcpy(s.depthBias, c, sizeof(s.depthBias));
                m_Dirty |= DIRTY_RASTER;
            }
            break;
        }
        case Op::SetConservativeRaster: {
            const bool v = Read<CmdWord>(record).value != 0;
            if (s.conservative != v) {
                s.conservative = v;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::SetConservativeDilate: {
            const float d = Read<CmdFloats>(record).value[0];
            if (s.dilate != d) {
                s.dilate = d;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::SetPatchSize: {
            const uint32_t v = Read<CmdWord>(record).value;
            if (s.patchSize != v) {
                s.patchSize = v;
                m_Dirty |= DIRTY_PIPELINE;
            }
            break;
        }
        case Op::SetTessellationLevels:
            // For the console's own hull stage; see FindProgram.
            break;
        case Op::BindProgram: {
            const auto& c = Read<CmdProgram>(record);
            for (int i = 0; i < STAGE_COUNT; i++) {
                if ((c.stages >> i & 1) == 0 || s.programs[i].get() == c.program) {
                    continue;
                }
                s.programs[i] = Ref<ShaderProgram>(c.program);
                if (i == STAGE_COMPUTE) {
                    m_ComputeDirty = true;
                } else {
                    m_Dirty |= DIRTY_PROGRAM;
                }
            }
            break;
        }
        case Op::BindVertexLayout: {
            const auto& layout = Read<CmdVertexLayout>(record);
            if (memcmp(&s.layout, &layout, sizeof(layout)) != 0) {
                s.layout = layout;
                m_Dirty |= DIRTY_PIPELINE | DIRTY_VERTEX_BUFFERS;
            }
            break;
        }
        case Op::BindVertexBuffer: {
            const auto& c = Read<CmdBuffer>(record);
            const uint32_t slot = c.slot & 15;
            if (s.vertexBuffers[slot].address != c.address || s.vertexBuffers[slot].size != c.size) {
                s.vertexBuffers[slot] = {c.address, c.size};
                m_DirtyVertexSlots |= 1u << slot;
                m_Dirty |= DIRTY_VERTEX_BUFFERS;
            }
            break;
        }
        case Op::BindUniformBuffer:
        case Op::BindStorageBuffer: {
            const auto& c = Read<CmdBuffer>(record);
            const bool isStorage = header.op == Op::BindStorageBuffer;
            BoundBuffer& bound = (isStorage ? s.storage : s.uniforms)[c.stage][c.slot & 15];
            bound.serial = m_NextSerial.load(std::memory_order_relaxed);
            if (bound.address != c.address || bound.size != c.size) {
                bound.address = c.address;
                bound.size = c.size;
                (c.stage == STAGE_COMPUTE ? m_ComputeSets : m_GraphicsSets) |= isStorage ? 2 : 3;  // some read uniforms as storage
            }
            break;
        }
        case Op::BindTexture:
        case Op::BindImage: {
            const auto& c = Read<CmdTexture>(record);
            const bool isImage = header.op == Op::BindImage;
            uint64_t& handle = isImage ? s.imageHandles[c.stage][c.slot & 7] : s.textureHandles[c.stage][c.slot & 31];
            if (handle != c.handle) {
                handle = c.handle;
                (c.stage == STAGE_COMPUTE ? m_ComputeSets : m_GraphicsSets) |= isImage ? 12 : 4;  // or images as textures
            }
            break;
        }
        case Op::Draw: Draw(Read<CmdDraw>(record)); break;
        case Op::DrawIndexed: DrawIndexed(Read<CmdDrawIndexed>(record)); break;
        case Op::Dispatch: Dispatch(Read<CmdDispatch>(record)); break;
        case Op::CopyTexture: CopyTexture(Read<CmdCopyTexture>(record)); break;
        case Op::CopyBufferToTexture: CopyBuffer(Read<CmdCopyBuffer>(record), true); break;
        case Op::CopyTextureToBuffer: CopyBuffer(Read<CmdCopyBuffer>(record), false); break;
        case Op::Barrier:
            // Vulkan has no such barrier inside a pass: the pass ends, and the next draw starts one that goes on.
            EndPass();
            break;
        case Op::Call: Execute(*Read<CmdCall>(record).stream, depth + 1); break;
        case Op::BeginQuery:
            if (m_Recording != nullptr) {
                break;
            }
            m_HasQuery = true;
            m_Query = {};
            if (m_InPass) {
                BeginQuerySegment();
            }
            break;
        case Op::EndQuery:
            if (m_Recording != nullptr) {
                break;
            }
            EndQuerySegment();
            m_HasQuery = false;
            m_Query.address = Read<CmdQuery>(record).address;
            m_Context->results.push_back(m_Query);
            break;
        case Op::Marker:
            if (options.validation && vkCmdInsertDebugUtilsLabelEXT != nullptr) {
                VkDebugUtilsLabelEXT label = {VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
                label.pLabelName = Read<CmdMarker>(record).text;
                vkCmdInsertDebugUtilsLabelEXT(m_Context->commands, &label);
            }
            break;
        case Op::Look:
            m_Looker->Draw(Read<CmdLook>(record));
            break;
        }
    }
}

}  // namespace vk
}  // namespace pce
