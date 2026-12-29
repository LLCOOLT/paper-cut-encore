// Writes the textures of .bntx files as PNG, through the graphics layer: the same way the game loads and samples them.
// usage: tool_bntx OUT_FOLDER FILE...   (.bntx or .bntx.zst; every level is checked against the file's own offsets)
//        tool_bntx --check FILE...      (only the checks, no graphics card)
#include "../../extern/zstd/lib/zstd.h"
#include "common.h"

static std::vector<uint8_t> Load(const char* path) {
    std::vector<uint8_t> data;
    if (FILE* file = fopen(path, "rb")) {
        fseek(file, 0, SEEK_END);
        data.resize(ftell(file));
        fseek(file, 0, SEEK_SET);
        data.resize(fread(data.data(), 1, data.size(), file));
        fclose(file);
    }
    if (data.size() > 4 && memcmp(data.data(), "\x28\xb5\x2f\xfd", 4) == 0) {
        std::vector<uint8_t> out(ZSTD_getFrameContentSize(data.data(), data.size()));
        size_t size = ZSTD_decompress(out.data(), out.size(), data.data(), data.size());
        out.resize(ZSTD_isError(size) ? 0 : size);
        return out;
    }
    return data;
}

int main(int count, char** arguments) {
    if (count < 3) {
        printf("usage: tool_bntx OUT_FOLDER|--check FILE...\n");
        return 1;
    }
    const bool onlyChecks = strcmp(arguments[1], "--check") == 0;
    Screen* s = onlyChecks ? nullptr : new Screen;
    const TShader<DefaultApi>* shader = MakeShader(texture_vert, texture_frag);
    const TShader<DefaultApi>* arrayShader = MakeShader(texture_vert, array_frag);
    int textures = 0;
    for (int f = 2; f < count; f++) {
        std::vector<uint8_t> data = Load(arguments[f]);
        uint8_t* memory = static_cast<uint8_t*>(_aligned_malloc(data.size() + 0x1000, 0x1000));
        memcpy(memory, data.data(), data.size());
        ResTextureFile* file = data.empty() ? nullptr : ResTextureFile::ResCast(memory);
        CHECK(file != nullptr, "%s is no texture file", arguments[f]);
        if (file == nullptr) {
            continue;
        }
        if (s != nullptr) {
            file->Initialize(&s->device);
        }
        std::string base = arguments[f];
        base = base.substr(base.find_last_of("/\\") + 1);
        for (int i = 0; i < file->GetTextureCount(); i++) {
            ResTexture* texture = file->GetResTexture(i);
            const TextureInfo& info = texture->GetTextureInfo();
            textures++;
            const size_t size = Texture::CalculateMipDataSize(nullptr, info);
            CHECK(size == texture->GetDataSize(), "%s %s: size 0x%zx, the file has 0x%x (format 0x%x, %dx%dx%d, %d levels, %d layers)",
                  base.c_str(), file->GetTextureName(i), size, texture->GetDataSize(), info.GetImageFormat(), info.GetWidth(),
                  info.GetHeight(), info.GetDepth(), info.GetMipCount(), info.GetArrayLength());
            if (s == nullptr) {
                continue;
            }
            // Drawn at its own size with the view's channels, the first level of the first layer.
            const int width = std::min(info.GetWidth(), 2048), height = std::min(info.GetHeight(), 2048);
            Pool pool(&s->device, MemoryPoolProperty_CpuInvisible | MemoryPoolProperty_Compressible, 32 << 20);
            TestTexture* target = s->MakeTexture(static_cast<ImageFormat>(0x0b06), width, height,
                                                 GpuAccess_ColorBuffer | GpuAccess_Texture, 1, 1, 1, &pool);
            const float quad[] = {-1, 1, 0, 1, 0, 1, 0, 0, -1, -1, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, -1, 0, 1, 1, 0, 0, 0};
            static Buffer* vertices = s->MakeBuffer(quad, sizeof(quad), GpuAccess_VertexBuffer);
            static DescriptorSlot sampler = s->MakeSampler(FilterMode_MinLinear_MagLinear_MipLinear);
            DescriptorSlot slot;
            s->textures.SetTextureView(300, texture->GetTextureView());
            s->textures.GetDescriptorSlot(&slot, 300);
            const bool isArray = info.GetArrayLength() > 1;
            s->Begin();
            s->SetTarget(target);
            s->commands.SetShader(isArray ? arrayShader : shader, 0x3f);
            s->commands.SetTextureAndSampler(isArray ? 0 : 3, ShaderStage_Pixel, slot, sampler);
            s->SetVertices(vertices, {4, 4});
            s->commands.Draw(PrimitiveTopology_TriangleStrip, 4, 0);
            s->Run();
            pce::gfx::Picture picture;
            CHECK(pce::gfx::CaptureTexture(target->texture.ToData()->pNvnTexture, 0, 0, &picture), "no picture");
            std::string name = file->GetTextureName(i);
            std::replace(name.begin(), name.end(), '/', '_');
            const std::string path = std::string(arguments[1]) + "/" + base.substr(0, base.find(".bntx")) + "." + name + ".png";
            CHECK(pce::gfx::WritePng(path, picture), "cannot write %s", path.c_str());
            printf("%s: format 0x%x, %dx%dx%d, %d levels, %d layers\n", path.c_str(), info.GetImageFormat(), info.GetWidth(),
                   info.GetHeight(), info.GetDepth(), info.GetMipCount(), info.GetArrayLength());
            target->texture.Finalize(&s->device);
            pool.pool.Finalize(&s->device);
            s->queue.Sync();
            _aligned_free(pool.memory);
        }
        if (s != nullptr) {
            file->Finalize(&s->device);
            s->queue.Sync();
        }
        _aligned_free(memory);
    }
    printf("%d textures\n", textures);
    if (s == nullptr) {
        printf("%d checks FAILED\n", g_Failures);
        return g_Failures != 0;
    }
    return Finish();
}
