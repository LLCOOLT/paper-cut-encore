// Drawing: hands each emitter's particles, blocks, textures and states to nn::gfx.
// The vertex shaders place the particles themselves; docs/EFFECTS.md, "Drawing", says what they are given.

#include "draw.h"
#include "pce/in_between.h"
#include "pce/pool_memory.h"

#include <float.h>

#include <algorithm>
#include <atomic>
#include <new>
#include <vector>

#include "graphics.h"
#include "nn/gfx/gfx_Sampler.h"

namespace eft {
void BindCustomShader(nn::vfx::RenderStateSetArg& arg);
}

namespace nn {
namespace vfx {
namespace detail {

namespace {

/** The GPU may still read what was written for the last two frames. */
const s32 FrameCount = 3;
const size_t BlockAlignment = 256;
const s32 MaxSamplers = 64, PathCallbackCount = 16;
const int AllStages = 0x1f;  // a program without tessellation has to take away the last one's
const s32 BlendTypeCount = 6;
const size_t StaticBlockSize = 0x750;

struct DynamicBlock {
    f32 color0[3], alpha0;
    f32 color1[3], alpha1;
    f32 time;
    s32 particleCount;
    f32 rate;
    f32 ageOffset;
    f32 fadeAlpha;
    f32 scale[3];
    Vec4 matrix[4];           // three rows, the last one unused
    Vec4 matrixNoScale[3];
};
static_assert(offsetof(DynamicBlock, matrix) == 0x40 && offsetof(DynamicBlock, matrixNoScale) == 0x80 &&
                  sizeof(DynamicBlock) == 0xb0, "DynamicBlock layout");

struct SamplerEntry {
    u8 wrap[3];
    u8 filter;
    f32 maxLod, lodBias;
    nn::gfx::Sampler sampler;
    nn::gfx::DescriptorSlot slot;
};

struct PathCallback {
    DrawPathFlag paths;
    DrawPathRenderStateSetCallback function;
};

struct EmitterBlend {
    nn::gfx::BlendState state;
    u64 memory[32];
};

}  // namespace

struct SystemGraphics : TemporaryBuffer {
    nn::gfx::Device* device;
    u8* memory;
    nn::gfx::MemoryPool pool;
    size_t frameSize;
    s32 frame;
    std::atomic<size_t> used;
    bool isReady;

    ViewParam view;
    PathCallback pathCallbacks[PathCallbackCount];
    RegisterSamplerSlot registerSampler;
    void* registerSamplerData;
    SamplerEntry samplers[MaxSamplers];
    s32 samplerCount;
    s32 colorSampler, depthSampler;

