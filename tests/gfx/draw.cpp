// The way of the game through the graphics layer, off screen: nn::gfx objects, hand-written shaders, pictures read
// back and compared.
#include "common.h"

// The game's files declare these for themselves.
extern void (*pfnc_nvnCommandBufferBeginQuery)(NVNcommandBuffer* commandBuffer, int target);
extern void (*pfnc_nvnCommandBufferEndQuery)(NVNcommandBuffer* commandBuffer, int target, NVNbufferAddress buffer);

static const float QUAD[] = {
    // Position, texture coordinates (z: level, w: layer). As in the game's screen passes, v = 0 is at y = -1: a texture
    // comes out with its rows in the same order.
    -1, 1, 0.5f, 1, 0, 1, 0, 0,  -1, -1, 0.5f, 1, 0, 0, 0, 0, 1, 1, 0.5f, 1, 1, 1, 0, 0, 1, -1, 0.5f, 1, 1, 0, 0, 0};

typedef std::vector<uint8_t> Bytes;
static bool Near(const uint8_t* pixel, int r, int g, int b, int a, int by = 1) {
    return abs(pixel[0] - r) <= by && abs(pixel[1] - g) <= by && abs(pixel[2] - b) <= by && abs(pixel[3] - a) <= by;
}
static void ExpectAt(const Bytes& picture, int width, int x, int y, int r, int g, int b, int a, const char* what, int by = 1) {
    const uint8_t* p = &picture[(size_t(y) * width + x) * 4];
    CHECK(Near(p, r, g, b, a, by), "%s at %d,%d: %d %d %d %d, not %d %d %d %d", what, x, y, p[0], p[1], p[2], p[3], r, g, b, a);
}

static const int RGBA_ACCESS = GpuAccess_ColorBuffer | GpuAccess_Texture | GpuAccess_Read | GpuAccess_Write;

/** Four vertices of one colour over a rectangle in clip space. */
static Buffer* ColorQuad(Screen& s, float x0, float y0, float x1, float y1, float z, float r, float g, float b, float a) {
    const float v[] = {x0, y1, z, 1, r, g, b, a, x0, y0, z, 1, r, g, b, a, x1, y1, z, 1, r, g, b, a, x1, y0, z, 1, r, g, b, a};
    return s.MakeBuffer(v, sizeof(v), GpuAccess_VertexBuffer);
}
static void DrawQuad(Screen& s, Buffer* quad, CommandBuffer* to = nullptr) {
    s.SetVertices(quad, {4, 4}, to);
    (to != nullptr ? to : &s.commands)->Draw(PrimitiveTopology_TriangleStrip, 4, 0);
}

static void TestTriangle(Screen& s, const TShader<DefaultApi>* shader) {
    printf("clear and triangle\n");
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 64, 32, RGBA_ACCESS);
    // Counter-clockwise with y up, as on the screen. Row 0 is the one at y = -1.
    const float v[] = {-1, 1, 0, 1, 1, 0, 0, 1, -1, -1, 0, 1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 1};
    Buffer* vertices = s.MakeBuffer(v, sizeof(v), GpuAccess_VertexBuffer);
    const uint16_t order[] = {0, 1, 2};
    Buffer* indices = s.MakeBuffer(order, sizeof(order), GpuAccess_IndexBuffer);
    GpuAddress indexAddress;
    indices->GetGpuAddress(&indexAddress);
    for (int culled = 0; culled < 2; culled++) {
        s.Begin();
        s.commands.ClearColor(&target->color, 0, 0, 1, 1, nullptr);
        s.SetTarget(target);
        // The default front face is counter-clockwise: culling the back keeps it, culling the front does not.
        s.SetRaster([&](RasterizerStateInfo& r) { r.SetCullMode(culled ? CullMode_Front : CullMode_Back); });
        s.commands.SetShader(shader, 0x3f);
        s.SetVertices(vertices, {4, 4});
        s.commands.DrawIndexed(PrimitiveTopology_TriangleList, IndexFormat_Uint16, indexAddress, 3, 0);
        s.Run();
        Bytes picture = s.Read(target, 4);
        ExpectAt(picture, 64, 5, 28, culled ? 0 : 255, 0, culled ? 255 : 0, 255, culled ? "culled" : "triangle");
        ExpectAt(picture, 64, 60, 1, 0, 0, 255, 255, "clear");
    }
    // A clear of some channels, inside the scissor only.
    s.Begin();
    s.SetTarget(target);
    s.SetViewport(0, 0, 16, 32);
    const float alpha[4] = {1, 1, 1, 0.5f};
    nvnCommandBufferClearColor(s.commands.GetNvnCommandBuffer(), 0, alpha, 8);
    s.Run();
    Bytes picture = s.Read(target, 4);
    ExpectAt(picture, 64, 5, 25, 0, 0, 255, 128, "alpha clear");
    ExpectAt(picture, 64, 40, 25, 0, 0, 255, 255, "outside of the alpha clear");
}

