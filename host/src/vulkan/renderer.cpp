#include "renderer.h"
#include "blocks.h"
#include "../window.h"
#include "pce/window.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <thread>

#include "astc.h"
#include "clear_spirv.h"
#include "finish.h"
#include "look.h"
#include "present.h"
#include "replay.h"
#include "theatre.h"
#include "state_bits.h"

namespace pce {
namespace vk {

static const VkDeviceSize STAGING_SIZE = 32ull << 20;

Renderer& Renderer::Get() {
    // Never destroyed: the game's objects may outlive any order of destruction at the end of the program.
    static Renderer* s_Renderer = new Renderer;
    return *s_Renderer;
}

Renderer::State::State() {
    for (uint64_t& b : blend) {
        b = BlendBits::Defaults();
    }
    depthStencil = DepthStencilBits::Defaults();
    polygon = PolygonBits::Defaults();
    memset(textureHandles, 0xff, sizeof(textureHandles));
    memset(imageHandles, 0xff, sizeof(imageHandles));
}

static uint64_t HashBytes(const void* data, size_t size, uint64_t h = 0x9e3779b97f4a7c15ull) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    while (size >= 8) {
        uint64_t word;
        memcpy(&word, bytes, 8);
        h = (h ^ word) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
        bytes += 8;
        size -= 8;
    }
    if (size != 0) {
        uint64_t word = 0;
        memcpy(&word, bytes, size);
        h = (h ^ word ^ size) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
    }
    return h;
}
size_t Renderer::BytesHash::operator()(const PipelineKey& key) const { return HashBytes(&key, sizeof(key)); }
size_t Renderer::BytesHash::operator()(const std::array<const ShaderModule*, STAGE_COUNT>& key) const {
    return HashBytes(&key, sizeof(key));
}
size_t Renderer::BytesHash::operator()(const SamplerDescription& key) const { return HashBytes(&key, sizeof(key)); }

bool Renderer::Initialize() {
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (m_IsReady) {
        return true;
    }
    if (!device.Create(options.validation)) {
        if (options.onNoCard != nullptr) {
            options.onNoCard(device.problem);
        }
        return false;
    }
    VkSemaphoreTypeCreateInfo type = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
    Check(vkCreateSemaphore(device.device, &semaphore, nullptr, &m_Timeline), "vkCreateSemaphore");
    m_NextSerial = 1;
    m_DoneSerial = 0;

    std::vector<uint8_t> cache;
    if (!options.pipelineCacheFile.empty()) {
        if (FILE* file = fopen(options.pipelineCacheFile.c_str(), "rb")) {
            fseek(file, 0, SEEK_END);
            cache.resize(static_cast<size_t>(std::max(ftell(file), 0l)));
            fseek(file, 0, SEEK_SET);
            cache.resize(fread(cache.data(), 1, cache.size(), file));
            fclose(file);
        }
    }
    VkPipelineCacheCreateInfo cacheInfo = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    cacheInfo.initialDataSize = cache.size();
    cacheInfo.pInitialData = cache.data();
    Check(vkCreatePipelineCache(device.device, &cacheInfo, nullptr, &m_PipelineCache), "vkCreatePipelineCache");
    m_PipelinesBuiltSinceSave = 0;
    m_LastCacheSave = std::chrono::steady_clock::now();

    m_ZeroBuffer = device.CreateBuffer(0x10000,
                                       VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                       true);
    memset(m_ZeroBuffer.allocation.mapped, 0, m_ZeroBuffer.size);
    CreateDummyImages();

    auto words = [](const uint32_t* first, size_t bytes) { return std::vector<uint32_t>(first, first + bytes / 4); };
    m_ClearModules[0] = shaders.Make(STAGE_VERTEX, words(CLEAR_VERTEX, sizeof(CLEAR_VERTEX)));
    m_ClearModules[1] = shaders.Make(STAGE_PIXEL, words(CLEAR_FLOAT, sizeof(CLEAR_FLOAT)));
    m_ClearModules[2] = shaders.Make(STAGE_PIXEL, words(CLEAR_INT, sizeof(CLEAR_INT)));
    m_ClearModules[3] = shaders.Make(STAGE_PIXEL, words(CLEAR_UINT, sizeof(CLEAR_UINT)));
    m_State = State();
    m_Dirty = DIRTY_ALL;
    m_IsReady = true;
    host::SetBackgroundDrainCallback([] {
        Renderer& r = Renderer::Get();
        if (!r.m_IsReady || r.device.device == VK_NULL_HANDLE) {
            return;
        }
        std::lock_guard<std::mutex> submitLock(r.submitMutex);
        vkDeviceWaitIdle(r.device.device);
        if (r.m_Mutex.try_lock()) {
            if (r.m_PipelinesBuiltSinceSave > 0) {
                r.SavePipelineCache();
            }
            r.m_Mutex.unlock();
        }
    });
    m_DefaultSampler = GetSampler(SamplerDescription());
    m_Presenter.reset(new Presenter);
    m_Finisher.reset(new Finisher);
    m_Looker.reset(new Looker);
    m_Replayer.reset(new Replayer);
    return true;
}

void Renderer::LeaveWindow() {
    if (m_IsReady) {
        WaitIdle();
        std::lock_guard<std::mutex> lock(m_Mutex);
        window = nullptr;
        m_Presenter->Destroy();
    } else {
        window = nullptr;
    }
}

void Renderer::Shutdown() {
    if (!m_IsReady) {
        return;
    }
    m_Replayer->Stop();
    WaitIdle();
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Jobs.Stop();
        m_Replayer->Destroy();
        m_Replayer.reset();
        m_TestWindow = Ref<Texture>();
        m_Presenter->Destroy();
        DestroyTheatreFrame();
        m_Presenter.reset();
        m_Finisher->Destroy();
        m_Finisher.reset();
        m_Looker->Destroy();
        m_Looker.reset();
        m_Presented = Ref<Texture>();
        m_State = State();
        m_Uploads.clear();
        m_DrawProgram = m_ComputeProgram = nullptr;
    }
    Texture::ReleaseAllImages();
    memory.DestroyAll();
    std::lock_guard<std::mutex> lock(m_Mutex);
    // Nothing is running: everything that was put off can go, and what that puts off in turn.
    while (!m_Deferred.empty()) {
        std::vector<std::pair<uint64_t, std::function<void()>>> actions;
        actions.swap(m_Deferred);
        for (auto& action : actions) {
            action.second();
        }
    }
    SavePipelineCache();
    vkDestroyPipelineCache(device.device, m_PipelineCache, nullptr);
    for (auto& pipeline : m_Pipelines) {
        vkDestroyPipeline(device.device, pipeline.second, nullptr);
    }
    m_Pipelines.clear();
    for (auto& program : m_Programs) {
        for (int i = 0; i < 4; i++) {
            vkDestroyDescriptorSetLayout(device.device, program.second->sets[i].layout, nullptr);
        }
        vkDestroyPipeline(device.device, program.second->compute, nullptr);
        vkDestroyPipelineLayout(device.device, program.second->layout, nullptr);
    }
    m_Programs.clear();
    for (std::unique_ptr<ShaderModule>& module : m_ClearModules) {
        vkDestroyShaderModule(device.device, module->module, nullptr);
        module.reset();
    }
    shaders.Destroy();
    for (auto& sampler : m_Samplers) {
        vkDestroySampler(device.device, sampler.second, nullptr);
    }
    m_Samplers.clear();
    for (std::unique_ptr<Context>& context : m_Contexts) {
        for (Buffer& buffer : context->staging) {
            device.DestroyBuffer(buffer);
        }
        for (VkDescriptorPool pool : context->descriptorPools) {
            vkDestroyDescriptorPool(device.device, pool, nullptr);
        }
        vkDestroyDescriptorPool(device.device, context->tables.pool, nullptr);
        vkDestroyQueryPool(device.device, context->queries, nullptr);
        vkDestroyCommandPool(device.device, context->commandPool, nullptr);
    }
    m_Contexts.clear();
    for (VkDescriptorSetLayout& layout : m_TableLayouts) {
        vkDestroyDescriptorSetLayout(device.device, layout, nullptr);
        layout = VK_NULL_HANDLE;
    }
    for (std::vector<Buffer>* list : {&m_FreeStaging, &m_PendingStaging}) {
        for (Buffer& buffer : *list) {
            device.DestroyBuffer(buffer);
        }
        list->clear();
    }
    m_StagingUsed = 0;
    DestroyDummyImages();
    device.DestroyBuffer(m_ZeroBuffer);
    vkDestroySemaphore(device.device, m_Timeline, nullptr);
    m_CustomBorders = 0;
    device.Destroy();
    m_IsReady = false;
}