    EmitterBlend blends[BlendTypeCount + 1];  // the last: none
    nn::gfx::DepthStencilState depths[2][2][8];
    nn::gfx::RasterizerState rasters[3];
    Mesh square;
    nn::gfx::MemoryPool squarePool;
};

namespace {

/** What DrawSortBuffer will draw. Each thread that records commands has its own. */
struct SortRequest {
    const System* system;
    s32 group;
    DrawPathFlag paths;
};
thread_local std::vector<SortRequest> s_SortRequests;

nn::gfx::GpuAddress ToGpuAddress(const void* memory) {
    // sdk/src/gfx: an address of a pool is the CPU's (docs/GRAPHICS.md, "Memory pools and addresses").
    nn::gfx::GpuAddress address;
    address.ToData()->value = reinterpret_cast<u64>(memory);
    return address;
}

/** A sampler for a texture of an emitter: the index of one that is alike, or of a new one. */
s32 GetSampler(SystemGraphics* graphics, const u8* wrap, u8 filter, f32 maxLod, f32 lodBias) {
    maxLod = maxLod == maxLod ? Clamp(maxLod, 0.0f, 16.0f) : 16.0f;
    lodBias = lodBias == lodBias ? Clamp(lodBias, -16.0f, 16.0f) : 0.0f;
    for (s32 i = 0; i < graphics->samplerCount; i++) {
        const SamplerEntry& entry = graphics->samplers[i];
        if (memcmp(entry.wrap, wrap, 3) == 0 && entry.filter == filter && entry.maxLod == maxLod && entry.lodBias == lodBias) {
            return i;
        }
    }
    if (graphics->samplerCount == MaxSamplers || graphics->registerSampler == nullptr) {
        return graphics->samplerCount > 0 ? 0 : -1;
    }
    SamplerEntry* entry = &graphics->samplers[graphics->samplerCount];
    memcpy(entry->wrap, wrap, 3);
    entry->filter = filter;
    entry->maxLod = maxLod;
    entry->lodBias = lodBias;
    // The file's numbers: 0 mirrored, 1 repeated, 2 held at the edge. nn::gfx has the first two the other way round.
    const auto address = [](u8 value) { return static_cast<nn::gfx::TextureAddressMode>(value == 0 ? 1 : value == 1 ? 0 : 2); };
    nn::gfx::SamplerInfo info;
    info.SetDefault();
    info.SetAddressU(address(wrap[0]));
    info.SetAddressV(address(wrap[1]));
    info.SetAddressW(address(wrap[2]));
    info.SetFilterMode(filter == 0 ? nn::gfx::FilterMode_MinLinear_MagLinear_MipLinear
                                   : nn::gfx::FilterMode_MinPoint_MagPoint_MipPoint);
    const f32 lod[3] = {0.0f, maxLod, lodBias};
    memcpy(reinterpret_cast<u8*>(&info) + 8, lod, sizeof(lod));  // the three have no setters
    new (&entry->sampler) nn::gfx::Sampler();
    entry->sampler.Initialize(graphics->device, info);
    if (!graphics->registerSampler(&entry->slot, entry->sampler, graphics->registerSamplerData)) {
        entry->sampler.Finalize(graphics->device);
        return -1;
    }
    return graphics->samplerCount++;
}

void MakeStates(SystemGraphics* graphics) {
    using namespace nn::gfx;
    for (int i = 0; i <= BlendTypeCount; i++) {
        // Guesses but for 0 and 1: 2 subtracts; 3 and 4 brighten (a ripple, the rings of a lens flare); 5 is normal.
        BlendTargetStateInfo target;
        target.SetDefault();
        target.SetBlendEnabled(i != BlendTypeCount);
        target.SetSourceColorBlendFactor(BlendFactor_SourceAlpha);
        target.SetDestinationColorBlendFactor(i == 0 || i == 5 ? BlendFactor_OneMinusSourceAlpha : BlendFactor_One);
        target.SetColorBlendFunction(i == 2 ? BlendFunction_ReverseSubtract : BlendFunction_Add);
        target.SetSourceAlphaBlendFactor(i == 0 || i == 5 ? BlendFactor_One : BlendFactor_Zero);
        target.SetDestinationAlphaBlendFactor(i == 0 || i == 5 ? BlendFactor_OneMinusSourceAlpha : BlendFactor_One);
        target.SetAlphaBlendFunction(BlendFunction_Add);
        target.SetChannelMask(ChannelMask_All);
        BlendStateInfo info;
        info.SetDefault();
        info.SetBlendTargetStateInfoArray(&target, 1);
        EmitterBlend& blend = graphics->blends[i];
        blend.state.SetMemory(blend.memory, sizeof(blend.memory));
        blend.state.Initialize(graphics->device, info);
    }
    for (int i = 0; i < 32; i++) {
        DepthStencilStateInfo info;
        info.SetDefault();
        info.SetDepthTestEnabled((i & 16) != 0);
        info.SetDepthWriteEnabled((i & 8) != 0);
        info.SetDepthComparisonFunction(static_cast<ComparisonFunction>(i & 7));
        graphics->depths[i >> 4][i >> 3 & 1][i & 7].Initialize(graphics->device, info);
    }
    static const CullMode Culled[3] = {CullMode_None, CullMode_Back, CullMode_Front};  // guess: 1 shows the front
    for (int i = 0; i < 3; i++) {
        RasterizerStateInfo info;
        info.SetDefault();
        info.SetCullMode(Culled[i]);
        info.SetScissorEnabled(true);
        info.SetDepthClipEnabled(true);
        graphics->rasters[i].Initialize(graphics->device, info);
    }
}

/** The square for emitters without a mesh, with the corners in the order the shaders build theirs in. */
bool MakeSquare(Heap* heap, Mesh* mesh) {
    if (!AllocateMesh(heap, mesh, 4, 6)) {
        return false;
    }
    static const u32 Indices[6] = {0, 1, 2, 1, 3, 2};
    for (int i = 0; i < 4; i++) {
        const f32 x = i & 1 ? 0.5f : -0.5f, y = i & 2 ? 0.5f : -0.5f;
        mesh->vertices[i] = {{x, y, 0, 1}, {0, 0, 1, 0}, {1, 1, 1, 1}, {x + 0.5f, 0.5f - y, x + 0.5f, 0.5f - y}};
    }
    memcpy(mesh->indices, Indices, sizeof(Indices));
    return true;
}

/** What one Draw or DrawSortBuffer hands on. `arg` is what the game's callbacks see. */
struct DrawContext {
    SystemWork* work;
    SystemGraphics* graphics;
    nn::gfx::CommandBuffer* commands;
    nn::gfx::GpuAddress view;
    void* userParam;
    const ProcessingFlags* flags;
    DrawParameterArg arg;
};

bool BeginDraw(System* system, s32 processingIndex, nn::gfx::CommandBuffer* commands, void* userParam, DrawContext* out) {
    SystemWork* work = GetWork(system);
    SystemGraphics* graphics = work != nullptr ? work->m_Graphics : nullptr;
    if (graphics == nullptr || !graphics->isReady || commands == nullptr) {
        return false;
    }
    memset(static_cast<void*>(&out->arg), 0, sizeof(out->arg));
    out->work = work;
    out->graphics = graphics;
    out->commands = commands;
    out->userParam = userParam;
    out->flags = processingIndex >= 0 && processingIndex < system->m_ProcessingCount ? &system->m_pProcessingFlags[processingIndex]
                                                                                    : nullptr;
    out->arg.pTemporaryBuffer = graphics;
    void* view = graphics->Map(&out->view, sizeof(ViewParam));
    if (view == nullptr) {
        return false;
    }
    memcpy(view, &graphics->view, sizeof(ViewParam));
    pce::gfx::BytesName name;
    name.name = 0x76696577ull;
    pce::gfx::NameBytes(view, sizeof(ViewParam), name);
    return true;
}

/** Names bytes of this frame for the pictures between the game's: what is `part` of `owner` is the same thing in the next frame. */
void Name(const void* memory, size_t size, const void* owner, const void* file, uint32_t part, pce::gfx::BytesKind kind,
          uint32_t stride = 0, uint32_t idOffset = 0, uint32_t idBytes = 0) {
    if (!pce::gfx::WantsNames()) {
        return;
    }
    pce::gfx::BytesName name;
    name.name = (reinterpret_cast<uint64_t>(owner) * 0x9e3779b97f4a7c15ull ^ reinterpret_cast<uint64_t>(file)) * 0xff51afd7ed558ccdull + part;
    name.kind = kind;
    name.stride = stride;
    name.idOffset = idOffset;
    name.idBytes = idBytes;
    pce::gfx::NameBytes(memory, size, name);
}
/** The bits of what tells one particle from the others. */
uint32_t PartOf(const Vec4& random, uint32_t kind) {
    uint32_t bits[2];
    memcpy(bits, &random, sizeof(bits));
    return (bits[0] * 31 + bits[1]) * 4 + kind;
}

void BindBlock(const DrawContext& context, const DrawProgram& program, s32 slot, const nn::gfx::GpuAddress& address, size_t size) {
    static const nn::gfx::ShaderStage Stages[2] = {nn::gfx::ShaderStage_Vertex, nn::gfx::ShaderStage_Pixel};
    for (int i = 0; i < 2; i++) {
        if ((program.blocks[i] >> slot & 1) != 0) {
            context.commands->SetConstantBuffer(slot, Stages[i], address, size);
        }
    }
}

void BindTexture(const DrawContext& context, const DrawProgram& program, s32 slot, const nn::gfx::DescriptorSlot& texture,
                 s32 sampler) {
    static const nn::gfx::ShaderStage Stages[2] = {nn::gfx::ShaderStage_Vertex, nn::gfx::ShaderStage_Pixel};
    if (sampler < 0 || !texture.IsValid()) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        if ((program.textures[i] >> slot & 1) != 0) {
            context.commands->SetTextureAndSampler(slot, Stages[i], texture, context.graphics->samplers[sampler].slot);
        }
    }
}

/** The particles as the vertex shader reads them, in the order they are drawn in. */
bool WriteParticles(const DrawContext& context, const EmitterWork& emitter, nn::gfx::GpuAddress* address) {
    const Particles& p = emitter.GetParticles();
    ParticleVertex* out = static_cast<ParticleVertex*>(context.graphics->Map(address, p.count * sizeof(ParticleVertex)));
    if (out == nullptr) {
        return false;
    }
    static thread_local std::vector<std::pair<f32, s32>> order;
    const u8 sort = emitter.GetData().sortType;
    order.resize(p.count);
    for (s32 i = 0; i < p.count; i++) {
        // Guess: 0 the oldest first, 1 the newest first, 2 the farthest first.
        f32 key = 0.0f;
        if (sort == 1) {
            key = static_cast<f32>(-i);
        } else if (sort == 2) {
            const ViewParam& view = context.graphics->view;
            key = Dot(emitter.GetWorldPosition(i) - Vec3{view.m_EyePos.x, view.m_EyePos.y, view.m_EyePos.z},
                      {view.m_LookAt.x, view.m_LookAt.y, view.m_LookAt.z});
            key = key == key ? key : 0.0f;
        }
        order[i] = {key, i};
    }
    if (sort == 1 || sort == 2) {
        // The view's third axis points at the eye, so what is far away has the lowest value.
        std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    }
    for (s32 n = 0; n < p.count; n++) {
        const s32 i = order[n].second;
        out[n] = {p.position[i], p.velocity[i], p.difference[i], p.scale[i], p.random[i],
                  p.rotation[i], p.color[i], {p.matrix[0][i], p.matrix[1][i], p.matrix[2][i]}};
    }
    Name(out, p.count * sizeof(ParticleVertex), &emitter, emitter.GetFile().data, 0, pce::gfx::BYTES_VERTICES, sizeof(ParticleVertex),
         offsetof(ParticleVertex, random), sizeof(Vec4));
    return true;
}

void FillDynamicBlock(const EmitterWork& emitter, DynamicBlock* out) {
    const EmitterData& data = emitter.GetData();
    const EmitterCurves& curves = emitter.GetFile().curves;
    const EmitterSetWork& set = *static_cast<const EmitterSetWork*>(emitter.m_pEmitterSet);
    const f32 time = emitter.GetTime();
    f32 whole[4], setScale[4];
    memcpy(whole, &set.m_Color, sizeof(whole));
    vst1q_f32(setScale, set.m_Scale);
    const auto fill = [&](const Curve& colorCurve, const Curve& alphaCurve, const f32* color, f32 alpha, const Vec4& scale, f32* to) {
        const Vec3 base = colorCurve ? colorCurve.Get(time) : ToVec3(color);
        to[0] = base.x * scale.x * whole[0];
        to[1] = base.y * scale.y * whole[1];
        to[2] = base.z * scale.z * whole[2];
        to[3] = (alphaCurve ? alphaCurve.Get(time).x : alpha) * scale.w * whole[3];
    };
    DynamicBlock block = {};
    fill(curves.color0, curves.alpha0, data.color0, data.alpha0, set.m_ColorScale[0], block.color0);
    fill(curves.color1, curves.alpha1, data.color1, data.alpha1, set.m_ColorScale[1], block.color1);
    block.time = time;
    block.particleCount = emitter.GetParticles().count;
    block.rate = 1.0f;
    block.fadeAlpha = emitter.m_ScaleA;
    for (int i = 0; i < 3; i++) {
        block.scale[i] = setScale[i] * emitter.m_ScaleB;
    }
    const auto rows = [](const Matrix& m, Vec4* to) {
        to[0] = {m.axes[0].x, m.axes[1].x, m.axes[2].x, m.position.x};
        to[1] = {m.axes[0].y, m.axes[1].y, m.axes[2].y, m.position.y};
        to[2] = {m.axes[0].z, m.axes[1].z, m.axes[2].z, m.position.z};
    };
    rows(emitter.GetMatrix(), block.matrix);
    rows(WithoutScale(emitter.GetMatrix()), block.matrixNoScale);
    memcpy(out, &block, sizeof(block));
}

void SetStates(const DrawContext& context, const EmitterData& data) {
    SystemGraphics& graphics = *context.graphics;
    const int blend = data.blends == 0 ? BlendTypeCount : data.blendType < BlendTypeCount ? data.blendType : 0;
    context.commands->SetBlendState(&graphics.blends[blend].state);
    context.commands->SetDepthStencilState(&graphics.depths[data.testsDepth != 0][data.writesDepth != 0][data.depthFunction & 7]);
    context.commands->SetRasterizerState(&graphics.rasters[data.cullType < 3 ? data.cullType : 0]);
}

struct StripeBlock {
    Vec4 random;
    f32 alpha[2];   // at the first and the last point
    f32 width[2];
    Vec4 color0;    // with the particle's alpha
    Vec4 color1;
    f32 age, pointCount;
    f32 isTurned;   // guess: 0, the stripe is flat towards the camera or its axis
    f32 life;
};
static_assert(sizeof(StripeBlock) == 0x50, "StripeBlock layout");

/** Draws one stripe through `count` points; `getPoint` gives them, the newest first. */
template <typename Function>
void DrawStripe(const DrawContext& context, const DrawProgram& program, StripeBlock block, s32 count, bool isTrail,
                const Vec3& axis, f32 side, const Function& getPoint) {
    if (count < 2) {
        return;
    }
    nn::gfx::GpuAddress vertexAddress, blockAddress;
    const size_t bytes = count * 2 * sizeof(StripeVertex);
    StripeVertex* vertices = static_cast<StripeVertex*>(context.graphics->Map(&vertexAddress, bytes));
    void* blockMemory = vertices != nullptr ? context.graphics->Map(&blockAddress, sizeof(StripeBlock)) : nullptr;
    if (blockMemory == nullptr) {
        return;
    }
    block.pointCount = static_cast<f32>(count);
    memcpy(blockMemory, &block, sizeof(block));
    Vec3 direction = {0, 1, 0};  // where points fall together the last one goes on
    for (s32 i = 0; i < count; i++) {
        const Vec3 along = getPoint(std::max(i - 1, 0)) - getPoint(std::min(i + 1, count - 1));
        const f32 length = Length(along);
        direction = length > 1.0e-6f && length < FLT_MAX ? along * (1.0f / length) : direction;
        const Vec3 point = getPoint(i);
        const f32 number = static_cast<f32>(i), v = number / static_cast<f32>(count - 1);
        for (int k = 0; k < 2; k++) {
            StripeVertex vertex;
            vertex.position = {point.x, point.y, point.z, k ? side : -side};
            vertex.direction = {direction.x, direction.y, direction.z, isTrail ? number : v};
            vertex.outer = {direction.x, direction.y, direction.z, number};
            vertex.texCoord = {v, v, 0.0f, 0.0f};
            vertex.axis = {axis.x, axis.y, axis.z, 0.0f};
            memcpy(&vertices[i * 2 + k], &vertex, sizeof(vertex));
        }
    }
    Name(vertices, bytes, context.arg.pTemporaryBuffer, &program, PartOf(block.random, 2), pce::gfx::BYTES_VERTICES);
    Name(blockMemory, sizeof(StripeBlock), context.arg.pTemporaryBuffer, &program, PartOf(block.random, 3), pce::gfx::BYTES_NUMBERS);
    BindBlock(context, program, BlockSlot_Stripe, blockAddress, sizeof(StripeBlock));
    context.commands->SetVertexBuffer(0, vertexAddress, sizeof(StripeVertex), bytes);
    context.commands->Draw(nn::gfx::PrimitiveTopology_TriangleStrip, count * 2, 0);
}

/** Colours, random numbers and age of particle `i`, for the stripe it stands for. */
StripeBlock MakeStripeBlock(const EmitterWork& emitter, s32 i, f32* scale) {
    const Particles& p = emitter.GetParticles();
    const EmitterData& data = emitter.GetData();
    StripeBlock block = {};
    block.random = p.random[i];
    block.age = std::max(emitter.GetTime() - p.velocity[i].w, 0.0f);
    block.life = p.position[i].w;
    block.color0 = GetParticleColor(data, p.random[i], {1, 1, 1}, 1.0f, block.life, block.age);
    const f32 part = block.life > 0.0f ? block.age / block.life : 0.0f;
    const Vec3 color1 = GetKeyColor(data.color1Keys, data.color1KeyCount, data.color1Type, block.random.x, part) * data.colorScale;
    block.color1 = {color1.x, color1.y, color1.z, 1.0f};
    f32 setScale[4];
    vst1q_f32(setScale, emitter.m_pEmitterSet->m_Scale);
    *scale = GetParticleScale(data, p.scale[i], p.random[i], block.life, block.age).x * setScale[0] * emitter.m_ScaleB;
    return block;
}

void DrawStripes(const DrawContext& context, const DrawProgram& program, const EmitterWork& emitter) {
    const EmitterFile& file = emitter.GetFile();
    const Particles& p = emitter.GetParticles();
    const Matrix axes = WithoutScale(emitter.GetMatrix());
    f32 scale;
    if (file.data->stripeType == StripeType_Trail && p.trail != nullptr) {
        const TrailData& data = *static_cast<const TrailData*>(file.stripe);
        for (s32 i = 0; i < p.count; i++) {
            StripeBlock block = MakeStripeBlock(emitter, i, &scale);
            block.alpha[0] = data.alphaStart;
            block.alpha[1] = data.alphaEnd;
            block.width[0] = data.widthStart * scale;
            block.width[1] = data.widthEnd * scale;
            const Vec3* points = p.trail + i * emitter.GetTrailLength();
            // Guess: 1 is the emitter's z axis (tapes show their face), 2 its y axis (the wakes of ships lie flat).
            DrawStripe(context, program, block, p.trailCount[i], true, axes.axes[data.axisType == 1 ? 2 : 1], 1.0f,
                       [&](s32 n) { return points[n]; });
        }
    } else if (file.data->stripeType == StripeType_Connection && file.stripeSize >= sizeof(ConnectionData)) {
        const ConnectionData& data = *static_cast<const ConnectionData*>(file.stripe);
        StripeBlock block = MakeStripeBlock(emitter, p.count - 1, &scale);
        block.alpha[0] = data.alphaStart;
        block.alpha[1] = data.alphaEnd;
        DrawStripe(context, program, block, p.count, false, axes.axes[1], data.width * scale,
                   [&](s32 n) { return emitter.GetWorldPosition(p.count - 1 - n); });
    }
}

void DrawEmitter(DrawContext* context, const EmitterWork& emitter) {
    const EmitterFile& file = emitter.GetFile();
    const EmitterData& data = *file.data;
    const EmitterGraphics* own = file.graphics;
    if (own == nullptr || own->program == nullptr || own->program->shader == nullptr) {
        return;
    }
    const DrawProgram& program = *own->program;
    SystemGraphics& graphics = *context->graphics;
    nn::gfx::GpuAddress particles, dynamic;
    DynamicBlock* block = static_cast<DynamicBlock*>(graphics.Map(&dynamic, sizeof(DynamicBlock)));
    if (block == nullptr || (!program.isForStripes && !WriteParticles(*context, emitter, &particles))) {
        return;
    }
    FillDynamicBlock(emitter, block);
    Name(block, sizeof(DynamicBlock), &emitter, file.data, 1, pce::gfx::BYTES_NUMBERS);

    SetStates(*context, data);
    BindBlock(*context, program, BlockSlot_View, context->view, sizeof(ViewParam));
    BindBlock(*context, program, BlockSlot_Static, ToGpuAddress(file.data), StaticBlockSize);
    BindBlock(*context, program, BlockSlot_Dynamic, dynamic, sizeof(DynamicBlock));
    for (int i = 0; i < 3; i++) {
        if (own->textures[i].texture != nullptr) {
            BindTexture(*context, program, i, *own->textures[i].texture, own->textures[i].sampler);
        }
    }
    if (context->flags != nullptr) {
        nn::gfx::DescriptorSlot color, depth;
        color.ToData()->value = static_cast<u64>(context->flags->m_CustomShaderUserParam);
        depth.ToData()->value = static_cast<u64>(context->flags->m_CustomActionUserParam);
        BindTexture(*context, program, TextureSlot_SceneColor, color, graphics.colorSampler);
        BindTexture(*context, program, TextureSlot_SceneDepth, depth, graphics.depthSampler);
    }

    // The game's callbacks come last: they replace states and add blocks.
    RenderStateSetArg arg = {};
    arg.pCommandBuffer = context->commands;
    arg.pEmitter = const_cast<EmitterWork*>(&emitter);
    arg.pUserParam = context->userParam;
    arg.pad_20 = const_cast<DrawProgram*>(&program);  // for GetShader
    arg.pDrawParameterArg = &context->arg;
    const System* system = context->work->GetSystem();
    const s32 custom = data.customShader > 0 && data.customShader < 8 ? 8 + data.customShader : -1;
    bool isBound = false;
    if (custom >= 0 && system->m_IsCallbackSet[custom]) {
        const auto callback = reinterpret_cast<RenderStateSetCallback>(system->m_CallbackSets[custom].m_RenderStateSetOrCustomField);
        if (callback != nullptr) {
            if (!callback(arg)) {
                return;
            }
            isBound = true;
        }
    }
    if (!isBound) {
        eft::BindCustomShader(arg);
    }
    const u32 path = static_cast<u32>(emitter.m_DrawViewFlag);
    for (const PathCallback& callback : graphics.pathCallbacks) {
        if (callback.function != nullptr && path < 32 && (callback.paths >> path & 1) != 0) {
            callback.function(arg);
        }
    }

    const Mesh& mesh = own->mesh != nullptr ? *own->mesh : graphics.square;
    context->commands->SetShader(static_cast<const nn::gfx::TShader<nn::gfx::DefaultApi>*>(program.shader), AllStages);
    context->commands->SetVertexState(&program.vertexState);
    if (program.isForStripes) {
        DrawStripes(*context, program, emitter);
        return;
    }
    context->commands->SetVertexBuffer(0, ToGpuAddress(mesh.vertices), sizeof(MeshVertex), mesh.vertexCount * sizeof(MeshVertex));
    context->commands->SetVertexBuffer(1, particles, sizeof(ParticleVertex),
                                       emitter.GetParticles().count * sizeof(ParticleVertex));
    context->commands->DrawIndexed(nn::gfx::PrimitiveTopology_TriangleList, nn::gfx::IndexFormat_Uint32,
                                   ToGpuAddress(mesh.indices), mesh.indexCount, 0, emitter.GetParticles().count, 0);
}

/** Calls `function` for the group's emitters whose draw path is one of `paths`. */
template <typename Function>
void ForEachInPaths(const SystemWork& work, s32 group, DrawPathFlag paths, const Function& function) {
    for (s32 i = 0; i < work.GetSetCount(); i++) {
        const EmitterSetWork& set = *work.GetSet(i);
        if (!set.m_IsUsed || !set.m_IsDraw || set.GetGroup() != group) {
            continue;
        }
        ForEachDrawn(set, [&](const EmitterWork& emitter) {
            const u32 path = static_cast<u32>(emitter.m_DrawViewFlag);
            if (path < 32 && (paths >> path & 1) != 0) {
                function(emitter);
            }
        });
    }
}

}  // namespace

SystemGraphics* CreateSystemGraphics(SystemWork* work) {
    if (work->m_Device == nullptr) {
        return nullptr;
    }
    void* memory = Allocate<SystemGraphics>(work->m_SystemHeap, 1);
    if (memory == nullptr) {
        return nullptr;
    }
    SystemGraphics* graphics = new (memory) SystemGraphics();
    graphics->device = work->m_Device;
    graphics->colorSampler = graphics->depthSampler = -1;
    graphics->frameSize = (std::max<size_t>(work->m_GpuBufferSize, GpuPage) + GpuPage - 1) / GpuPage * GpuPage;
    graphics->memory = static_cast<u8*>(pce::gfx::TakePoolMemory(graphics->frameSize * FrameCount, GpuPage));
    if (graphics->memory == nullptr) {
        graphics->memory = Allocate<u8>(work->m_SystemHeap, graphics->frameSize * FrameCount, GpuPage);
    }
    if (graphics->memory == nullptr || !MakeSquare(work->m_SystemHeap, &graphics->square)) {
        if (graphics->memory != nullptr && !pce::gfx::IsPoolMemory(graphics->memory)) {
            work->m_SystemHeap->Free(graphics->memory);
        }
        work->m_SystemHeap->Free(graphics);
        return nullptr;
    }
    InitializePool(&graphics->pool, graphics->device, graphics->memory, graphics->frameSize * FrameCount);
    InitializePool(&graphics->squarePool, graphics->device, graphics->square.vertices, GetMeshBytes(4, 6));
    MakeStates(graphics);
    graphics->isReady = true;
    return graphics;
}

void DestroySystemGraphics(SystemWork* work, SystemGraphics* graphics) {
    for (EmitterBlend& blend : graphics->blends) {
        blend.state.Finalize(graphics->device);
    }
    for (auto& tests : graphics->depths) {
        for (auto& writes : tests) {
            for (nn::gfx::DepthStencilState& state : writes) {
                state.Finalize(graphics->device);
            }
        }
    }
    for (nn::gfx::RasterizerState& state : graphics->rasters) {
        state.Finalize(graphics->device);
    }
    for (s32 i = 0; i < graphics->samplerCount; i++) {
        graphics->samplers[i].sampler.Finalize(graphics->device);
    }
    const bool isDrivers = pce::gfx::IsPoolMemory(graphics->memory);
    graphics->pool.Finalize(graphics->device);
    graphics->squarePool.Finalize(graphics->device);
    work->m_SystemHeap->Free(graphics->square.vertices);
    if (!isDrivers) {
        work->m_SystemHeap->Free(graphics->memory);
    }
    work->m_SystemHeap->Free(graphics);
}

void BeginGraphicsFrame(SystemWork* work) {
    if (SystemGraphics* graphics = work->m_Graphics) {
        graphics->frame = (graphics->frame + 1) % FrameCount;
        graphics->used = 0;
    }
}

void PrepareSamplers(SystemWork* work, const ResourceFile& resource) {
    SystemGraphics* graphics = work->m_Graphics;
    if (graphics == nullptr) {
        return;
    }
    for (s32 i = 0; i < resource.GetEmitterCount(); i++) {
        const EmitterFile& emitter = resource.GetEmitters()[i];
        for (int k = 0; k < 3 && emitter.graphics != nullptr; k++) {
            if (emitter.graphics->textures[k].texture != nullptr) {
                const TextureData& texture = emitter.data->textures[k];
                emitter.graphics->textures[k].sampler =
                    GetSampler(graphics, &texture.wrapU, texture.filter, texture.maxLod, texture.lodBias);
            }
        }
    }
}

bool UsesSceneColor(const EmitterFile& file) {
    const DrawProgram* program = file.graphics != nullptr ? file.graphics->program : nullptr;
    return program != nullptr && ((program->textures[0] | program->textures[1]) >> TextureSlot_SceneColor & 1) != 0;
}
bool UsesSceneDepth(const EmitterFile& file) {
    const DrawProgram* program = file.graphics != nullptr ? file.graphics->program : nullptr;
    return program != nullptr && ((program->textures[0] | program->textures[1]) >> TextureSlot_SceneDepth & 1) != 0;
}

void* TemporaryBuffer::Map(nn::gfx::GpuAddress* pOutAddress, size_t size) {
    SystemGraphics* graphics = static_cast<SystemGraphics*>(this);
    if (size == 0 || size > graphics->frameSize) {
        return nullptr;
    }
    const size_t bytes = (size + BlockAlignment - 1) / BlockAlignment * BlockAlignment;
    // Several threads may record commands at once.
    size_t at = graphics->used.load();
    do {
        if (bytes > graphics->frameSize - at) {
            return nullptr;
        }
    } while (!graphics->used.compare_exchange_weak(at, at + bytes));
    u8* memory = graphics->memory + graphics->frame * graphics->frameSize + at;
    *pOutAddress = ToGpuAddress(memory);
    return memory;
}

bool Shader::BindCustomUniformBlock(nn::gfx::CommandBuffer* pCommandBuffer, u32 id, const nn::gfx::GpuAddress* address,
                                    size_t size) {
    // A Shader is only ever a DrawProgram (GetShader).
    const DrawProgram& program = *reinterpret_cast<const DrawProgram*>(this);
    const u32 slot = BlockSlot_CustomFirst + id;
    if (id >= 8 || address == nullptr || ((program.blocks[0] | program.blocks[1]) >> slot & 1) == 0) {
        return false;
    }
    DrawContext context = {};
    context.commands = pCommandBuffer;
    BindBlock(context, program, slot, *address, size);
    return true;
}

}  // namespace detail

using detail::GetWork;
using detail::SystemGraphics;
using detail::SystemWork;

detail::Shader* RenderStateSetArg::GetShader() { return static_cast<detail::Shader*>(pad_20); }

void System::SetViewParam(s32 processingIndex, const ViewParam* viewParam) {
    SystemWork* work = GetWork(this);
    if (work != nullptr && work->m_Graphics != nullptr && viewParam != nullptr) {
        work->m_Graphics->view = *viewParam;
    }
}

void System::Draw(s32 processingIndex, nn::gfx::CommandBuffer* pCommandBuffer, s32 groupId, DrawPathFlag flag,
                  bool doComputeShaderProcess, bool doDraw, void* pUserParam) {
    detail::DrawContext context = {};
    if (doDraw && detail::BeginDraw(this, processingIndex, pCommandBuffer, pUserParam, &context)) {
        detail::ForEachInPaths(*context.work, groupId, flag,
                               [&](const detail::EmitterWork& emitter) { detail::DrawEmitter(&context, emitter); });
    }
}

void System::AddSortBuffer(s32 processingIndex, s32 groupId, DrawPathFlag flag) {
    detail::s_SortRequests.push_back({this, groupId, flag});
}

void System::DrawSortBuffer(s32 processingIndex, nn::gfx::CommandBuffer* pCommandBuffer, bool doDraw, void* pUserParam) {
    auto& requests = detail::s_SortRequests;
    detail::DrawContext context = {};
    if (doDraw && detail::BeginDraw(this, processingIndex, pCommandBuffer, pUserParam, &context)) {
        // Guess: whole emitters are sorted, by the distance of their centres along the view.
        std::vector<std::pair<f32, const detail::EmitterWork*>> emitters;
        const ViewParam& view = context.graphics->view;
        for (const detail::SortRequest& request : requests) {
            if (request.system != this) {
                continue;
            }
            detail::ForEachInPaths(*context.work, request.group, request.paths, [&](const detail::EmitterWork& emitter) {
                const f32 depth = detail::Dot(emitter.GetMatrix().position, {view.m_LookAt.x, view.m_LookAt.y, view.m_LookAt.z});
                emitters.push_back({depth == depth ? depth : 0.0f, &emitter});
            });
        }
        std::stable_sort(emitters.begin(), emitters.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& emitter : emitters) {
            detail::DrawEmitter(&context, *emitter.second);
        }
    }
    requests.erase(std::remove_if(requests.begin(), requests.end(), [&](const auto& r) { return r.system == this; }), requests.end());
}

void System::SetDrawPathRenderStateSetCallback(DrawPathCallbackId id, DrawPathFlag flag, DrawPathRenderStateSetCallback callback) {
    SystemWork* work = GetWork(this);
    if (work != nullptr && work->m_Graphics != nullptr && static_cast<u32>(id) < static_cast<u32>(detail::PathCallbackCount)) {
        work->m_Graphics->pathCallbacks[id] = {flag, callback};
    }
}

/** The system has no textures of its own. */
void System::RegisterTextureViewToDescriptorPool(RegisterTextureViewSlot callback, void* userData) {}

void System::RegisterSamplerToDescriptorPool(RegisterSamplerSlot callback, void* userData) {
    SystemWork* work = GetWork(this);
    SystemGraphics* graphics = work != nullptr ? work->m_Graphics : nullptr;
    if (graphics == nullptr || callback == nullptr) {
        return;
    }
    graphics->registerSampler = callback;
    graphics->registerSamplerData = userData;
    const u8 clamped[3] = {2, 2, 2};
    graphics->colorSampler = detail::GetSampler(graphics, clamped, 0, 0.0f, 0.0f);
    graphics->depthSampler = detail::GetSampler(graphics, clamped, 1, 0.0f, 0.0f);
}

/** The frame's part of the buffer changes in BeginFrame. */
void System::SwapBuffer() {}

}  // namespace vfx
}  // namespace nn