static void TestTextures(Screen& s, const TShader<DefaultApi>* sampled, const TShader<DefaultApi>* sampledArray) {
    printf("textures: tiled memory, levels, layers, channels, sRGB\n");
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 64, 64, RGBA_ACCESS);
    Buffer* quad = s.MakeBuffer(QUAD, sizeof(QUAD), GpuAccess_VertexBuffer);
    DescriptorSlot point = s.MakeSampler(FilterMode_MinPoint_MagPoint_MipPoint);
    auto draw = [&](TestTexture* texture, const TShader<DefaultApi>* shader, int slot) {
        s.Begin();
        s.SetTarget(target);
        s.commands.SetShader(shader, 0x3f);
        s.commands.SetTextureAndSampler(slot, ShaderStage_Pixel, texture->slot, point);
        DrawQuad(s, quad);
        s.Run();
        return s.Read(target, 4);
    };
    // An 8x8 picture written by hand into the pool: 32 bytes of a row, one GOB. Texel (x, y) is (x * 30, y * 30, 7, 255).
    TestTexture* small = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 8, 8, GpuAccess_Texture);
    CHECK(small->size == 512, "one GOB, not %zu bytes", small->size);
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 32; x++) {
            const uint8_t texel[4] = {static_cast<uint8_t>(x / 4 * 30), static_cast<uint8_t>(y * 30), 7, 255};
            small->memory[(x & 15) | (y & 1) << 4 | (y & 6) << 5 | (x & 16) << 1] = texel[x % 4];
        }
    }
    Bytes picture = draw(small, sampled, 3);
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            ExpectAt(picture, 64, x * 8 + 4, y * 8 + 4, x * 30, y * 30, 7, 255, "tiled texture");
        }
    }
    const int swapped[4] = {4, 0, 1, 2};  // blue, zero, one, red
    s.MakeView(small, ImageFormat_R8_G8_B8_A8_Unorm, ImageDimension_2d, 0, 1, 0, 1, swapped);
    ExpectAt(draw(small, sampled, 3), 64, 60, 4, 7, 0, 255, 210, "channel mapping");
    s.MakeView(small, static_cast<ImageFormat>(0x0b06), ImageDimension_2d, 0, 1, 0, 1);
    ExpectAt(draw(small, sampled, 3), 64, 60, 60, 164, 164, 1, 255, "sRGB view", 2);

    // Three layers with two levels, written from the CPU: each has its own colour.
    TestTexture* array = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 16, 16, GpuAccess_Texture, 2, 3);
    for (int layer = 0; layer < 3; layer++) {
        for (int level = 0; level < 2; level++) {
            Bytes texels;
            for (int i = 0; i < (16 >> level) * (16 >> level); i++) {
                const uint8_t texel[4] = {static_cast<uint8_t>(layer * 50), static_cast<uint8_t>(level * 50), 9, 255};
                texels.insert(texels.end(), texel, texel + 4);
            }
            NVNtextureView view;
            nvnTextureViewSetDefaults(&view);
            nvnTextureViewSetLevels(&view, level, 1);
            NVNcopyRegion region = {0, 0, layer, 16 >> level, 16 >> level, 1};
            nvnTextureWriteTexels(array->texture.ToData()->pNvnTexture, &view, &region, texels.data());
            nvnTextureFlushTexels(array->texture.ToData()->pNvnTexture, &view, &region);
        }
    }
    for (int layer = 0; layer < 3; layer++) {
        for (int level = 0; level < 2; level++) {
            float vertices[32];
            memcpy(vertices, QUAD, sizeof(vertices));
            for (int i = 0; i < 4; i++) {
                vertices[i * 8 + 6] = static_cast<float>(level);
                vertices[i * 8 + 7] = static_cast<float>(layer);
            }
            quad = s.MakeBuffer(vertices, sizeof(vertices), GpuAccess_VertexBuffer);
            ExpectAt(draw(array, sampledArray, 0), 64, 30, 30, layer * 50, level * 50, 9, 255, "layer and level");
        }
    }
    quad = s.MakeBuffer(QUAD, sizeof(QUAD), GpuAccess_VertexBuffer);

    // The font library's glyph sheet: 4 layers of one channel, seen as (1, 1, 1, R), filled while it is in use.
    TestTexture* glyphs = s.MakeTexture(ImageFormat_R8_Unorm, 40, 24, GpuAccess_Texture, 1, 4);
    const int alpha[4] = {1, 1, 1, 2};
    s.MakeView(glyphs, ImageFormat_R8_Unorm, ImageDimension_2dArray, 0, 1, 0, 4, alpha);
    Bytes glyph(10 * 6, 200);
    NVNcopyRegion region = {5, 3, 0, 10, 6, 1};
    pfnc_nvnTextureWriteTexels(glyphs->texture.ToData()->pNvnTexture, nullptr, &region, glyph.data());
    pfnc_nvnTextureFlushTexels(glyphs->texture.ToData()->pNvnTexture, nullptr, &region);
    picture = draw(glyphs, sampledArray, 0);
    ExpectAt(picture, 64, 16, 16, 255, 255, 255, 200, "glyph");

    // Drawn into, then sampled, in one command buffer.
    TestTexture* between = s.MakeTexture(ImageFormat_R16_G16_B16_A16_Float, 32, 32, RGBA_ACCESS);
    s.Begin();
    s.commands.ClearColor(&between->color, 0.25f, 0.5f, 0, 1, nullptr);
    s.SetTarget(between);
    s.commands.SetShader(sampled, 0x3f);
    s.commands.SetTextureAndSampler(3, ShaderStage_Pixel, small->slot, point);
    s.SetViewport(0, 0, 16, 16);
    DrawQuad(s, quad);
    nvnCommandBufferBarrier(s.commands.GetNvnCommandBuffer(), NVN_BARRIER_ORDER_FRAGMENTS_BIT | NVN_BARRIER_INVALIDATE_TEXTURE_BIT);
    s.SetTarget(target);
    s.commands.SetTextureAndSampler(3, ShaderStage_Pixel, between->slot, point);
    DrawQuad(s, quad);
    s.Run();
    picture = s.Read(target, 4);
    ExpectAt(picture, 64, 50, 50, 64, 128, 0, 255, "render to texture");
    // The small texture's view still is the sRGB one: 7 / 255 is almost nothing there.
    ExpectAt(picture, 64, 2, 2, 0, 0, 1, 255, "texture in a texture", 2);
}