// --- Submissions ---

void Renderer::Defer(std::function<void()> action) {
    std::lock_guard<std::mutex> lock(m_DeferMutex);
    m_Deferred.emplace_back(m_NextSerial.load(), std::move(action));
}

/** Takes back what finished submissions used. */
void Renderer::Collect() {
    uint64_t done = 0;
    vkGetSemaphoreCounterValue(device.device, m_Timeline, &done);
    m_DoneSerial = done;
    for (std::unique_ptr<Context>& context : m_Contexts) {
        if (context.get() == m_Context || context->serial == 0 || context->serial > done) {
            continue;
        }
        for (const QueryResult& result : context->results) {
            uint64_t sum = 0;
            for (uint32_t i = 0; i < result.count; i++) {
                uint64_t value = 0;
                vkGetQueryPoolResults(device.device, context->queries, result.first + i, 1, sizeof(value), &value,
                                      sizeof(value), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
                sum += value;
            }
            // A count and a time, as the console writes them. The memory may be gone by now.
            if (memory.Contains(result.address, 16)) {
                uint64_t* to = reinterpret_cast<uint64_t*>(result.address);
                to[0] = sum;
                to[1] = 0;
            }
        }
        context->results.clear();
        for (Buffer& buffer : context->staging) {
            if (buffer.size == STAGING_SIZE && m_FreeStaging.size() < 8) {
                m_FreeStaging.push_back(buffer);
            } else {
                device.DestroyBuffer(buffer);
            }
        }
        context->staging.clear();
        context->serial = 0;
    }
    std::vector<std::function<void()>> actions;
    // A recording that is still to run names what was there when it was made.
    const uint64_t held = m_Replayer ? m_Replayer->GetHeldSerial() : ~0ull;
    {
        std::lock_guard<std::mutex> lock(m_DeferMutex);
        size_t kept = 0;
        for (size_t i = 0; i < m_Deferred.size(); i++) {
            if (m_Deferred[i].first <= done && m_Deferred[i].first < held) {
                actions.push_back(std::move(m_Deferred[i].second));
            } else {
                if (kept != i) {
                    m_Deferred[kept] = std::move(m_Deferred[i]);
                }
                kept++;
            }
        }
        m_Deferred.resize(kept);
    }
    for (std::function<void()>& action : actions) {
        action();
    }
}

Renderer::Context& Renderer::Begin(bool isKept) {
    Collect();
    Context* context = nullptr;
    for (std::unique_ptr<Context>& c : m_Contexts) {
        if (c->serial == 0) {
            context = c.get();
            break;
        }
    }
    if (context == nullptr) {
        m_Contexts.emplace_back(new Context);
        context = m_Contexts.back().get();
        VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.queueFamilyIndex = device.queueFamily;
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        Check(vkCreateCommandPool(device.device, &pool, nullptr, &context->commandPool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo allocate = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = context->commandPool;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 2;
        VkCommandBuffer buffers[2];
        Check(vkAllocateCommandBuffers(device.device, &allocate, buffers), "vkAllocateCommandBuffers");
        context->uploadCommands = buffers[0];
        context->commands = buffers[1];
        VkQueryPoolCreateInfo queries = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        queries.queryType = VK_QUERY_TYPE_OCCLUSION;
        queries.queryCount = QUERY_LIMIT;
        Check(vkCreateQueryPool(device.device, &queries, nullptr, &context->queries), "vkCreateQueryPool");
        vkResetQueryPool(device.device, context->queries, 0, QUERY_LIMIT);
    }
    vkResetCommandPool(device.device, context->commandPool, 0);
    for (size_t i = 0; i < std::min(context->usedPools + 1, context->descriptorPools.size()); i++) {
        vkResetDescriptorPool(device.device, context->descriptorPools[i], 0);
    }
    context->usedPools = 0;
    context->tables.small = VK_NULL_HANDLE;
    context->sets.clear();
    if (context->usedQueries != 0) {
        vkResetQueryPool(device.device, context->queries, 0, context->usedQueries);
        context->usedQueries = 0;
    }
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = isKept ? VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT : VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(context->commands, &begin), "vkBeginCommandBuffer");
    m_Context = context;
    m_Dirty = DIRTY_ALL;
    m_GraphicsSets = m_ComputeSets = ~0u;
    m_BoundPipeline = VK_NULL_HANDLE;
    m_BoundClass = ~0u;
    m_BoundTopology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    memset(m_BoundGraphicsSets, 0, sizeof(m_BoundGraphicsSets));
    memset(m_BoundComputeSets, 0, sizeof(m_BoundComputeSets));
    m_BoundIndexBuffer = VK_NULL_HANDLE;
    m_BoundIndexOffset = 0;
    m_BoundIndexType = VK_INDEX_TYPE_UINT16;
    m_DirtyVertexSlots = 0xffffu;
    m_PendingClearColors = 0;
    m_PendingClearDepth = false;
    m_PendingClearStencil = false;
    m_NeedsBarrier = false;  // the end of the submission before has one
    return *context;
}

uint64_t Renderer::End(VkSemaphore wait, VkSemaphore signal, const VkCommandBuffer* more, uint32_t moreCount) {
    Context& context = *m_Context;
    FlushPendingClears();
    EndPass();
    MemoryBarrier(context.commands, true);
    Check(vkEndCommandBuffer(context.commands), "vkEndCommandBuffer");
    VkCommandBufferSubmitInfo buffers[4] = {{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO},
                                            {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO},
                                            {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO},
                                            {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}};
    uint32_t count = 0;
    if (!m_Uploads.empty()) {
        VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(context.uploadCommands, &begin), "vkBeginCommandBuffer");
        RecordUploads(context.uploadCommands);
        Check(vkEndCommandBuffer(context.uploadCommands), "vkEndCommandBuffer");
        buffers[count++].commandBuffer = context.uploadCommands;
    }
    buffers[count++].commandBuffer = context.commands;
    for (uint32_t i = 0; i < std::min(moreCount, 2u); i++) {
        buffers[count++].commandBuffer = more[i];
    }
    context.staging.swap(m_PendingStaging);
    m_StagingUsed = 0;

    const uint64_t serial = m_NextSerial.load();
    VkSemaphoreSubmitInfo waits = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    waits.semaphore = wait;
    waits.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSemaphoreSubmitInfo signals[2] = {{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}, {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}};
    signals[0].semaphore = m_Timeline;
    signals[0].value = serial;
    signals[0].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    signals[1].semaphore = signal;
    signals[1].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = wait != VK_NULL_HANDLE ? 1 : 0;
    submit.pWaitSemaphoreInfos = &waits;
    submit.commandBufferInfoCount = count;
    submit.pCommandBufferInfos = buffers;
    submit.signalSemaphoreInfoCount = signal != VK_NULL_HANDLE ? 2 : 1;
    submit.pSignalSemaphoreInfos = signals;
    for (;;) {
        while (host::IsAppBackgrounded() && !gfx::IsWindowClosing()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        std::lock_guard<std::mutex> submitLock(submitMutex);
        if (host::IsAppBackgrounded() && !gfx::IsWindowClosing()) {
            continue;
        }
        const DriverCall call;
        Check(vkQueueSubmit2(device.queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit2");
        break;
    }
    context.serial = serial;
    m_Context = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_DeferMutex);
        m_NextSerial = serial + 1;
    }
    return serial;
}

uint64_t Renderer::Submit(const CommandStream& stream) {
    std::lock_guard<std::mutex> lock(m_Mutex);
    auto start = std::chrono::steady_clock::now();
    const bool hasBetween = m_Replayer->IsOn() && m_Replayer->Record(stream);
    const auto ownStart = std::chrono::steady_clock::now();
    Begin();
    if (hasBetween) {
        m_Replayer->CopyBefore(m_Context->commands);
    }
    Execute(stream, 0);
    uint64_t serial = End();
    if (hasBetween) {
        m_Replayer->Submitted(serial, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ownStart).count());
    }
    m_Current.recordMilliseconds +=
        std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    return serial;
}

bool Renderer::Wait(uint64_t serial, uint64_t nanoseconds) {
    if (serial == 0) {
        return true;
    }
    VkSemaphoreWaitInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
    info.semaphoreCount = 1;
    info.pSemaphores = &m_Timeline;
    info.pValues = &serial;
    VkResult result;
    {
        const DriverCall call;
        const WaitTime time(this);
        result = vkWaitSemaphores(device.device, &info, nanoseconds);
    }
    if (result < 0 && (host::IsAppBackgrounded() || gfx::IsWindowClosing())) {
        return false;
    }
    Check(result, "Waiting for the GPU");
    if (result == VK_TIMEOUT) {
        return false;
    }
    // Query results are in the game's memory once it has waited.
    std::lock_guard<std::mutex> lock(m_Mutex);
    Collect();
    return true;
}

void Renderer::WaitIdle() { Wait(m_NextSerial.load() - 1, ~0ull); }

void Renderer::MemoryBarrier(VkCommandBuffer commands, bool toHost) {
    VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    if (toHost) {
        barrier.dstStageMask |= VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask |= VK_ACCESS_2_HOST_READ_BIT;
    }
    VkDependencyInfo info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.memoryBarrierCount = 1;
    info.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &info);
}

