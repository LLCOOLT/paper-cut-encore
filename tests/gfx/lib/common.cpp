#include "../common.h"

int g_Failures = 0;

static void* GiveMemory(size_t size, size_t alignment, void*) { return _aligned_malloc(size, alignment); }

Screen::Screen(bool validation) {
    pce::gfx::Options options;
    options.validation = validation;
    options.pacesFrames = false;
    pce::gfx::SetOptions(options);
    pce::gfx::SetShaderSource([](const pce::gfx::ShaderRequest& request, std::vector<uint32_t>* spirv) {
        const auto& stage = request.stages[request.stage];
        const uint32_t* words = static_cast<const uint32_t*>(stage.code);
        spirv->assign(words, words + stage.codeSize / 4);
        return true;
    });
    nn::gfx::Initialize();
    DeviceInfo deviceInfo;
    deviceInfo.SetDefault();
    device.Initialize(deviceInfo);
    nvnDeviceSetDepthMode(device.ToNvnDevice(), 1);

    Queue::Data* data = queue.ToData();
    data->pDevice = &device;
    data->pNvnQueue = data->nvnQueue;
    NVNqueueBuilder builder;
    nvnQueueBuilderSetDevice(&builder, device.ToNvnDevice());
    nvnQueueBuilderSetDefaults(&builder);
    nvnQueueBuilderSetQueueMemory(&builder, GiveMemory(nvnQueueBuilderGetQueueMemorySize(&builder), 0x1000, nullptr), 0x1000);
    nvnQueueInitialize(static_cast<NVNqueue*>(data->pNvnQueue), &builder);

    visible = new Pool(&device, MemoryPoolProperty_CpuUncached | MemoryPoolProperty_GpuCached, 32 << 20);
    invisible = new Pool(&device,
                         MemoryPoolProperty_CpuInvisible | MemoryPoolProperty_GpuCached | MemoryPoolProperty_Compressible,
                         64 << 20);
    DescriptorPoolInfo poolInfo;
    poolInfo.SetDefault();
    poolInfo.SetDescriptorPoolType(DescriptorPoolType_TextureView);
    poolInfo.SetSlotCount(256 + 1024);
    textures.Initialize(&device, poolInfo, &visible->pool, 0, 0);
    poolInfo.SetDescriptorPoolType(DescriptorPoolType_Sampler);
    poolInfo.SetSlotCount(256 + 64);
    samplers.Initialize(&device, poolInfo, &visible->pool, 0, 0);

    CommandBufferInfo commandInfo;
    commandInfo.SetDefault();
    commands.Initialize(&device, commandInfo);
    FenceInfo fenceInfo;
    fenceInfo.SetDefault();
    fence.Initialize(&device, fenceInfo);
}

Buffer* Screen::MakeBuffer(const void* data, size_t size, int access, Pool* pool) {
    pool = pool != nullptr ? pool : visible;
    BufferInfo info;
    info.SetDefault();
    info.SetSize(size);
    info.SetGpuAccessFlags(access);
    ptrdiff_t offset = pool->Allocate(size, Buffer::GetBufferAlignment(&device, info));
    if (data != nullptr) {
        memcpy(pool->memory + offset, data, size);
    }
    Buffer* buffer = new Buffer;
    buffer->Initialize(&device, info, &pool->pool, offset, size);
    return buffer;
}

TestTexture* Screen::MakeTexture(ImageFormat format, int width, int height, int access, int levels, int layers, int depth,
                                 Pool* pool) {
    pool = pool != nullptr ? pool : (access & (GpuAccess_ColorBuffer | GpuAccess_DepthStencil)) != 0 ? invisible : visible;
    TestTexture* t = new TestTexture;
    t->info.SetDefault();
    t->info.SetImageFormat(format);
    t->info.SetWidth(width);
    t->info.SetHeight(height);
    t->info.SetDepth(depth);
    t->info.SetImageStorageDimension(depth > 1 ? ImageStorageDimension_3d : ImageStorageDimension_2d);
    t->info.SetMipCount(levels);
    t->info.SetArrayLength(layers > 1 ? layers : 0);
    t->info.SetGpuAccessFlags(access);
    t->size = Texture::CalculateMipDataSize(&device, t->info);
    ptrdiff_t offset = pool->Allocate(t->size, Texture::CalculateMipDataAlignment(&device, t->info));
    t->memory = pool->memory + offset;
    t->texture.Initialize(&device, t->info, &pool->pool, offset, t->size);
    if ((access & GpuAccess_ColorBuffer) != 0) {
        ColorTargetViewInfo info;
        info.SetDefault();
        info.SetImageFormat(format);
        info.SetTexturePtr(&t->texture);
        t->color.Initialize(&device, info);
    }
    if ((access & GpuAccess_DepthStencil) != 0) {
        DepthStencilViewInfo info;
        info.SetDefault();
        info.SetImageFormat(format);
        info.SetTexturePtr(&t->texture);
        t->depth.Initialize(&device, info);
    }
    MakeView(t, format, depth > 1 ? ImageDimension_3d : layers > 1 ? ImageDimension_2dArray : ImageDimension_2d, 0, levels, 0,
             layers);
    return t;
}

