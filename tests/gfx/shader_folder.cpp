// Shaders found through the files tools/shaders leaves: a folder made here with two modules, and a draw with them.
#include "common.h"

int main() {
    // Two "compiled" shaders; only their hashes matter.
    const uint8_t vertexCode[13] = {1, 2, 3}, pixelCode[24] = {4, 5, 6};
    FILE* modules = fopen("modules.bin", "wb");
    fwrite(color_vert, 1, sizeof(color_vert), modules);
    fwrite(color_frag, 1, sizeof(color_frag), modules);
    fclose(modules);
    FILE* units = fopen("units.tsv", "wb");
    fprintf(units, "aa\tvertex\tok\t13\t%zu\t0\t0.1\n", sizeof(color_vert));
    fprintf(units, "bb\tpixel\tok\t24\t%zu\t%zu\t0.1\n", sizeof(color_frag), sizeof(color_vert));
    fclose(units);
    const unsigned long long v = pce::gfx::HashShaderCode(vertexCode, 13), p = pce::gfx::HashShaderCode(pixelCode, 24);
    FILE* index = fopen("index.tsv", "wb");
    fprintf(index, "0\t%016llx\t%016llx\taa\n4\t%016llx\t0\tbb\n", v, p, p);
    fclose(index);

    Screen* s = new Screen;
    CHECK(!pce::gfx::UseShaderFolder("no such folder"), "a missing folder is reported");
    CHECK(pce::gfx::UseShaderFolder("."), "the folder is read");
    // A variation as it is in a shader container.
    struct Code { uint64_t reserved; const void *control, *code; uint32_t codeSize, controlSize; };
    const Code vertex = {0, nullptr, vertexCode, 13, 0}, pixel = {0, nullptr, pixelCode, 24, 0};
    struct { uint64_t reserved; const Code* stages[6]; } program = {0, {&vertex, nullptr, nullptr, nullptr, &pixel, nullptr}};
    const void* variation[8] = {nullptr, nullptr, &program};
    void* shader = pce::gfx::CreateShaderFromVariation(variation);

    TestTexture* target = s->MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 16, 16, GpuAccess_ColorBuffer | GpuAccess_Texture);
    const float quad[] = {-1, 1, 0, 1, 0, 1, 0, 1, -1, -1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, -1, 0, 1, 0, 1, 0, 1};
    Buffer* vertices = s->MakeBuffer(quad, sizeof(quad), GpuAccess_VertexBuffer);
    s->Begin();
    s->SetTarget(target);
    s->commands.SetShader(static_cast<const TShader<DefaultApi>*>(shader), 0x3f);
    s->SetVertices(vertices, {4, 4});
    s->commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
    s->Run();
    const std::vector<uint8_t> picture = s->Read(target, 4);
    CHECK(picture[1] == 255 && picture[0] == 0, "drawn with the folder's shaders");
    pce::gfx::DestroyShader(shader);
    return Finish();
}