// --- Contents of textures ---

Renderer::Staging Renderer::AllocateStaging(VkDeviceSize size, VkDeviceSize alignment) {
    VkDeviceSize offset = (m_StagingUsed + alignment - 1) / alignment * alignment;
    if (m_PendingStaging.empty() || offset + size > m_PendingStaging.back().size) {
        if (size <= STAGING_SIZE && !m_FreeStaging.empty()) {
            m_PendingStaging.push_back(m_FreeStaging.back());
            m_FreeStaging.pop_back();
        } else {
            m_PendingStaging.push_back(device.CreateBuffer(
                std::max(size, STAGING_SIZE), VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true));
        }
        offset = 0;
    }
    m_StagingUsed = offset + size;
    const Buffer& buffer = m_PendingStaging.back();
    return {buffer.buffer, offset, buffer.allocation.mapped + offset};
}

void Renderer::WritePipelineCacheBytes(std::vector<uint8_t> data) const {
    if (options.pipelineCacheFile.empty() || data.empty()) {
        return;
    }
    const std::string tmpPath = options.pipelineCacheFile + ".tmp";
    FILE* file = fopen(tmpPath.c_str(), "wb");
    if (file == nullptr) {
        return;
    }
    const bool ok = fwrite(data.data(), 1, data.size(), file) == data.size();
    fclose(file);
    if (!ok) {
        std::error_code ec;
        std::filesystem::remove(std::filesystem::u8path(tmpPath), ec);
        return;
    }
    std::error_code ec;
    std::filesystem::rename(std::filesystem::u8path(tmpPath), std::filesystem::u8path(options.pipelineCacheFile), ec);
}

