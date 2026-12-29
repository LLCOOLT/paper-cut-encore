// Draws with the game's own shaders, translated by tools/shaders. Not one of the tests: it needs the owner's files.
// usage: tool_shaders all SHADERS STEP FILE.bfsha...     every STEP-th program of each file, with nothing bound
//        tool_shaders picture SHADERS OUT.png font.bfsha filter.bfsha final.bfsha FONT.bntx     a font's sheet, copied twice
#include <string>

#include "common.h"
#include "../../host/src/vulkan/renderer.h"
#include "../../sdk/src/g3d/layout.h"
#include "nn/g3d/g3d_ResShader.h"
#include "nn/gfx/gfx_ResTexture.h"

using nn::g3d::ResShaderFile;
using nn::g3d::ResShaderProgram;
using nn::g3d::ResShadingModel;

static void* ReadFile(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file == nullptr) {
        printf("no file %s\n", path);
        exit(1);
    }
    fseek(file, 0, SEEK_END);
    const size_t size = ftell(file);
    fseek(file, 0, SEEK_SET);
    void* memory = _aligned_malloc(size, 0x10000);
    fread(memory, 1, size, file);
    fclose(file);
    return memory;
}

/** The program for the first choice of every option. */
static ResShaderProgram* Program(Screen& s, const char* path, const char* model, int index = 0) {
    ResShaderFile* file = ResShaderFile::ResCast(ReadFile(path));
    ResShaderProgram* program = const_cast<ResShadingModel*>(static_cast<const nn::g3d::ResShaderArchive*>(file->GetResShaderArchive())->FindShadingModel(model))->GetShaderProgram(index);
    program->Update(&s.device);
    return program;
}

static int All(int argc, char** argv) {
    Screen& s = *new Screen;
    pce::gfx::UseShaderFolder(argv[2]);
    TestTexture* target = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 16, 16, GpuAccess_ColorBuffer | GpuAccess_Texture);
    TestTexture* depth = s.MakeTexture(ImageFormat_D24_Unorm_S8_Uint, 16, 16, GpuAccess_DepthStencil);
    const int step = atoi(argv[3]);
    for (int f = 4; f < argc; f++) {
        ResShaderFile* file = ResShaderFile::ResCast(ReadFile(argv[f]));
        CHECK(file != nullptr, "%s is no shader file", argv[f]);
        if (file == nullptr) {
            continue;
        }
        int programs = 0, drawn = 0, tessellated = 0;
        const uint64_t errors = pce::gfx::GetStatistics().validationErrors, skipped = pce::gfx::GetStatistics().skippedDraws;
        for (int m = 0; m < file->GetResShaderArchive()->GetShadingModelCount(); m++) {
            ResShadingModel* model = file->GetResShaderArchive()->GetShadingModel(m);
            const int count = reinterpret_cast<nn::g3d::layout::ShadingModelRes*>(model)->programCount;
            for (int i = 0; i < count; i++) {
                if (programs++ % step != 0) {
                    continue;
                }
                ResShaderProgram* program = model->GetShaderProgram(i);
                program->Update(&s.device);
                const auto* code = static_cast<const pce::vk::ShaderProgram*>(program->GetShader());
                if (code->stages[pce::vk::STAGE_DOMAIN].code != nullptr) {
                    tessellated++;
                    continue;
                }
                const uint64_t before = pce::gfx::GetStatistics().skippedDraws, wrong = pce::gfx::GetStatistics().validationErrors;
                s.Begin();
                if (code->stages[pce::vk::STAGE_COMPUTE].code != nullptr) {
                    program->Load(&s.commands);
                    s.commands.Dispatch(1, 1, 1);
                } else {
                    s.SetTarget(target, depth);
                    program->Load(&s.commands);
                    s.commands.Draw(PrimitiveTopology_TriangleList, 3, 0);
                }
                s.Run();
                drawn++;
                const pce::gfx::Statistics now = pce::gfx::GetStatistics();
                if (now.skippedDraws != before || now.validationErrors != wrong) {
                    printf("  %s model %d program %d: %s\n", argv[f], m, i, now.skippedDraws != before ? "left out" : "validation errors");
                }
            }
        }
        const pce::gfx::Statistics now = pce::gfx::GetStatistics();
        const char* name = strrchr(argv[f], '/');
        printf("%s: %d programs, %d tried, %d tessellated, %llu left out, %llu validation errors\n", name != nullptr ? name + 1 : argv[f],
               programs, drawn, tessellated, static_cast<unsigned long long>(now.skippedDraws - skipped),
               static_cast<unsigned long long>(now.validationErrors - errors));
    }
    return Finish();
}