static void TestStates(Screen& s, const TShader<DefaultApi>* shader) {
    printf("blending, depth, stencil, queries\n");
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 32, 32, RGBA_ACCESS);
    TestTexture* depth = s.MakeTexture(ImageFormat_D24_Unorm_S8_Uint, 32, 32, GpuAccess_DepthStencil | GpuAccess_Texture);
    Buffer* halfRed = ColorQuad(s, -1, -1, 1, 1, 0.5f, 1, 0, 0, 0.5f);
    Buffer* green = ColorQuad(s, -1, -1, 0, 1, 0.75f, 0, 1, 0, 1);
    Buffer* blue = ColorQuad(s, -1, 0, 1, 1, 0.25f, 0, 0, 1, 1);
    Buffer* counts = s.MakeBuffer(nullptr, 64, GpuAccess_QueryBuffer);

    s.Begin();
    s.commands.ClearColor(&target->color, 0, 0, 1, 1, nullptr);
    s.SetTarget(target);
    s.commands.SetShader(shader, 0x3f);
    s.SetBlend([](BlendTargetStateInfo& b) {
        b.SetBlendEnabled(true);
        b.SetSourceColorBlendFactor(BlendFactor_SourceAlpha);
        b.SetDestinationColorBlendFactor(BlendFactor_OneMinusSourceAlpha);
        b.SetDestinationAlphaBlendFactor(BlendFactor_One);
    });
    DrawQuad(s, halfRed);
    s.SetBlend([](BlendTargetStateInfo& b) { b.SetChannelMask(ChannelMask_Green); });
    DrawQuad(s, green);
    s.Run();
    Bytes picture = s.Read(target, 4);
    ExpectAt(picture, 32, 24, 5, 128, 0, 128, 255, "blend");
    ExpectAt(picture, 32, 5, 5, 128, 255, 128, 255, "channel mask");

    s.Begin();
    s.commands.ClearColor(&target->color, 0, 0, 0, 1, nullptr);
    s.commands.ClearDepthStencil(&depth->depth, 1.0f, 3, DepthStencilClearMode_DepthStencil, nullptr);
    s.SetTarget(target, depth);
    s.commands.SetShader(shader, 0x3f);
    s.SetDepth([](DepthStencilStateInfo& d) {
        d.SetDepthTestEnabled(true);
        d.SetStencilTestEnabled(true);
        for (StencilStateInfo* side : {&d.EditFrontStencilStateInfo(), &d.EditBackStencilStateInfo()}) {
            side->SetDepthPassOperation(StencilOperation_Replace);
            side->SetStencilRef(7);
        }
    });
    DrawQuad(s, halfRed);  // at 0.5: passes everywhere, stencil 7
    DrawQuad(s, green);    // at 0.75: behind
    pfnc_nvnCommandBufferBeginQuery(s.commands.GetNvnCommandBuffer(), 1);
    DrawQuad(s, blue);     // at 0.25: in front, the upper half
    GpuAddress address;
    counts->GetGpuAddress(&address);
    pfnc_nvnCommandBufferEndQuery(s.commands.GetNvnCommandBuffer(), 1, address.ToData()->value);
    s.Run();
    picture = s.Read(target, 4);
    ExpectAt(picture, 32, 5, 25, 0, 0, 255, 255, "nearer");
    ExpectAt(picture, 32, 5, 5, 255, 0, 0, 128, "farther is hidden");
    const uint64_t count = *static_cast<uint64_t*>(counts->Map());
    CHECK(count == 32 * 16, "%llu samples counted, not 512", static_cast<unsigned long long>(count));

    s.Begin();
    s.SetTarget(target, depth);
    s.commands.SetShader(shader, 0x3f);
    DepthStencilState state;
    DepthStencilStateInfo info;
    info.SetDefault();
    info.SetDepthWriteEnabled(false);
    info.SetStencilTestEnabled(true);
    info.EditFrontStencilStateInfo().SetStencilRef(3);
    info.EditBackStencilStateInfo().SetStencilRef(3);
    state.Initialize(&s.device, info);
    // Changed in place, as the game does: 3 is "equal". Nothing has the value 3 any more.
    pfnc_nvnDepthStencilStateSetStencilFunc(state.GetNvnDepthStencilState(), NVN_FACE_FRONT_AND_BACK, 3);
    s.commands.SetDepthStencilState(&state);
    DrawQuad(s, green);
    s.Run();
    picture = s.Read(target, 4);
    ExpectAt(picture, 32, 5, 5, 255, 0, 0, 128, "stencil keeps it out");
}