void Renderer::SavePipelineCache() {
    if (options.pipelineCacheFile.empty() || m_PipelineCache == VK_NULL_HANDLE || device.device == VK_NULL_HANDLE) {
        return;
    }
    size_t size = 0;
    if (vkGetPipelineCacheData(device.device, m_PipelineCache, &size, nullptr) != VK_SUCCESS || size == 0) {
        return;
    }
    std::vector<uint8_t> data(size);
    if (vkGetPipelineCacheData(device.device, m_PipelineCache, &size, data.data()) != VK_SUCCESS || size == 0) {
        return;
    }
    data.resize(size);
    m_PipelinesBuiltSinceSave = 0;
    m_LastCacheSave = std::chrono::steady_clock::now();
    WritePipelineCacheBytes(std::move(data));
}

void Renderer::FillNewTexture(Texture* texture) {
    m_Uploads.emplace_back();
    Upload& upload = m_Uploads.back();
    upload.texture = Ref<Texture>(texture);
    upload.kind = Upload::CLEAR;
    const FormatInfo& format = *texture->format;
    if (!texture->hasContents || format.IsDepth() || texture->description.samples > 1) {
        return;
    }
    upload.kind = Upload::FILL;
    m_Current.texturesUploaded++;
    const TextureDescription& d = texture->description;
    const TileLayout layout = LayoutOf(d);
    const bool decodeAstc = format.IsUnpacked(device.hasAstc);
    // What the image takes: the blocks as they are (including hardware ASTC), or RGBA8 when decoding ASTC on CPU.
    std::vector<VkDeviceSize> offsets;
    VkDeviceSize size = 0;
    for (uint32_t layer = 0; layer < d.layers; layer++) {
        for (uint32_t i = 0; i < d.levels; i++) {
            const TileLevel& level = layout.levels[i];
            offsets.push_back(size);
            VkDeviceSize bytes = decodeAstc ? VkDeviceSize(4) * texture->Width(i) * texture->Height(i) * level.slices
                                            : VkDeviceSize(level.columns) * level.rows * level.slices * format.blockBytes;
            size = (size + bytes + 15) & ~VkDeviceSize(15);
        }
    }
    // Offsets in a copy are multiples of the block's size; no format's is larger than 16 bytes but 12 is one.
    upload.staging = AllocateStaging(size, format.blockBytes == 12 ? 48 : 16);
    for (uint32_t layer = 0; layer < d.layers; layer++) {
        for (uint32_t i = 0; i < d.levels; i++) {
            const TileLevel level = layout.levels[i];
            const VkDeviceSize offset = offsets[layer * d.levels + i];
            VkBufferImageCopy copy = {};
            copy.bufferOffset = upload.staging.offset + offset;
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, layer, 1};
            copy.imageExtent = {texture->Width(i), texture->Height(i), texture->Depth(i)};
            upload.copies.push_back(copy);
            const uint8_t* from = texture->memory + layer * layout.layerStride + level.offset;
            uint8_t* to = upload.staging.mapped + offset;
            const int blockBytes = format.blockBytes;
            if (!decodeAstc) {
                m_Jobs.Add([=] { Detile(level, blockBytes, from, to); });
                continue;
            }
            // Software ASTC fallback: put in order first, then decoded in strips.
            auto blocks = std::make_shared<std::vector<uint8_t>>(size_t(level.columns) * level.rows * level.slices * blockBytes);
            Detile(level, blockBytes, from, blocks->data());
            const int width = texture->Width(i), height = texture->Height(i);
            const int blockWidth = format.blockWidth, blockHeight = format.blockHeight;
            const bool srgb = format.format == format.srgb, isSigned = format.format == VK_FORMAT_R8G8B8A8_SNORM;
            const int kind = format.bc;
            const int strip = std::max(4096 / static_cast<int>(level.columns), 1);
            for (uint32_t z = 0; z < level.slices; z++) {
                const uint8_t* sliceBlocks = blocks->data() + size_t(z) * level.columns * level.rows * blockBytes;
                uint8_t* sliceTo = to + size_t(z) * width * height * 4;
                for (int row = 0; row < static_cast<int>(level.rows); row += strip) {
                    const int last = std::min(row + strip, static_cast<int>(level.rows));
                    m_Jobs.Add([=] {
                        (void)blocks;  // kept until the last strip
                        if (kind != 0) {
                            DecodeBcRows(sliceBlocks, blockBytes, width, height, kind, isSigned, sliceTo, row, last);
                            return;
                        }
                        DecodeAstcRows(sliceBlocks, width, height, blockWidth, blockHeight, srgb, sliceTo, row, last);
                    });
                }
            }
        }
    }
}

void Renderer::UploadBuffer(VkBuffer buffer, VkDeviceSize offset, const void* data, VkDeviceSize size) {
    Staging staging = AllocateStaging(size);
    memcpy(staging.mapped, data, size);
    m_Uploads.emplace_back();
    Upload& upload = m_Uploads.back();
    upload.kind = Upload::BUFFER;
    upload.staging = staging;
    upload.buffer = buffer;
    upload.offset = offset;
    upload.size = size;
}

