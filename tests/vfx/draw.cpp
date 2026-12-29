// Draws effects off screen into PNG files: draw FILE[:SET[:FRAME]]... [--out FOLDER] [--sheet N] [--zoom Z]
// [--damage N: draws N damaged copies of each FILE instead, some with a full heap, without pictures] [--move RADIUS: the set goes round in a circle] [--textures]
// Without a set: every set of the file, N to a picture. The validation layer's errors count as failures.

#include <algorithm>
#include <random>

#include "../gfx/common.h"
#undef CHECK
#include "./common.h"

#include "vfx/draw.h"
#include "vfx/graphics.h"

using namespace nn::vfx;
namespace vfx = nn::vfx;

namespace {

Screen* s_Screen;

bool RegisterView(DescriptorSlot* slot, const TextureView& view, void*) {
    s_Screen->textures.BeginUpdate();
    s_Screen->textures.SetTextureView(s_Screen->nextTexture, &view);
    s_Screen->textures.EndUpdate();
    s_Screen->textures.GetDescriptorSlot(slot, s_Screen->nextTexture++);
    return true;
}
void UnregisterView(DescriptorSlot*, const TextureView&, void*) {}
bool RegisterSampler(DescriptorSlot* slot, const Sampler& sampler, void*) {
    ::gfx::pfnc_nvnSamplerPoolRegisterSampler(s_Screen->samplers.ToData()->pNvnPool, s_Screen->nextSampler,
                                              const_cast<Sampler&>(sampler).ToData()->pNvnSampler);
    s_Screen->samplers.GetDescriptorSlot(slot, s_Screen->nextSampler++);
    return true;
}

struct Box {
    float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
    void Add(const float* p, float r) {
        for (int i = 0; i < 3; i++) {
            low[i] = std::min(low[i], p[i] - r);
            high[i] = std::max(high[i], p[i] + r);
        }
    }
};

/** A camera in front of and a little above `centre`, looking at it, from a distance that shows `radius`. */
ViewParam MakeCamera(const float* centre, float radius) {
    // Never close: many effects are drawn up to 10 units nearer than they are.
    const float angle = 0.35f, distance = std::clamp(radius * 2.6f, 60.0f, 70.0f), nearZ = std::max(distance * 0.02f, 0.01f), farZ = distance * 200.0f;
    const float c = cosf(angle), s = sinf(angle);
    const float eye[3] = {centre[0], centre[1] + s * distance, centre[2] + c * distance};
    // Rows: where the world's axes point in the view.
    const float axes[3][3] = {{1, 0, 0}, {0, c, s}, {0, -s, c}};
    float view[4][4] = {};
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            view[i][j] = axes[i][j];
            view[3][j] -= eye[i] * axes[i][j];
        }
    }
    const float f = 0.91f * distance / radius;
    float projection[4][4] = {};
    projection[0][0] = f;
    projection[1][1] = f;
    projection[2][2] = -farZ / (farZ - nearZ);
    projection[2][3] = -1.0f;
    projection[3][2] = -farZ * nearZ / (farZ - nearZ);
    nn::util::MatrixRowMajor4x3fType viewMatrix;
    nn::util::MatrixRowMajor4x4fType projectionMatrix;
    for (int i = 0; i < 4; i++) {
        viewMatrix._m.val[i] = vld1q_f32(view[i]);
        projectionMatrix._m.val[i] = vld1q_f32(projection[i]);
    }
    nn::util::Vector3fType eyeVector;
    eyeVector._v = float32x4_t{eye[0], eye[1], eye[2], 0.0f};
    ViewParam param;
    memset(static_cast<void*>(&param), 0, sizeof(param));
    param.Set(viewMatrix, projectionMatrix, eyeVector, nearZ, farZ);
    // Set orders the projection's elements wrongly for its product; the game does not use it (eft::Manager::setCamera).
    float columns[4][4];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            columns[i][j] = 0.0f;
            for (int k = 0; k < 4; k++) {
                columns[i][j] += (k == 3 ? view[j][3] + (j == 3) : view[j][k]) * projection[k][i];
            }
        }
        param.m_ViewProjMtxCol._m.val[i] = vld1q_f32(columns[i]);
    }
    return param;
}