static void TestMemory(Screen& s, const TShader<DefaultApi>* uniform, const TShader<DefaultApi>* color) {
    printf("memory written between draws, nested command buffers\n");
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 32, 32, RGBA_ACCESS);
    Buffer* constants = s.MakeBuffer(nullptr, 256, GpuAccess_ConstantBuffer);
    Buffer* white = ColorQuad(s, -1, -1, 1, 1, 0, 1, 1, 1, 1);
    GpuAddress address;
    constants->GetGpuAddress(&address);
    for (int frame = 0; frame < 3; frame++) {
        const float value[4] = {frame * 0.25f, 1, 0, 1};
        s.Begin();
        s.SetTarget(target);
        s.commands.SetShader(uniform, 0x3f);
        s.commands.SetConstantBuffer(4, ShaderStage_Pixel, address, 256);
        DrawQuad(s, white);
        // After the recording, before the submission.
        memcpy(constants->Map(), value, sizeof(value));
        constants->FlushMappedRange(0, sizeof(value));
        constants->Unmap();
        s.Run();
        ExpectAt(s.Read(target, 4), 32, 9, 9, frame * 64, 255, 0, 255, "constants of this frame");
    }

    CommandBuffer nested;
    CommandBufferInfo info;
    info.SetDefault();
    info.SetCommandBufferType(CommandBufferType_Nested);
    nested.Initialize(&s.device, info);
    nested.Reset();
    nested.Begin();
    s.SetViewport(16, 0, 16, 32, &nested);
    DrawQuad(s, white, &nested);
    nested.End();
    s.Begin();
    s.SetTarget(target);
    s.commands.SetShader(color, 0x3f);
    s.commands.CallCommandBuffer(&nested);
    // The nested buffer's viewport stays.
    DrawQuad(s, ColorQuad(s, -1, -1, 1, 0, 0, 1, 0, 0, 1));
    // The nested buffer is recorded anew before this one runs: this one keeps what it called.
    nested.Reset();
    nested.Begin();
    nested.End();
    s.Run();
    Bytes picture = s.Read(target, 4);
    ExpectAt(picture, 32, 5, 5, 128, 255, 0, 255, "outside of the nested viewport", 2);
    ExpectAt(picture, 32, 20, 25, 255, 255, 255, 255, "nested draw");
    ExpectAt(picture, 32, 20, 5, 255, 0, 0, 255, "draw after the nested one");
    nested.Finalize(&s.device);
}