void Renderer::RecordUploads(VkCommandBuffer commands) {
    m_Jobs.Finish();
    // New images go from "undefined" to the one layout that is used for everything.
    std::vector<VkImageMemoryBarrier2> images;
    for (const Upload& upload : m_Uploads) {
        if (upload.kind != Upload::FILL && upload.kind != Upload::CLEAR) {
            continue;
        }
        VkImageMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = upload.texture->image;
        barrier.subresourceRange = {upload.texture->format->aspects, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
        images.push_back(barrier);
    }
    VkDependencyInfo info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.imageMemoryBarrierCount = static_cast<uint32_t>(images.size());
    info.pImageMemoryBarriers = images.data();
    vkCmdPipelineBarrier2(commands, &info);
    for (const Upload& upload : m_Uploads) {
        switch (upload.kind) {
        case Upload::CLEAR: {
            const VkImageSubresourceRange range = {upload.texture->format->aspects, 0, VK_REMAINING_MIP_LEVELS, 0,
                                                   VK_REMAINING_ARRAY_LAYERS};
            if (upload.texture->format->IsDepth()) {
                VkClearDepthStencilValue value = {1.0f, 0};
                vkCmdClearDepthStencilImage(commands, upload.texture->image, VK_IMAGE_LAYOUT_GENERAL, &value, 1, &range);
            } else if (!upload.texture->format->IsCompressed()) {
                VkClearColorValue value = {};
                vkCmdClearColorImage(commands, upload.texture->image, VK_IMAGE_LAYOUT_GENERAL, &value, 1, &range);
            }
            break;
        }
        case Upload::TEXELS:
            // It may be on top of an earlier one.
            MemoryBarrier(commands);
            [[fallthrough]];
        case Upload::FILL:
            vkCmdCopyBufferToImage(commands, upload.staging.buffer, upload.texture->image, VK_IMAGE_LAYOUT_GENERAL,
                                   static_cast<uint32_t>(upload.copies.size()), upload.copies.data());
            break;
        case Upload::BUFFER: {
            if (!device.IsAlive(upload.buffer, "the game's own data")) {
                break;
            }
            VkBufferCopy copy = {upload.staging.offset, upload.offset, upload.size};
            vkCmdCopyBuffer(commands, upload.staging.buffer, upload.buffer, 1, &copy);
            break;
        }
        }
    }
    MemoryBarrier(commands);
    m_Uploads.clear();
}

/** The part of the image that `region` of `view` is. */
static VkBufferImageCopy CopyOf(const Texture& texture, const ViewDescription& view, const Region& region) {
    VkBufferImageCopy copy = {};
    const bool is3d = texture.description.storageDimension == 3;
    copy.imageSubresource.aspectMask =
        texture.format->IsDepth() ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.mipLevel = view.level;
    copy.imageSubresource.baseArrayLayer = is3d ? 0 : view.layer + region.z;
    copy.imageSubresource.layerCount = is3d ? 1 : std::max(region.depth, 1);
    copy.imageOffset = {region.x, region.y, is3d ? region.z : 0};
    copy.imageExtent = {static_cast<uint32_t>(region.width), static_cast<uint32_t>(region.height),
                        is3d ? static_cast<uint32_t>(std::max(region.depth, 1)) : 1};
    return copy;
}

static VkDeviceSize RegionBytes(const Texture& texture, const Region& region) {
    const FormatInfo& f = *texture.format;
    if (f.IsUnpacked(Renderer::Get().device.hasAstc)) {
        return VkDeviceSize(4) * region.width * region.height * std::max(region.depth, 1);
    }
    return VkDeviceSize((region.width + f.blockWidth - 1) / f.blockWidth) *
           ((region.height + f.blockHeight - 1) / f.blockHeight) * std::max(region.depth, 1) * f.blockBytes;
}

void Renderer::WriteTexels(Texture* texture, const ViewDescription& view, const Region& region, const void* data) {
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (!texture->Prepare()) {
        return;
    }
    if (texture->format->IsUnpacked(device.hasAstc)) {
        LogOnce(0x9000000001, "Writing texels of a texture that is unpacked is not written yet");
        return;
    }
    VkDeviceSize size = RegionBytes(*texture, region);
    Staging staging = AllocateStaging(size, 48);
    memcpy(staging.mapped, data, size);
    m_Uploads.emplace_back();
    Upload& upload = m_Uploads.back();
    upload.kind = Upload::TEXELS;
    upload.texture = Ref<Texture>(texture);
    upload.staging = staging;
    upload.copies.push_back(CopyOf(*texture, view, region));
    upload.copies.back().bufferOffset = staging.offset;
}

void Renderer::ReadTexels(Texture* texture, const ViewDescription& view, const Region& region, void* data) {
    Buffer buffer;
    VkDeviceSize size;
    uint64_t serial;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (!texture->Prepare()) {
            return;
        }
        size = RegionBytes(*texture, region);
        buffer = device.CreateBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        Context& context = Begin();
        VkBufferImageCopy copy = CopyOf(*texture, view, region);
        vkCmdCopyImageToBuffer(context.commands, texture->image, VK_IMAGE_LAYOUT_GENERAL, buffer.buffer, 1, &copy);
        serial = End();
    }
    Wait(serial, ~0ull);
    memcpy(data, buffer.allocation.mapped, size);
    device.DestroyBuffer(buffer);
}

static float HalfToFloat(uint32_t half) {
    const uint32_t exponent = half >> 10 & 0x1f, mantissa = half & 0x3ff;
    float value = exponent == 0 ? mantissa / 16777216.0f
                                : (1.0f + mantissa / 1024.0f) * (exponent >= 15 ? float(1u << (exponent - 15)) : 1.0f / (1u << (15 - exponent)));
    return (half & 0x8000) != 0 ? -value : value;
}
/** The small floats of R11G11B10: no sign, `bits` bits of mantissa. */
static float SmallFloat(uint32_t v, int bits) { return HalfToFloat(v << (10 - bits)); }