void Screen::MakeView(TestTexture* t, ImageFormat format, ImageDimension dimension, int level, int levels, int layer, int layers,
                      const int* channels) {
    TextureViewInfo info;
    info.SetDefault();
    info.SetImageFormat(format);
    info.SetImageDimension(dimension);
    info.SetTexturePtr(&t->texture);
    info.EditSubresourceRange().EditMipRange().SetMinMipLevel(level);
    info.EditSubresourceRange().EditMipRange().SetMipCount(levels);
    info.EditSubresourceRange().EditArrayRange().SetBaseArrayIndex(layer);
    info.EditSubresourceRange().EditArrayRange().SetArrayLength(layers);
    if (channels != nullptr) {
        info.SetChannelMapping(static_cast<ChannelMapping>(channels[0]), static_cast<ChannelMapping>(channels[1]),
                               static_cast<ChannelMapping>(channels[2]), static_cast<ChannelMapping>(channels[3]));
    }
    t->view.Initialize(&device, info);
    textures.BeginUpdate();
    textures.SetTextureView(nextTexture, &t->view);
    textures.EndUpdate();
    textures.GetDescriptorSlot(&t->slot, nextTexture++);
}

DescriptorSlot Screen::MakeSampler(FilterMode filter, TextureAddressMode address) {
    SamplerInfo info;
    info.SetDefault();
    info.SetFilterMode(filter);
    info.SetAddressU(address);
    info.SetAddressV(address);
    info.SetAddressW(address);
    Sampler sampler;
    sampler.Initialize(&device, info);
    gfx::pfnc_nvnSamplerPoolRegisterSampler(samplers.ToData()->pNvnPool, nextSampler, sampler.ToData()->pNvnSampler);
    DescriptorSlot slot;
    samplers.GetDescriptorSlot(&slot, nextSampler++);
    return slot;
}

void Screen::Begin() {
    commands.Reset();
    commands.Begin();
    commands.SetDescriptorPool(&textures);
    commands.SetDescriptorPool(&samplers);
}

void Screen::Run() {
    commands.End();
    queue.ExecuteCommand(&commands, &fence);
    queue.Flush();
    fence.Sync(nn::TimeSpan::FromMilliSeconds(10000));
}

void Screen::SetViewport(float x, float y, float width, float height, CommandBuffer* to) {
    ViewportScissorStateInfo info;
    info.SetDefault();
    info.SetScissorEnabled(true);
    ViewportStateInfo viewport;
    viewport.SetDefault();
    viewport.SetOriginX(x);
    viewport.SetOriginY(y);
    viewport.SetWidth(width);
    viewport.SetHeight(height);
    ScissorStateInfo scissor;
    scissor.SetDefault();
    scissor.SetOriginX(static_cast<int>(x));
    scissor.SetOriginY(static_cast<int>(y));
    scissor.SetWidth(static_cast<int>(width));
    scissor.SetHeight(static_cast<int>(height));
    info.SetViewportStateInfoArray(&viewport, 1);
    info.SetScissorStateInfoArray(&scissor, 1);
    nn::gfx::util::ViewportScissorStateHolder<1> holder;
    holder.Initialize(&device, info);
    (to != nullptr ? to : &commands)->SetViewportScissorState(&holder.Get());
}

void Screen::SetTarget(TestTexture* color, TestTexture* depth) {
    const ColorTargetView* views[1] = {color != nullptr ? &color->color : nullptr};
    commands.SetRenderTargets(color != nullptr ? 1 : 0, views, depth != nullptr ? &depth->depth : nullptr);
    const TextureInfo& info = (color != nullptr ? color : depth)->info;
    SetViewport(0, 0, static_cast<float>(info.GetWidth()), static_cast<float>(info.GetHeight()));
    SetBlend([](BlendTargetStateInfo&) {});
    SetDepth([](DepthStencilStateInfo& d) { d.SetDepthWriteEnabled(false); });
    SetRaster([](RasterizerStateInfo& r) { r.SetCullMode(CullMode_None); });
}

