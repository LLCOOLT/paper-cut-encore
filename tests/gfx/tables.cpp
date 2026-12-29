// Textures that a shader reaches by a handle in its constants, and integer vertex attributes.
#include "common.h"

static const float QUAD[] = {-1, 1, 0, 1, 0, 1, 0, 0, -1, -1, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, -1, 0, 1, 1, 0, 0, 0};

static void ExpectAt(const std::vector<uint8_t>& picture, int x, int y, int r, int g, int b, const char* what) {
    const uint8_t* p = &picture[(y * 32 + x) * 4];
    CHECK(abs(p[0] - r) <= 1 && abs(p[1] - g) <= 1 && abs(p[2] - b) <= 1, "%s at %d,%d: %d %d %d, not %d %d %d", what, x, y, p[0], p[1],
          p[2], r, g, b);
}

static TestTexture* Filled(Screen& s, int layers, const std::vector<uint32_t>& colors) {
    TestTexture* t = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 4, 4, GpuAccess_Texture, 1, layers);
    for (int layer = 0; layer < layers; layer++) {
        const std::vector<uint32_t> texels(16, colors[layer % colors.size()]);
        NVNcopyRegion region = {0, 0, layer, 4, 4, 1};
        nvnTextureWriteTexels(t->texture.ToData()->pNvnTexture, nullptr, &region, texels.data());
    }
    return t;
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    Screen& s = *new Screen;
    const auto* table = MakeShader(texture_vert, table_frag);
    const auto* integer = MakeShader(integer_vert, color_frag);
    const auto* plain = MakeShader(texture_vert, texture_frag);
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 32, 32, GpuAccess_ColorBuffer | GpuAccess_Texture | GpuAccess_Read);
    TestTexture* drawn = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 8, 8, GpuAccess_ColorBuffer | GpuAccess_Texture);
    TestTexture* red = Filled(s, 1, {0xff0000ff});
    TestTexture* cube = Filled(s, 6, {0xff00ff00});
    s.MakeView(cube, ImageFormat_R8_G8_B8_A8_Unorm, static_cast<ImageDimension>(3) /* cube */, 0, 1, 0, 6);
    TestTexture* array = Filled(s, 3, {0xff000000, 0xffff0000, 0xffffffff});
    DescriptorSlot sampler = s.MakeSampler(FilterMode_MinPoint_MagPoint_MipPoint);
    Buffer* quad = s.MakeBuffer(QUAD, sizeof(QUAD), GpuAccess_VertexBuffer);
    Buffer* constants = s.MakeBuffer(nullptr, 256, GpuAccess_ConstantBuffer);
    GpuAddress address;
    constants->GetGpuAddress(&address);
    auto handle = [&](TestTexture* t) {
        return static_cast<uint32_t>(nvnDeviceGetTextureHandle(s.device.ToNvnDevice(), static_cast<int>(t->slot.ToData()->value),
                                                               static_cast<int>(sampler.ToData()->value)));
    };
    auto draw = [&](TestTexture* a, TestTexture* b, TestTexture* c, TestTexture* d) {
        const uint32_t handles[16] = {handle(a), 0, 0, 0, handle(b), 1, 0, 0, handle(c), 2, 0, 0, handle(d), 0, 0, 0};
        memcpy(constants->Map(), handles, sizeof(handles));
        s.Begin();
        // Drawn into and read by its handle in the same command buffer.
        s.commands.ClearColor(&drawn->color, 1, 1, 0, 1, nullptr);
        nvnCommandBufferBarrier(s.commands.GetNvnCommandBuffer(), NVN_BARRIER_ORDER_FRAGMENTS_BIT | NVN_BARRIER_INVALIDATE_TEXTURE_BIT);
        s.SetTarget(target);
        s.commands.SetShader(table, 0x3f);
        s.commands.SetConstantBuffer(4, ShaderStage_Pixel, address, 256);
        s.SetVertices(quad, {4, 4});
        s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
        // A program without the tables, then one with them again.
        s.commands.SetShader(plain, 0x3f);
        s.commands.SetTextureAndSampler(3, ShaderStage_Pixel, red->slot, sampler);
        s.SetViewport(0, 0, 4, 4);
        s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
        s.commands.SetShader(table, 0x3f);
        s.SetViewport(4, 0, 4, 4);
        s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
        s.Run();
        return s.Read(target, 4);
    };
    printf("textures by handle\n");
    std::vector<uint8_t> picture = draw(red, cube, array, drawn);
    ExpectAt(picture, 10, 10, 255, 0, 0, "2D");
    ExpectAt(picture, 25, 10, 0, 255, 0, "cube");
    ExpectAt(picture, 10, 25, 0, 0, 255, "layer 1 of an array");
    ExpectAt(picture, 25, 25, 255, 255, 0, "render target");
    ExpectAt(picture, 4, 0, 255, 0, 0, "small copy, 2D");
    ExpectAt(picture, 7, 0, 0, 255, 0, "small copy, cube");

    // Another texture in the same slot, and one that is gone.
    TestTexture* white = Filled(s, 1, {0xffffffff});
    s.textures.SetTextureView(static_cast<int>(red->slot.ToData()->value), &white->view);
    drawn->texture.Finalize(&s.device);
    const uint32_t gone = handle(drawn);
    for (int frame = 0; frame < 4; frame++) {
        s.Begin();
        s.SetTarget(target);
        s.commands.SetShader(table, 0x3f);
        const uint32_t handles[16] = {handle(red), 0, 0, 0, handle(cube), 1, 0, 0, handle(array), 2, 0, 0, gone, 0, 0, 0};
        memcpy(constants->Map(), handles, sizeof(handles));
        s.commands.SetConstantBuffer(4, ShaderStage_Pixel, address, 256);
        s.SetVertices(quad, {4, 4});
        s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
        s.Run();
        picture = s.Read(target, 4);
        ExpectAt(picture, 10, 10, 255, 255, 255, "new texture in the slot");
        ExpectAt(picture, 25, 10, 0, 255, 0, "cube as before");
        ExpectAt(picture, 25, 25, 0, 0, 0, "destroyed texture");
    }

    printf("integer vertex attributes\n");
    struct Vertex { float position[4]; uint8_t index[4]; };
    const Vertex vertices[4] = {{{-1, 1, 0, 1}, {3, 0, 0, 200}}, {{-1, -1, 0, 1}, {3, 0, 0, 200}}, {{1, 1, 0, 1}, {3, 0, 0, 200}}, {{1, -1, 0, 1}, {3, 0, 0, 200}}};
    Buffer* buffer = s.MakeBuffer(vertices, sizeof(vertices), GpuAccess_VertexBuffer);
    VertexAttributeStateInfo attributes[2];
    for (int i = 0; i < 2; i++) {
        attributes[i].SetDefault();
        attributes[i].SetShaderSlot(i);
        attributes[i].SetBufferIndex(0);
        attributes[i].SetOffset(i * 16);
        attributes[i].SetFormat(i == 0 ? AttributeFormat_32_32_32_32_Float : static_cast<AttributeFormat>(0x0b03) /* four 8-bit integers */);
    }
    VertexBufferStateInfo stride;
    stride.SetDefault();
    stride.SetStride(sizeof(Vertex));
    VertexStateInfo info;
    info.SetDefault();
    info.SetVertexAttributeStateInfoArray(attributes, 2);
    info.SetVertexBufferStateInfoArray(&stride, 1);
    std::vector<uint64_t> memory(VertexState::GetRequiredMemorySize(info) / 8 + 1);
    VertexState state;
    state.SetMemory(memory.data(), memory.size() * 8);
    state.Initialize(&s.device, info, nullptr);
    s.Begin();
    s.SetTarget(target);
    s.commands.SetShader(integer, 0x3f);
    s.commands.SetVertexState(&state);
    buffer->GetGpuAddress(&address);
    s.commands.SetVertexBuffer(0, address, sizeof(Vertex), sizeof(vertices));
    s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
    s.Run();
    ExpectAt(s.Read(target, 4), 9, 9, 255, 255, 255, "integers");
    return Finish();
}