bool Renderer::Capture(Texture* texture, int level, int layer, gfx::Picture* out) {
    if (texture == nullptr || texture->format == nullptr) {
        return false;
    }
    const FormatInfo& f = *texture->format;
    if ((f.IsCompressed() && !f.IsUnpacked(device.hasAstc)) || (f.aspects & VK_IMAGE_ASPECT_STENCIL_BIT) != 0) {
        return false;
    }
    ViewDescription view;
    view.level = static_cast<uint8_t>(level);
    Region region = {0, 0, layer, static_cast<int32_t>(texture->Width(level)), static_cast<int32_t>(texture->Height(level)), 1};
    const size_t count = size_t(region.width) * region.height;
    const Device::MemoryMayFail mayFail;  // (a picture less is no harm)
    gfx::Bytes raw(count * f.ImageBytes());
    ReadTexels(texture, view, region, raw.data());
    out->width = region.width;
    out->height = region.height;
    out->pixels.assign(count * 4, 255);
    auto store = [](float v) { return static_cast<uint8_t>(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); };
    for (size_t i = 0; i < count; i++) {
        const uint8_t* from = &raw[i * f.ImageBytes()];
        uint8_t* to = &out->pixels[i * 4];
        uint32_t word = 0;
        memcpy(&word, from, std::min(f.ImageBytes(), 4));
        uint16_t half[4] = {};
        memcpy(half, from, std::min(f.ImageBytes(), 8));
        switch (f.linear) {
        case VK_FORMAT_R8G8B8A8_UNORM: memcpy(to, from, 4); break;
        case VK_FORMAT_B8G8R8A8_UNORM: to[0] = from[2]; to[1] = from[1]; to[2] = from[0]; to[3] = from[3]; break;
        case VK_FORMAT_R8_UNORM: to[0] = to[1] = to[2] = from[0]; break;
        case VK_FORMAT_R8G8_UNORM: to[0] = from[0]; to[1] = from[1]; to[2] = 0; break;
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
            for (int c = 0; c < 3; c++) {
                to[c] = store((word >> (10 * c) & 0x3ff) / 1023.0f);
            }
            to[3] = static_cast<uint8_t>((word >> 30) * 85);
            break;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
            to[0] = store(SmallFloat(word & 0x7ff, 6));
            to[1] = store(SmallFloat(word >> 11 & 0x7ff, 6));
            to[2] = store(SmallFloat(word >> 22, 5));
            break;
        case VK_FORMAT_R16_SFLOAT: to[0] = to[1] = to[2] = store(HalfToFloat(half[0])); break;
        case VK_FORMAT_R16G16_SFLOAT:
            to[0] = store(HalfToFloat(half[0]));
            to[1] = store(HalfToFloat(half[1]));
            to[2] = 0;
            break;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            for (int c = 0; c < 4; c++) {
                to[c] = store(HalfToFloat(half[c]));
            }
            break;
        case VK_FORMAT_D16_UNORM: to[0] = to[1] = to[2] = from[1]; break;
        case VK_FORMAT_D32_SFLOAT:
        case VK_FORMAT_R32_SFLOAT: {
            float v;
            memcpy(&v, from, 4);
            to[0] = to[1] = to[2] = store(v);
            break;
        }
        default: return false;
        }
    }
    return true;
}

void Renderer::Present(ScanBuffers& buffers, int interval) {
    std::unique_lock<std::mutex> lock(m_Mutex);
    UpdateSampling();
    m_PresentedCrop = buffers.crop;
    const bool hasBetween = m_Replayer->IsOn();
    if (hasBetween) {
        m_Replayer->NotePicture(buffers.textures[buffers.acquired].get(), buffers.crop);
    } else {
        m_Replayer->Forget();
    }
    Texture* finished = m_Finisher->Finish(buffers.textures[buffers.acquired].get(), &m_PresentedCrop);
    if (finished != nullptr) {
        finished = m_Finisher->PutTogether(finished, &m_PresentedCrop);
        if (finished == nullptr) {
            return;  // the first of two eyes
        }
    }
    m_Presented = Ref<Texture>(finished);
    m_Replayer->NoteOwn(m_Presenter->GetDue(interval));
    if (hasBetween) {
        m_Replayer->Present(finished, m_PresentedCrop, m_Presenter->GetDue(interval), interval);
        m_Replayer->LogTally();
    }
    const bool pacesBefore = options.pacesFrames && Presenter::GetWanted().isEven && !hasBetween;
    if (pacesBefore) {
        lock.unlock();
        m_Presenter->Pace(interval);
        lock.lock();
    }
    // For testing: TTYD_PRESENT_TIMES=FILE writes the milliseconds from each picture's moment to the next one's, without a window too.
    if (static const char* const file = getenv("TTYD_PRESENT_TIMES"); file != nullptr) {
        static FILE* const s_Times = fopen(file, "w");
        static auto s_Before = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        if (s_Times != nullptr) {
            fprintf(s_Times, "%d %.3f\n", pacesBefore ? 1 : 0, std::chrono::duration<double, std::milli>(now - s_Before).count());
            fflush(s_Times);
        }
        s_Before = now;
    }
    m_TestWindow = Ref<Texture>();
    if (window == nullptr) {
        m_TestWindow = Ref<Texture>(m_Presenter->PresentForTest(m_Presented.get(), m_PresentedCrop));
    } else if (!hasBetween) {
        m_Presenter->Present(m_Presented.get(), m_PresentedCrop);
    }
    m_Current.frames = m_Last.frames + 1;
    m_Current.skippedDraws += m_Last.skippedDraws;
    m_Current.waitMilliseconds = waitedMicroseconds.exchange(0) / 1000.0f;
    m_Last = m_Current;
    m_Current = {};
    std::vector<uint8_t> cacheToSave;
    if (!options.pipelineCacheFile.empty() && m_PipelineCache != VK_NULL_HANDLE && m_PipelinesBuiltSinceSave >= 32) {
        const auto now = std::chrono::steady_clock::now();
        if (now - m_LastCacheSave >= std::chrono::seconds(5)) {
            size_t size = 0;
            if (vkGetPipelineCacheData(device.device, m_PipelineCache, &size, nullptr) == VK_SUCCESS && size > 0) {
                cacheToSave.resize(size);
                if (vkGetPipelineCacheData(device.device, m_PipelineCache, &size, cacheToSave.data()) == VK_SUCCESS &&
                    size > 0) {
                    cacheToSave.resize(size);
                } else {
                    cacheToSave.clear();
                }
            }
            m_PipelinesBuiltSinceSave = 0;
            m_LastCacheSave = now;
        }
    }
    lock.unlock();
    if (!cacheToSave.empty()) {
        WritePipelineCacheBytes(std::move(cacheToSave));
    }
    if (options.pacesFrames && !pacesBefore) {
        m_Presenter->Pace(interval);
    }
}