void Screen::SetBlend(const std::function<void(BlendTargetStateInfo&)>& setup, CommandBuffer* to) {
    BlendTargetStateInfo target;
    target.SetDefault();
    setup(target);
    BlendStateInfo info;
    info.SetDefault();
    info.SetBlendTargetStateInfoArray(&target, 1);
    std::vector<uint64_t> memory(BlendState::GetRequiredMemorySize(info) / 8 + 1);
    BlendState state;
    state.SetMemory(memory.data(), memory.size() * 8);
    state.Initialize(&device, info);
    (to != nullptr ? to : &commands)->SetBlendState(&state);
    state.Finalize(&device);
}
void Screen::SetDepth(const std::function<void(DepthStencilStateInfo&)>& setup, CommandBuffer* to) {
    DepthStencilStateInfo info;
    info.SetDefault();
    setup(info);
    DepthStencilState state;
    state.Initialize(&device, info);
    (to != nullptr ? to : &commands)->SetDepthStencilState(&state);
}
void Screen::SetRaster(const std::function<void(RasterizerStateInfo&)>& setup, CommandBuffer* to) {
    RasterizerStateInfo info;
    info.SetDefault();
    info.SetScissorEnabled(true);
    setup(info);
    RasterizerState state;
    state.Initialize(&device, info);
    (to != nullptr ? to : &commands)->SetRasterizerState(&state);
}

void Screen::SetVertices(Buffer* buffer, const std::vector<int>& sizes, CommandBuffer* to) {
    to = to != nullptr ? to : &commands;
    std::vector<VertexAttributeStateInfo> attributes(sizes.size());
    int offset = 0;
    for (size_t i = 0; i < sizes.size(); i++) {
        attributes[i].SetDefault();
        attributes[i].SetShaderSlot(static_cast<int>(i));
        attributes[i].SetBufferIndex(0);
        attributes[i].SetOffset(offset);
        attributes[i].SetFormat(sizes[i] == 2 ? AttributeFormat_32_32_Float
                                : sizes[i] == 3 ? AttributeFormat_32_32_32_Float : AttributeFormat_32_32_32_32_Float);
        offset += sizes[i] * 4;
    }
    VertexBufferStateInfo stride;
    stride.SetDefault();
    stride.SetStride(offset);
    VertexStateInfo info;
    info.SetDefault();
    info.SetVertexAttributeStateInfoArray(attributes.data(), static_cast<int>(attributes.size()));
    info.SetVertexBufferStateInfoArray(&stride, 1);
    std::vector<uint64_t> memory(VertexState::GetRequiredMemorySize(info) / 8 + 1);
    VertexState state;
    state.SetMemory(memory.data(), memory.size() * 8);
    state.Initialize(&device, info, nullptr);
    to->SetVertexState(&state);
    GpuAddress address;
    buffer->GetGpuAddress(&address);
    to->SetVertexBuffer(0, address, offset, nvnBufferGetAddress(buffer->GetNvnBuffer()) != 0 ? 0x10000 : 0);
    state.Finalize(&device);
}

std::vector<uint8_t> Screen::Read(TestTexture* t, int bytesPerTexel, int level, int layer) {
    NVNtextureView view;
    nvnTextureViewSetDefaults(&view);
    nvnTextureViewSetLevels(&view, level, 1);
    NVNcopyRegion region = {0, 0, layer, std::max(t->info.GetWidth() >> level, 1), std::max(t->info.GetHeight() >> level, 1), 1};
    std::vector<uint8_t> result(size_t(region.width) * region.height * bytesPerTexel);
    nvnTextureInvalidateTexels(t->texture.ToData()->pNvnTexture, &view, &region);
    nvnTextureReadTexels(t->texture.ToData()->pNvnTexture, &view, &region, result.data());
    return result;
}

int Finish() {
    pce::gfx::Statistics statistics = pce::gfx::GetStatistics();
    CHECK(statistics.skippedDraws == 0, "%llu draws were left out", static_cast<unsigned long long>(statistics.skippedDraws));
    pce::gfx::Shutdown();
    statistics = pce::gfx::GetStatistics();
    CHECK(statistics.validationErrors == 0, "%llu validation errors", static_cast<unsigned long long>(statistics.validationErrors));
    printf(g_Failures == 0 ? "  all passed\n" : "  %d checks FAILED\n", g_Failures);
    return g_Failures != 0;
}