static void TestComputeAndCopies(Screen& s, const TShader<DefaultApi>* compute) {
    printf("compute, copies, present\n");
    TestTexture* image = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 16, 16, RGBA_ACCESS | 0x4000);
    Buffer* results = s.MakeBuffer(nullptr, 4 + 256 * 4, GpuAccess_UnorderedAccessBuffer);
    memset(results->Map(), 0, 4 + 256 * 4);
    const float value[4] = {1, 0.5f, 0, 0};
    Buffer* constants = s.MakeBuffer(value, sizeof(value), GpuAccess_ConstantBuffer);
    Buffer* back = s.MakeBuffer(nullptr, 1024, GpuAccess_Read);
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 64, 64, RGBA_ACCESS);
    GpuAddress address;
    s.Begin();
    s.commands.ClearColor(&target->color, 0, 0, 0, 0, nullptr);
    s.commands.SetShader(compute, 0x3f);
    constants->GetGpuAddress(&address);
    s.commands.SetConstantBuffer(4, ShaderStage_Compute, address, sizeof(value));
    results->GetGpuAddress(&address);
    s.commands.SetUnorderedAccessBuffer(1, ShaderStage_Compute, address, 4 + 256 * 4);
    s.commands.SetImage(0, ShaderStage_Compute, image->slot);
    s.commands.Dispatch(2, 2, 1);
    s.commands.Dispatch(1, 1, 1);
    // Texels to a buffer, a copy of the same size, and one that is enlarged.
    BufferTextureCopyRegion part;
    part.SetDefault();
    part.EditTextureCopyRegion().SetOffsetU(3);
    part.EditTextureCopyRegion().SetWidth(4);
    part.EditTextureCopyRegion().SetHeight(4);
    s.commands.CopyImageToBuffer(back, &image->texture, part);
    TextureCopyRegion all, corner;
    all.SetDefault();
    all.SetWidth(16);
    all.SetHeight(16);
    TextureSubresource first;
    first.SetDefault();
    s.commands.CopyImage(&target->texture, first, 40, 8, 0, &image->texture, all);
    corner.SetDefault();
    corner.SetOffsetV(32);
    corner.SetWidth(32);
    corner.SetHeight(32);
    s.commands.BlitImage(&target->texture, corner, &image->texture, all, 0);
    s.Run();
    const uint32_t* cells = static_cast<const uint32_t*>(results->Map());
    CHECK(cells[0] == 5 * 64, "%u invocations, not 320", cells[0]);
    CHECK(cells[1 + 5 * 16 + 9] == 905, "cell is %u, not 905", cells[1 + 5 * 16 + 9]);
    const uint8_t* texels = static_cast<const uint8_t*>(back->Map());
    CHECK(Near(texels + 4, 255, 128, 4, 255), "copied texel: %d %d %d %d", texels[4], texels[5], texels[6], texels[7]);
    Bytes picture = s.Read(target, 4);
    ExpectAt(picture, 64, 43, 9, 255, 128, 3, 255, "copy");
    ExpectAt(picture, 64, 21, 40, 255, 128, 10, 255, "enlarged copy");
    ExpectAt(picture, 64, 60, 60, 0, 0, 0, 0, "not copied to");

    SwapChainInfo info;
    info.SetDefault();
    info.SetWidth(64);
    info.SetHeight(48);
    info.SetBufferCount(2);
    SwapChain chain;
    const size_t size = SwapChain::CalculateScanBufferSize(&s.device, info);
    const ptrdiff_t offset = s.invisible->Allocate(size, SwapChain::CalculateScanBufferAlignment(&s.device, info));
    chain.Initialize(&s.device, info, &s.invisible->pool, offset, size);
    ColorTargetView* views[2];
    chain.GetScanBufferViews(views, 2);
    nvnWindowSetCrop(chain.GetNvnWindow(), 0, 0, 40, 30);
    Semaphore semaphore;
    for (int frame = 0; frame < 3; frame++) {
        int index = -1;
        chain.AcquireNextScanBufferIndex(&index, &semaphore, &s.fence);
        CHECK(index == frame % 2, "scan buffer %d", index);
        s.Begin();
        s.commands.ClearColor(views[index], 0, frame * 0.5f, 1, 1, nullptr);
        // Rows 0 to 9 red: the bottom of the screen.
        const ColorTargetView* view = views[index];
        const float red[4] = {1, 0, 0, 1};
        s.commands.SetRenderTargets(1, &view, nullptr);
        s.SetViewport(0, 0, 64, 10);
        nvnCommandBufferClearColor(s.commands.GetNvnCommandBuffer(), 0, red, 15);
        s.Run();
        s.queue.Present(&chain, 1);
        pce::gfx::Picture screen;
        CHECK(pce::gfx::CaptureScreen(&screen), "no picture");
        CHECK(screen.width == 40 && screen.height == 30, "the crop is %dx%d", screen.width, screen.height);
        CHECK(Near(&screen.pixels[400], 0, std::min(frame * 128, 255), 255, 255), "presented colour %d", screen.pixels[401]);
        CHECK(Near(&screen.pixels[19 * 160], 0, std::min(frame * 128, 255), 255, 255), "row 19 of the screen");
        CHECK(Near(&screen.pixels[20 * 160], 255, 0, 0, 255), "row 0 is not at the bottom of the screen");
    }
    s.queue.Sync();
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    Screen* s = new Screen;
    const auto* color = MakeShader(color_vert, color_frag);
    const auto* uniform = MakeShader(color_vert, uniform_frag);
    const auto* sampled = MakeShader(texture_vert, texture_frag);
    const auto* sampledArray = MakeShader(texture_vert, array_frag);
    const auto* compute = MakeComputeShader(work_comp);
    TestTriangle(*s, color);
    TestTextures(*s, sampled, sampledArray);
    TestStates(*s, color);
    TestMemory(*s, uniform, color);
    TestComputeAndCopies(*s, compute);
    return Finish();
}