BufferPlace Renderer::Locate(uint64_t address, uint64_t size, bool isWritten) {
    return m_Recording != nullptr ? m_Recording->Locate(address, size, isWritten) : memory.Resolve(address);
}

Texture* Renderer::Seen(Texture* texture, bool isWritten) {
    if (m_Recording == nullptr || texture == nullptr) {
        return texture;
    }
    return isWritten ? m_Recording->Written(texture) : texture->between != nullptr ? texture->between : texture;
}

void Renderer::LetGo() {
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (m_Replayer) {
        m_Replayer->Forget();
    }
}

bool Renderer::CapturePresented(gfx::Picture* out) {
    bool isWindow;
    Ref<Texture> texture;
    Region crop;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        isWindow = static_cast<bool>(m_TestWindow);
        if (isWindow) {
            texture = m_TestWindow;
        } else {
            texture = m_Presented;
        }
        crop = m_PresentedCrop;
    }
    if (!texture || !Capture(texture.get(), 0, 0, out)) {
        return false;
    }
    if (isWindow) {
        return true;
    }
    if (crop.width <= 0 || crop.height <= 0 || crop.x < 0 || crop.y < 0 || crop.x >= out->width || crop.y >= out->height) {
        crop = {0, 0, 0, out->width, out->height, 1};
    }
    gfx::Picture part;
    part.width = std::min(crop.width, out->width - crop.x);
    part.height = std::min(crop.height, out->height - crop.y);
    part.pixels.reserve(size_t(part.width) * part.height * 4);
    // The game's row 0 is the bottom one.
    for (int y = part.height - 1; y >= 0; y--) {
        const uint8_t* row = &out->pixels[(size_t(y + crop.y) * out->width + crop.x) * 4];
        part.pixels.insert(part.pixels.end(), row, row + size_t(part.width) * 4);
    }
    *out = std::move(part);
    return true;
}

gfx::Statistics Renderer::GetStatistics() {
    std::lock_guard<std::mutex> lock(m_Mutex);
    gfx::Statistics result = m_Last;
    result.skippedDraws += m_Current.skippedDraws;
    result.validationErrors = device.validationErrors;
    result.textureMemory = device.imageBytes;
    result.hasTextureTables = device.hasTables;
    return result;
}

VkSampler Renderer::GetSampler(const SamplerDescription& d) {
    std::lock_guard<std::mutex> lock(m_SamplerMutex);
    auto it = m_Samplers.find(d);
    if (it != m_Samplers.end()) {
        return it->second;
    }
    VkSamplerCreateInfo info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.magFilter = d.magFilter != 0 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    info.minFilter = (d.minFilter & 1) != 0 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    info.mipmapMode = d.minFilter >= 4 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = static_cast<VkSamplerAddressMode>(d.wrap[0]);
    info.addressModeV = static_cast<VkSamplerAddressMode>(d.wrap[1]);
    info.addressModeW = static_cast<VkSamplerAddressMode>(d.wrap[2]);
    info.mipLodBias = std::min(std::max(d.lodBias, -device.properties.limits.maxSamplerLodBias),
                               device.properties.limits.maxSamplerLodBias);
    info.anisotropyEnable = d.maxAnisotropy > 1.0f && device.features.samplerAnisotropy;
    info.maxAnisotropy = std::min(d.maxAnisotropy, device.properties.limits.maxSamplerAnisotropy);
    info.compareEnable = d.compares != 0;
    info.compareOp = static_cast<VkCompareOp>(d.compareFunction);
    info.minLod = d.minLod;
    info.maxLod = std::max(d.maxLod, d.minLod);
    if (d.minFilter < 2) {
        // Without mip levels: the first one only.
        info.minLod = 0.0f;
        info.maxLod = 0.25f;
    }
    VkSamplerReductionModeCreateInfo reduction = {VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO};
    reduction.reductionMode = static_cast<VkSamplerReductionMode>(d.reduction);
    if (d.reduction != 0 && d.compares == 0) {
        info.pNext = &reduction;
    }
    const float* b = d.border;
    VkSamplerCustomBorderColorCreateInfoEXT border = {VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT};
    if (b[0] == 0.0f && b[1] == 0.0f && b[2] == 0.0f) {
        info.borderColor = b[3] >= 0.5f ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    } else if (b[0] == 1.0f && b[1] == 1.0f && b[2] == 1.0f && b[3] == 1.0f) {
        info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    } else if (device.hasCustomBorderColor && m_CustomBorders < 1000) {
        m_CustomBorders++;
        info.borderColor = VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;
        memcpy(border.customBorderColor.float32, b, sizeof(d.border));
        border.pNext = info.pNext;
        info.pNext = &border;
    } else {
        info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    }
    VkSampler sampler = VK_NULL_HANDLE;
    Check(vkCreateSampler(device.device, &info, nullptr, &sampler), "vkCreateSampler");
    m_Samplers[d] = sampler;
    return sampler;
}

void Renderer::SetSampling(float anisotropy, float lodBias, bool hasPixels) {
    m_WantedAnisotropy = anisotropy;
    m_WantedLodBias = lodBias;
    m_WantsPixels = hasPixels;
}

void Renderer::UpdateSampling() {
    if (m_Anisotropy == m_WantedAnisotropy && m_LodBias == m_WantedLodBias && m_HasPixels == m_WantsPixels) {
        return;
    }
    m_Anisotropy = m_WantedAnisotropy;
    m_LodBias = m_WantedLodBias;
    m_HasPixels = m_WantsPixels;
    m_TunedSamplers.clear();
    // Whatever holds a sampler is written again.
    m_GraphicsSets = m_ComputeSets = ~0u;
    for (std::unique_ptr<Context>& context : m_Contexts) {
        context->tables.hasSamplers = false;
        context->tables.small = VK_NULL_HANDLE;
    }
}