static int DrawPicture(char** argv) {
    Screen& s = *new Screen;
    pce::gfx::UseShaderFolder(argv[2]);
    ResShaderProgram* font = Program(s, argv[4], "basic");
    ResShaderProgram* copy = Program(s, argv[5], "copy");
    ResShaderProgram* final = Program(s, argv[6], "final");
    ResTextureFile* textures = ResTextureFile::ResCast(ReadFile(argv[7]));
    textures->Initialize(&s.device);
    DescriptorSlot sheet;
    s.textures.SetTextureView(300, textures->GetResTexture(0)->GetTextureView());
    s.textures.GetDescriptorSlot(&sheet, 300);
    DescriptorSlot linear = s.MakeSampler(FilterMode_MinLinear_MagLinear_MipLinear);
    const int width = 1024, height = 512;
    TestTexture* scene = s.MakeTexture(ImageFormat_R16_G16_B16_A16_Float, width, height, GpuAccess_ColorBuffer | GpuAccess_Texture);
    TestTexture* second = s.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, width, height, GpuAccess_ColorBuffer | GpuAccess_Texture);

    // The constants as the font shader reads them: the pane's matrix (7), the scene's view (2, from 0) and projection
    // (2, from 9), and the material's colours (4 of the pixel stage). A 2D scene: the origin in the middle, y up.
    const float world[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    float view[16][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    view[9][0] = 2.0f / width;
    view[10][1] = 2.0f / height;
    view[11][3] = 0.5f;
    view[12][3] = 1;
    const float material[4][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}, {0.1f, 0.1f, 0.6f, 1}};
    const struct { const void* data; size_t size; int slot; ShaderStage stage; } blocks[] = {
        {world, sizeof(world), 7, ShaderStage_Vertex}, {view, sizeof(view), 2, ShaderStage_Vertex}, {material, sizeof(material), 4, ShaderStage_Pixel}};
    // Two sheets' corners the way the text pane writes them: v grows with y. The left one yellow, the right one white.
    std::vector<float> vertices;
    for (int i = 0; i < 2; i++) {
        const float x0 = i * 512.0f - 500, y0 = -244;
        const float corners[4][4] = {{x0, y0 + 488, 0, 0.5f}, {x0, y0, 0, 0}, {x0 + 488, y0 + 488, 0.5f, 0.5f}, {x0 + 488, y0, 0.5f, 0}};
        for (const float* c : corners) {
            const float vertex[18] = {c[0], c[1], 0, 1, 1, i == 0 ? 0.1f : 1, 1, 0, 0, 0, 1, c[2], c[3], 0};
            vertices.insert(vertices.end(), vertex, vertex + 14);
        }
    }
    Buffer* buffer = s.MakeBuffer(vertices.data(), vertices.size() * 4, GpuAccess_VertexBuffer);

    SwapChainInfo info;
    info.SetDefault();
    info.SetWidth(width);
    info.SetHeight(height);
    SwapChain chain;
    const size_t size = SwapChain::CalculateScanBufferSize(&s.device, info);
    chain.Initialize(&s.device, info, &s.invisible->pool,
                     s.invisible->Allocate(size, SwapChain::CalculateScanBufferAlignment(&s.device, info)), size);
    ColorTargetView* views[2];
    chain.GetScanBufferViews(views, 2);
    int index;
    Semaphore semaphore;
    chain.AcquireNextScanBufferIndex(&index, &semaphore, nullptr);

    s.Begin();
    s.commands.ClearColor(&scene->color, 0.3f, 0.05f, 0.1f, 1, nullptr);
    s.SetTarget(scene);
    s.SetBlend([](BlendTargetStateInfo& b) {
        b.SetBlendEnabled(true);
        b.SetSourceColorBlendFactor(BlendFactor_SourceAlpha);
        b.SetDestinationColorBlendFactor(BlendFactor_OneMinusSourceAlpha);
    });
    font->Load(&s.commands);
    for (const auto& block : blocks) {
        GpuAddress address;
        s.MakeBuffer(block.data, block.size, GpuAccess_ConstantBuffer)->GetGpuAddress(&address);
        s.commands.SetConstantBuffer(block.slot, block.stage, address, block.size);
    }
    s.commands.SetTextureAndSampler(1, ShaderStage_Pixel, sheet, linear);
    s.SetVertices(buffer, {3, 4, 4, 3});
    s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
    s.commands.Draw(PrimitiveTopology_TriangleStrip, 4, 4);
    // The scene through the "copy" pass, then through the "final" one into the scan buffer, with the game's states.
    auto pass = [&](ResShaderProgram* program, TestTexture* from) {
        nvnCommandBufferBarrier(s.commands.GetNvnCommandBuffer(), NVN_BARRIER_ORDER_PRIMITIVES_BIT | NVN_BARRIER_INVALIDATE_TEXTURE_BIT);
        s.SetRaster([](RasterizerStateInfo& r) { r.SetCullMode(CullMode_Back); });
        program->Load(&s.commands);
        s.commands.SetTextureAndSampler(0, ShaderStage_Pixel, from->slot, linear);
        nvnCommandBufferDrawArrays(s.commands.GetNvnCommandBuffer(), NVN_DRAW_PRIMITIVE_TRIANGLES, 0, 3);
    };
    s.SetTarget(second);
    pass(copy, scene);
    s.SetTarget(scene);
    const ColorTargetView* screen = views[index];
    s.commands.SetRenderTargets(1, &screen, nullptr);
    pass(final, second);
    s.commands.End();
    s.queue.ExecuteCommand(&s.commands, &s.fence);
    s.queue.Present(&chain, 1);
    s.fence.Sync(nn::TimeSpan::FromMilliSeconds(5000));
    pce::gfx::Picture picture;
    CHECK(pce::gfx::CaptureScreen(&picture), "no picture");
    CHECK(pce::gfx::WritePng(argv[3], picture), "cannot write %s", argv[3]);
    return Finish();
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 4 && strcmp(argv[1], "all") == 0) {
        return All(argc, argv);
    }
    if (argc == 8 && strcmp(argv[1], "picture") == 0) {
        return DrawPicture(argv);
    }
    printf("see the first lines of tool_shaders.cpp\n");
    return 2;
}