namespace eft {

/**
 * The library's own binding of a custom shader's parameters; the game calls it by this name from its callbacks. The
 * shaders' block sysCustomShaderReservedUniformBlockParam is the file's attribute CSDP as it is.
 */
void BindCustomShader(nn::vfx::RenderStateSetArg& arg) {
    using namespace nn::vfx::detail;
    const EmitterFile& file = static_cast<const EmitterWork*>(arg.pEmitter)->GetFile();
    const DrawProgram* program = static_cast<const DrawProgram*>(arg.pad_20);
    if (program == nullptr || !program->Uses(BlockSlot_CustomParameter)) {
        return;
    }
    // The shader's block is there even if the file has no parameters: zeros then.
    const size_t size = std::max<size_t>(file.customShaderParamSize, 0x100);
    nn::gfx::GpuAddress address;
    void* memory = arg.pDrawParameterArg->pTemporaryBuffer->Map(&address, size);
    if (memory == nullptr) {
        return;
    }
    memset(memory, 0, size);
    if (file.m_pCustomShaderParam != nullptr) {
        memcpy(memory, file.m_pCustomShaderParam, file.customShaderParamSize);
    }
    DrawContext context = {};
    context.commands = arg.pCommandBuffer;
    BindBlock(context, *program, BlockSlot_CustomParameter, address, size);
}

}  // namespace eft