VkSampler Renderer::Tune(VkSampler sampler) {
    if (m_Anisotropy <= 1.0f && m_LodBias == 0.0f && !m_HasPixels) {
        return sampler;
    }
    const auto known = m_TunedSamplers.find(sampler);
    if (known != m_TunedSamplers.end()) {
        return known->second;
    }
    SamplerDescription d;
    {
        std::lock_guard<std::mutex> lock(m_SamplerMutex);
        for (const auto& entry : m_Samplers) {
            if (entry.second == sampler) {
                d = entry.first;
                break;
            }
        }
    }
    VkSampler tuned = sampler;
    // Only smooth reading of ordinary pictures with smaller copies: not of depths, nor the reads of single levels.
    if ((d.minFilter == 3 || d.minFilter == 5) && d.magFilter != 0 && d.compares == 0 && d.reduction == 0 && d.maxLod > d.minLod) {
        d.maxAnisotropy = std::max(d.maxAnisotropy, m_Anisotropy);
        // The passes over the whole screen (glow, blur) pick their levels themselves and would be moved as well. They stop at
        // the edges in both directions; that the pictures of the world mostly repeat is taken for granted here.
        if (d.wrap[0] != VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE || d.wrap[1] != VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE) {
            d.lodBias += m_LodBias;
            d.magFilter = m_HasPixels ? 0 : d.magFilter;
        }
        tuned = GetSampler(d);
    }
    return m_TunedSamplers[sampler] = tuned;
}

void Renderer::CreateDummyImages() {
    auto makeImage = [&](DummyImage& out, VkImageType type, uint32_t layers, VkImageCreateFlags flags, const char* label) {
        VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.flags = flags;
        info.imageType = type;
        info.format = VK_FORMAT_R8G8B8A8_UNORM;
        info.extent = {1, 1, 1};
        info.mipLevels = 1;
        info.arrayLayers = layers;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        Check(vkCreateImage(device.device, &info, nullptr, &out.image), "vkCreateImage (dummy)");
        out.allocation = device.AllocateForImage(out.image);
        device.imageBytes += out.allocation.size;
        device.Name(VK_OBJECT_TYPE_IMAGE, reinterpret_cast<uint64_t>(out.image), label);
    };
    makeImage(m_DummyImage1D, VK_IMAGE_TYPE_1D, 1, 0, "dummy 1D");
    makeImage(m_DummyImage2D, VK_IMAGE_TYPE_2D, 6, VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT, "dummy 2D/cube");
    makeImage(m_DummyImage3D, VK_IMAGE_TYPE_3D, 1, 0, "dummy 3D");

    auto makeView = [&](VkImage image, VkImageViewType viewType, uint32_t layers) {
        VkImageViewCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image = image;
        info.viewType = viewType;
        info.format = VK_FORMAT_R8G8B8A8_UNORM;
        info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers};
        VkImageView view = VK_NULL_HANDLE;
        Check(vkCreateImageView(device.device, &info, nullptr, &view), "vkCreateImageView (dummy)");
        m_DummyViews[static_cast<int>(viewType)] = view;
    };
    makeView(m_DummyImage1D.image, VK_IMAGE_VIEW_TYPE_1D, 1);
    makeView(m_DummyImage2D.image, VK_IMAGE_VIEW_TYPE_2D, 1);
    makeView(m_DummyImage3D.image, VK_IMAGE_VIEW_TYPE_3D, 1);
    makeView(m_DummyImage2D.image, VK_IMAGE_VIEW_TYPE_CUBE, 6);
    makeView(m_DummyImage1D.image, VK_IMAGE_VIEW_TYPE_1D_ARRAY, 1);
    makeView(m_DummyImage2D.image, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 6);
    makeView(m_DummyImage2D.image, VK_IMAGE_VIEW_TYPE_CUBE_ARRAY, 6);

    // Transition all 3 dummy images to GENERAL and clear them to zeros before any shader executes.
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.queueFamilyIndex = device.queueFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    Check(vkCreateCommandPool(device.device, &poolInfo, nullptr, &pool), "vkCreateCommandPool (dummy)");
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo allocInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    allocInfo.commandPool = pool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    Check(vkAllocateCommandBuffers(device.device, &allocInfo, &cmd), "vkAllocateCommandBuffers (dummy)");
    VkCommandBufferBeginInfo beginInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(cmd, &beginInfo), "vkBeginCommandBuffer (dummy)");

    VkImageMemoryBarrier2 barriers[3] = {};
    const VkImage imgs[3] = {m_DummyImage1D.image, m_DummyImage2D.image, m_DummyImage3D.image};
    const uint32_t layerCounts[3] = {1, 6, 1};
    for (int i = 0; i < 3; i++) {
        barriers[i] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        barriers[i].srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        barriers[i].dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barriers[i].dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
        barriers[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barriers[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barriers[i].srcQueueFamilyIndex = barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].image = imgs[i];
        barriers[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layerCounts[i]};
    }
    VkDependencyInfo dep = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 3;
    dep.pImageMemoryBarriers = barriers;
    vkCmdPipelineBarrier2(cmd, &dep);

    const VkClearColorValue zero = {};
    for (int i = 0; i < 3; i++) {
        const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layerCounts[i]};
        vkCmdClearColorImage(cmd, imgs[i], VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
    }
    MemoryBarrier(cmd);
    Check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer (dummy)");

    VkCommandBufferSubmitInfo cmdSubmit = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cmdSubmit.commandBuffer = cmd;
    VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmdSubmit;
    {
        std::lock_guard<std::mutex> submitLock(submitMutex);
        Check(vkQueueSubmit2(device.queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit2 (dummy)");
        vkQueueWaitIdle(device.queue);
    }
    vkDestroyCommandPool(device.device, pool, nullptr);
}

void Renderer::DestroyDummyImages() {
    for (VkImageView& view : m_DummyViews) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device.device, view, nullptr);
            view = VK_NULL_HANDLE;
        }
    }
    for (DummyImage* dummy : {&m_DummyImage1D, &m_DummyImage2D, &m_DummyImage3D}) {
        if (dummy->image != VK_NULL_HANDLE) {
            vkDestroyImage(device.device, dummy->image, nullptr);
            device.imageBytes -= dummy->allocation.size;
            device.Free(dummy->allocation);
            dummy->image = VK_NULL_HANDLE;
        }
    }
}

VkImageView Renderer::GetDummyView(VkImageViewType type) const {
    const int idx = static_cast<int>(type);
    if (idx >= 0 && idx < 7 && m_DummyViews[idx] != VK_NULL_HANDLE) {
        return m_DummyViews[idx];
    }
    return m_DummyViews[static_cast<int>(VK_IMAGE_VIEW_TYPE_2D)];
}

}  // namespace vk
}  // namespace pce