template <typename Function>
void ForEachParticle(const Handle& handle, const Function& function) {
    if (handle.IsValid()) {
        vfx::detail::ForEachDrawn(*static_cast<const vfx::detail::EmitterSetWork*>(handle.GetEmitterSet()), function);
    }
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::string out = "local/vfx", only;
    int columns = 6;
    float zoom = 1.0f, move = 0.0f;
    int damage = 0;
    bool textures = false;  // writes the files' textures too
    std::vector<std::string> wanted;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--out") {
            out = argv[++i];
        } else if (a == "--sheet") {
            columns = atoi(argv[++i]);
        } else if (a == "--damage") {
            damage = atoi(argv[++i]);
        } else if (a == "--zoom") {
            zoom = static_cast<float>(atof(argv[++i]));
        } else if (a == "--move") {
            move = static_cast<float>(atof(argv[++i]));
        } else if (a == "--textures") {
            textures = true;
        } else {
            wanted.push_back(a);
        }
    }
    const int Size = 256;
    Screen screen;
    s_Screen = &screen;
    CHECK(pce::gfx::UseShaderFolder("local/shaders"), "the shader folder");
    TestTexture* color = screen.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, Size * columns, Size * columns,
                                            GpuAccess_ColorBuffer | GpuAccess_Texture);
    TestTexture* depth = screen.MakeTexture(ImageFormat_D32_Float, Size * columns, Size * columns,
                                            GpuAccess_DepthStencil | GpuAccess_Texture);
    TestTexture* scene = screen.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 64, 64, GpuAccess_ColorBuffer | GpuAccess_Texture);
    TestTexture* sceneDepth = screen.MakeTexture(ImageFormat_R8_G8_B8_A8_Unorm, 64, 64, GpuAccess_ColorBuffer | GpuAccess_Texture);
    // The blocks and textures the game itself binds: a plain light, no shadows.
    std::vector<float> light(0x4000, 0.0f);
    float* env = light.data();
    env[0x00 / 4] = 0.3f; env[0x04 / 4] = -0.8f; env[0x08 / 4] = -0.5f;
    env[0x10 / 4] = env[0x14 / 4] = env[0x18 / 4] = 3.0f;
    env[0x90 / 4] = 1.0f;  // they divide by it
    env[0x160 / 4] = 0.3f; env[0x164 / 4] = -0.8f; env[0x168 / 4] = -0.5f;
    for (int i = 0; i < 4; i++) {
        env[0x170 / 4 + i] = 2.0f;
        env[0x180 / 4 + i] = 0.6f;
    }
    Buffer* environment = screen.MakeBuffer(light.data(), 0x10000, GpuAccess_ConstantBuffer);
    light.assign(light.size(), 0.0f);
    light[0x50 / 4] = 1.0f;
    Buffer* zeros = screen.MakeBuffer(light.data(), 0x10000, GpuAccess_ConstantBuffer);
    GpuAddress environmentAddress, zeroAddress;
    environment->GetGpuAddress(&environmentAddress);
    zeros->GetGpuAddress(&zeroAddress);

    TestHeap heap;
    {
        System system(MakeConfig(&heap, &screen.device));
        system.RegisterTextureViewToDescriptorPool(RegisterView, nullptr);
        system.RegisterSamplerToDescriptorPool(RegisterSampler, nullptr);
        for (size_t n = 0; damage > 0 && n < wanted.size(); n++) {
            const std::vector<unsigned char> bytes = ReadEffectFile(wanted[n]);
            std::mt19937 random(static_cast<unsigned>(n) + 1);
            // Most of a file is pictures; the parts that are read lie at the start of each section and binary file.
            std::vector<size_t> starts = {0};
            for (size_t i = 0; i + 4 < bytes.size(); i += 8) {
                for (const char* tag : {"GRTF", "GTNT", "G3PR", "G3NT", "PRIM", "GRSN", "GRSC", "BNTX", "BRTI", "FRES", "FMDL", "FVTX", "FSHP", "BNSH", "grsc"}) {
                    if (memcmp(&bytes[i], tag, 4) == 0) {
                        starts.push_back(i);
                    }
                }
            }
            for (int round = 0; round < damage; round++) {
                unsigned char* data = static_cast<unsigned char*>(_aligned_malloc(bytes.size(), 0x1000));
                memcpy(data, bytes.data(), bytes.size());
                // Every third is whole, but the heap is soon full.
                const bool isFull = round % 3 == 2;
                for (int k = isFull ? 0 : 1 + random() % 12; k > 0; k--) {
                    const size_t start = starts[random() % starts.size()];
                    const size_t at = std::min(start + random() % (random() % 4 ? 0x200 : 0x8000), bytes.size() - 4) & ~size_t(3);
                    const unsigned values[] = {0u, ~0u, 0x7fffffffu, static_cast<unsigned>(random()), 1u << random() % 32};
                    memcpy(data + at, &values[random() % 5], 4);
                }
                screen.nextTexture = 512;
                const int blocks = static_cast<int>(heap.blocks.size());
                printf("%s round %d\n", wanted[n].c_str(), round);
                if (isFull) {
                    heap.failsAfter = round == 2 ? random() % 12 : random() % 900;
                }
                system.EntryResource(&heap, data, 0, false, nullptr);
                system.GetResource(0)->RegisterTextureViewToDescriptorPool(RegisterView, nullptr);
                const vfx::detail::ResourceFile* resource = vfx::detail::GetWork(&system)->GetResource(0);
                const float centre[3] = {0, 0, 0};
                const ViewParam camera = MakeCamera(centre, 5.0f);
                for (int k = 0; k < 8 && resource->GetSetCount() > 0; k++) {
                    Handle handle;
                    system.CreateEmitterSetId(&handle, random() % resource->GetSetCount(), 0, 0, nullptr, false);
                    for (int frame = 0; frame < 10; frame++) {
                        system.BeginFrame();
                        system.Calculate(0, 1.0f, BufferSwapMode_Swap);
                    }
                    system.SetViewParam(0, &camera);
                    screen.Begin();
                    screen.SetTarget(color, depth);
                    screen.SetViewport(0, 0, Size, Size);
                    for (ShaderStage stage : {ShaderStage_Vertex, ShaderStage_Pixel}) {
                        for (int slot = 0; slot < 3; slot++) {
                            screen.commands.SetConstantBuffer(slot, stage, slot ? zeroAddress : environmentAddress, 0x10000);
                        }
                    }
                    system.Draw(0, &screen.commands, 0, ~0u, false, true, nullptr);
                    screen.Run();
                    if (handle.IsValid()) {
                        handle.GetEmitterSet()->Kill(true);
                    }
                }
                heap.failsAfter = -1;
                system.GetResource(0)->UnregisterTextureViewFromDescriptorPool(UnregisterView, nullptr);
                system.ClearResource(&heap, 0);
                CHECK(static_cast<int>(heap.blocks.size()) == blocks, "%d blocks are left", static_cast<int>(heap.blocks.size()) - blocks);
                _aligned_free(data);
            }
        }
        if (damage > 0) {
            wanted.clear();
        }
        for (const std::string& item : wanted) {
            const std::string file = item.substr(0, 3);
            std::string set = item.size() > 4 ? item.substr(4) : "";
            int frameOnly = -1;
            if (const size_t colon = set.find(':'); colon != std::string::npos) {
                frameOnly = atoi(set.c_str() + colon + 1);
                set.resize(colon);
            }
            std::vector<unsigned char> bytes = ReadEffectFile(file);
            unsigned char* data = static_cast<unsigned char*>(_aligned_malloc(bytes.size(), 0x1000));
            memcpy(data, bytes.data(), bytes.size());
            screen.nextTexture = 512;  // behind the test's own
            CHECK(system.EntryResource(&heap, data, 0, false, nullptr), "%s", file.c_str());
            system.GetResource(0)->RegisterTextureViewToDescriptorPool(RegisterView, nullptr);
            const vfx::detail::ResourceFile* resource = vfx::detail::GetWork(&system)->GetResource(0);
            // The jobs: a set and a frame for each cell.
            std::vector<std::pair<int, int>> jobs;
            for (int i = 0; i < resource->GetSetCount(); i++) {
                if (set.empty()) {
                    jobs.push_back({i, -1});
                } else if (set == resource->GetSet(i)->name) {
                    const int cells = frameOnly >= 0 ? 1 : columns * columns;
                    for (int k = 0; k < cells; k++) {
                        jobs.push_back({i, frameOnly >= 0 ? frameOnly : 1 + k * 4});
                    }
                }
            }
            const int perSheet = columns * columns;
            for (size_t first = 0; first < jobs.size(); first += perSheet) {
                const std::string path = out + "/" + file + (set.empty() ? "_" + std::to_string(first / perSheet) : "_" + set) + ".png";
                std::vector<int> counts;  // the particles in each cell
                for (size_t cell = first; cell < std::min(jobs.size(), first + perSheet); cell++) {
                    Handle handle;
                    // The first run finds the frame with the most particles, and the space they take.
                    int best = jobs[cell].second;
                    Box box;
                    for (int run = 0; run < 2; run++) {
                        system.CreateEmitterSetId(&handle, jobs[cell].first, 0, 0, nullptr, false);
                        int most = 0, firstFrame = 0;
                        const int frames = run ? best : best >= 0 && !set.empty() ? std::max(best, 1 + perSheet * 4) : 120;
                        for (int frame = 1; frame <= frames && handle.IsValid(); frame++) {
                            if (move != 0.0f) {
                                const float turn = frame * 0.05f;
                                nn::util::MatrixRowMajor4x3fType place;
                                // The translation is the fourth row.
                                place._m.val[0] = {1, 0, 0, 0};
                                place._m.val[1] = {0, 1, 0, 0};
                                place._m.val[2] = {0, 0, 1, 0};
                                place._m.val[3] = {move * sinf(turn), 0, move * cosf(turn), 0};
                                handle.GetEmitterSet()->SetMatrix(place);
                            }
                            system.BeginFrame();
                            system.Calculate(0, 1.0f, BufferSwapMode_Swap);
                            if (run || !handle.IsValid()) {
                                continue;
                            }
                            int count = 0;
                            ForEachParticle(handle, [&](const vfx::detail::EmitterWork& e) {
                                const vfx::detail::Particles& p = e.GetParticles();
                                count += p.count;
                                // How far the shape reaches from the particle.
                                float reach = 0.5f;
                                const vfx::detail::EmitterGraphics* own = e.GetFile().graphics;
                                if (own != nullptr && own->mesh != nullptr) {
                                    for (int i = 0; i < own->mesh->vertexCount; i++) {
                                        reach = std::max(reach, vfx::detail::Length(vfx::detail::ToVec3(own->mesh->vertices[i].position)));
                                    }
                                }
                                for (int i = 0; i < p.count; i += 1 + p.count / 64) {
                                    float position[3];
                                    const vfx::detail::Vec3 local = vfx::detail::ToVec3(p.position[i]);
                                    const vfx::detail::Vec3 world = e.GetMatrix().Transform(local);
                                    memcpy(position, &world, sizeof(position));
                                    const vfx::detail::Vec3 s = vfx::detail::GetParticleScale(e.GetData(), p.scale[i], p.random[i],
                                                                                    p.position[i].w, e.GetTime() - p.velocity[i].w);
                                    box.Add(position, std::min(std::max({fabsf(s.x), fabsf(s.y), fabsf(s.z)}) * reach, 2000.0f));
                                }
                            });
                            // The middle of the time with the most: many fade in from nothing.
                            if (jobs[cell].second < 0 && count > 0 && count >= most) {
                                firstFrame = count > most ? frame : firstFrame;
                                most = count;
                                best = (firstFrame + frame) / 2;
                            }
                        }
                        if (!run && handle.IsValid()) {
                            handle.GetEmitterSet()->Kill(true);
                        }
                    }
                    float centre[3] = {0, 0, 0}, radius = 0.1f;
                    for (int i = 0; i < 3 && box.low[i] <= box.high[i]; i++) {
                        centre[i] = (box.low[i] + box.high[i]) * 0.5f;
                        radius = std::max(radius, (box.high[i] - box.low[i]) * 0.55f);
                    }
                    int alive = 0;
                    ForEachParticle(handle, [&](const vfx::detail::EmitterWork& e) { alive += e.GetParticles().count; });
                    counts.push_back(alive);
                    const ViewParam camera = MakeCamera(centre, radius / zoom);
                    system.SetViewParam(0, &camera);

                    screen.Begin();
                    if (cell == first) {
                        screen.commands.ClearColor(&color->color, 0.25f, 0.3f, 0.4f, 1.0f, nullptr);
                        screen.commands.ClearColor(&scene->color, 0.5f, 0.6f, 0.8f, 1.0f, nullptr);
                        screen.commands.ClearColor(&sceneDepth->color, 0.9999f, 0.9f, 0.9f, 1.0f, nullptr);  // nothing in the way
                        screen.commands.ClearDepthStencil(&depth->depth, 1.0f, 0, DepthStencilClearMode_DepthStencil, nullptr);
                    }
                    screen.SetTarget(color, depth);
                    const int at = static_cast<int>(cell - first);
                    screen.SetViewport(at % columns * Size, (columns - 1 - at / columns) * Size, Size, Size);
                    for (ShaderStage stage : {ShaderStage_Vertex, ShaderStage_Pixel}) {
                        screen.commands.SetConstantBuffer(0, stage, environmentAddress, 0x10000);
                        screen.commands.SetConstantBuffer(1, stage, zeroAddress, 0x10000);
                        screen.commands.SetConstantBuffer(2, stage, zeroAddress, 0x10000);
                    }
                    system.m_pProcessingFlags[0].m_CustomShaderUserParam = scene->slot.GetIndex();
                    system.m_pProcessingFlags[0].m_CustomActionUserParam = sceneDepth->slot.GetIndex();
                    system.Draw(0, &screen.commands, 0, ~0u, false, true, nullptr);
                    screen.Run();
                    if (handle.IsValid()) {
                        handle.GetEmitterSet()->Kill(true);
                    }
                }
                pce::gfx::Picture picture;
                CHECK(pce::gfx::CaptureTexture(color->texture.ToData()->pNvnTexture, 0, 0, &picture), "the picture");
                // The rows go upwards in what is drawn.
                const size_t row = picture.width * 4;
                for (int y = 0; y < picture.height / 2; y++) {
                    std::swap_ranges(&picture.pixels[y * row], &picture.pixels[y * row] + row, &picture.pixels[(picture.height - 1 - y) * row]);
                }
                for (size_t i = 3; i < picture.pixels.size(); i += 4) {
                    picture.pixels[i] = 255;
                }
                CHECK(pce::gfx::WritePng(path, picture), "%s", path.c_str());
                const vfx::detail::ResourceGraphics* graphics = resource->GetGraphics();
                for (int i = 0; textures && i < graphics->textureCount; i++) {
                    nn::gfx::ResTexture* texture = graphics->textureFile->GetResTexture(i);
                    pce::gfx::Picture one;
                    if (pce::gfx::CaptureTexture(texture->GetTexture()->ToData()->pNvnTexture, 0, 0, &one)) {
                        pce::gfx::WritePng(out + "/tex_" + file + "_" + texture->GetName() + ".png", one);
                    }
                }
                printf("%s:", path.c_str());
                for (size_t cell = first; cell < std::min(jobs.size(), first + perSheet) && set.empty(); cell++) {
                    printf(" %s=%d", resource->GetSet(jobs[cell].first)->name + 4, counts[cell - first]);
                }
                printf("\n");
            }
            system.GetResource(0)->UnregisterTextureViewFromDescriptorPool(UnregisterView, nullptr);
            system.ClearResource(&heap, 0);
            // The graphics layer lets go of the file's pool two frames later.
            for (int i = 0; i < 4; i++) {
                screen.Begin();
                screen.Run();
            }
        }
    }
    CHECK(heap.blocks.empty(), "%zu blocks left", heap.blocks.size());
    if (damage > 0) {
        // Damaged shaders have no translation; their draws are left out as they should be.
        pce::gfx::Shutdown();
        const unsigned long long errors = pce::gfx::GetStatistics().validationErrors;
        CHECK(errors == 0, "%llu validation errors", errors);
        printf(g_Failures == 0 ? "  all passed\n" : "  %d checks FAILED\n", g_Failures);
        return g_Failures != 0;
    }
    return Finish();
}
