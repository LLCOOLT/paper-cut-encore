// nn::g3d::ModelObj: the object's memory, its uniform blocks, and the steps of a frame.

#include <new>

#include "layout.h"
#include "pce/in_between.h"

namespace nn {
namespace g3d {

using namespace layout;

namespace {

/** The shaders read 0x40 bytes of a shape block, but the game binds and copies 0x100. */
const size_t ShapeBlockSize = 0x100;

/**
 * How many copies of each block the model has. The game asks for 2, 2 and 2 through the setters the header calls view,
 * skeleton and shape, and for 1 material buffer, then uses material buffers 0 and 1 and only view 0: the names there are
 * shifted by one. The largest is right either way.
 */
int GetBufferCount(const ModelArgument& arg) {
    int count = 1;
    for (int i = 0; i < 4; i++) {
        count = arg.counts[i] > count ? arg.counts[i] : count;
    }
    return count;
}

int GetWordCount(int bits) { return (bits + 31) / 32; }

bool HasBillboards(const SkeletonRes& res) {
    for (int i = 0; i < res.boneCount; i++) {
        if (((res.bones[i].flag & BoneFlag_BillboardMask) >> BoneFlag_BillboardShift) > Billboard_Child) {
            return true;
        }
    }
    return false;
}

/** Lays the object out in `memory` (null: only its size is wanted). */
size_t Layout(const ModelArgument& arg, void* base, ModelData* model) {
    const ModelRes& res = *arg.res;
    const SkeletonRes& skeletonRes = As<const SkeletonRes>(*res.skeleton);
    const int buffers = GetBufferCount(arg);
    const int bones = skeletonRes.boneCount;
    const bool fills = base != nullptr;
    WorkMemory memory(base);

    // What each frame reads first.
    SkeletonData* skeleton = memory.Take<SkeletonData>(1);
    ShapeData* shapes = memory.Take<ShapeData>(res.shapeCount);
    MaterialData* materials = memory.Take<MaterialData>(res.materialCount);
    LocalMtx* locals = memory.Take<LocalMtx>(bones);
    Mtx43* worlds = memory.Take<Mtx43>(bones);
    Mtx43* unscaled = memory.Take<Mtx43>(bones);
    Vec3* scales = memory.Take<Vec3>(bones);
    const bool hasBillboards = HasBillboards(skeletonRes);
    Mtx43* views = nullptr;
    if (hasBillboards) {
        views = memory.Take<Mtx43>(bones * 2);
        memory.Take<u32>(GetWordCount(bones));
    }
    Sphere* modelBounding = arg.boundingEnabled ? memory.Take<Sphere>(arg.lodCount) : nullptr;
    u32* boneVisibility = memory.Take<u32>(GetWordCount(bones));
    u32* materialVisibility = memory.Take<u32>(GetWordCount(res.materialCount));
    const int matrices = skeletonRes.smoothMtxCount + skeletonRes.rigidMtxCount;
    nn::gfx::Buffer* skeletonBlocks = matrices != 0 ? memory.Take<nn::gfx::Buffer>(buffers) : nullptr;

    if (fills) {
        *model = ModelData();
        model->res = &res;
        model->boneVisibility = boneVisibility;
        model->materialVisibility = materialVisibility;
        model->bufferCount = static_cast<u8>(buffers);
        model->viewCount = 1;
        model->shapeCount = res.shapeCount;
        model->materialCount = res.materialCount;
        model->skeleton = skeleton;
        model->shapes = shapes;
        model->materials = materials;
        model->bounding = modelBounding;
        model->userPtr = arg.userPtr;
        model->buffer = base;
        model->lodCount = arg.lodCount;

        *skeleton = SkeletonData();
        skeleton->res = &skeletonRes;
        skeleton->bufferCount = static_cast<u8>(buffers);
        skeleton->hasBillboards = hasBillboards;
        skeleton->bones = skeletonRes.bones;
        skeleton->locals = locals;
        skeleton->worlds = worlds;
        skeleton->unscaled = unscaled;
        skeleton->scales = scales;
        skeleton->views = views;
        skeleton->blocks = skeletonBlocks;
        skeleton->blockSize = static_cast<size_t>(matrices) * 48;
        skeleton->boneCount = skeletonRes.boneCount;
        skeleton->callbackBone = 0xffff;
    }

    for (int i = 0; i < res.shapeCount; i++) {
        const ShapeRes& shapeRes = As<const ShapeRes>(res.shapes[i]);
        ShapeData data = ShapeData();
        data.res = &shapeRes;
        data.bufferCount = static_cast<u8>(buffers);
        data.blocks = memory.Take<nn::gfx::Buffer>(buffers);
        data.blendWeights = memory.Take<f32>(shapeRes.keyShapeCount);
        if (arg.boundingEnabled) {
            data.bounding = memory.Take<Sphere>(shapeRes.meshCount);
            data.subMeshBounding = memory.Take<Aabb>(shapeRes.meshes[0].subMeshCount);
        }
        if (fills) {
            shapes[i] = data;
        }
    }
    for (int i = 0; i < res.materialCount; i++) {
        MaterialRes& materialRes = As<MaterialRes>(res.materials[i]);
        const u32 words = static_cast<u32>(GetWordCount(materialRes.paramCount));
        MaterialData data = MaterialData();
        data.res = &materialRes;
        data.bufferCount = static_cast<u8>(buffers);
        data.dirty = memory.Take<u32>(words);
        data.pending = memory.Take<u32>(words * buffers);
        data.dirtyWords = words;
        data.shaderAssign = materialRes.shaderAssign;
        data.blocks = memory.Take<nn::gfx::Buffer>(buffers);
        data.textures = memory.Take<const nn::gfx::TextureView*>(materialRes.textureCount);
        data.textureSlots = memory.Take<nn::gfx::DescriptorSlot>(materialRes.textureCount);
        // By 16, for the parameters' own alignment.
        data.srcParam = reinterpret_cast<u8*>(memory.Take<float32x4_t>((materialRes.srcParamSize + 15) / 16));
        data.blockSize = materialRes.blockSize;
        if (fills) {
            materials[i] = data;
        }
    }
    return AlignUp(memory.GetUsed(), 16);
}

ModelData& Get(ModelObj* model) { return As<ModelData>(*model); }

size_t GetBlockBufferSize(const ModelData& model) {
    size_t size = AlignUp(model.skeleton->blockSize, BlockAlignment) + model.shapeCount * ShapeBlockSize;
    for (int i = 0; i < model.materialCount; i++) {
        size += AlignUp(model.materials[i].blockSize, BlockAlignment);
    }
    return size * model.bufferCount;
}

uint64_t AddressOf(const nn::gfx::Buffer& buffer) {
    nn::gfx::GpuAddress address;
    buffer.GetGpuAddress(&address);
    return address.ToData()->value;
}

/** Tells the pictures between the game's that both buffers are the same thing. */
void TellTwins(const nn::gfx::Buffer* blocks, int count, size_t size, pce::gfx::BytesKind kind, const uint16_t* scrolls = nullptr,
               size_t scrollCount = 0) {
    if (count == 2) {
        pce::gfx::AddTwinBytes(AddressOf(blocks[0]), AddressOf(blocks[1]), size, kind, scrolls, scrollCount);
    }
}

void FinalizeBlocks(nn::gfx::Device* device, nn::gfx::Buffer* blocks, int count) {
    if (count == 2) {
        pce::gfx::RemoveTwinBytes(AddressOf(blocks[0]));
    }
    for (int i = 0; i < count; i++) {
        blocks[i].Finalize(device);
        blocks[i].~TBuffer();
    }
}

}  // namespace

void ModelObj::InitializeArgument::CalculateMemorySize() {
    m_WorkMemorySize = Layout(As<ModelArgument>(*this), nullptr, nullptr);
}

bool ModelObj::Initialize(const InitializeArgument& initializeArg, void* buffer, size_t bufferSize) {
    const ModelArgument& arg = As<const ModelArgument>(initializeArg);
    if (buffer == nullptr || (reinterpret_cast<uintptr_t>(buffer) & 15) != 0 ||
        bufferSize < Layout(arg, nullptr, nullptr)) {
        return false;
    }
    ModelData& model = Get(this);
    Layout(arg, buffer, &model);
    for (int i = 0; i < model.materialCount; i++) {
        MaterialData& material = model.materials[i];
        const MaterialRes& res = *material.res;
        memcpy(material.srcParam, res.srcParam, res.srcParamSize);
        for (int j = 0; j < res.textureCount; j++) {
            material.textures[j] = res.textures[j];
            material.textureSlots[j] = res.textureSlots[j];
        }
        memset(material.dirty, 0, material.dirtyWords * sizeof(u32));
        MarkAllDirty(material);
    }
    for (int i = 0; i < model.shapeCount; i++) {
        ShapeData& shape = model.shapes[i];
        GetShape(i)->ClearBlendWeights();
        for (int j = 0; shape.bounding != nullptr && j < shape.res->meshCount; j++) {
            shape.bounding[j] = Sphere();
        }
        for (int j = 0; shape.subMeshBounding != nullptr && j < shape.res->meshes[0].subMeshCount; j++) {
            shape.subMeshBounding[j] = Aabb();
        }
    }
    for (int i = 0; model.bounding != nullptr && i < model.lodCount; i++) {
        model.bounding[i] = Sphere();
    }
    ClearBoneVisibility();
    ClearMatVisibility();
    layout::ClearLocalMtx(*model.skeleton);
    // So that nothing reads matrices that were never made.
    layout::CalculateWorld(*model.skeleton, nn::util::MatrixRowMajor4x3f::ConstantIdentity);
    return true;
}

void ModelObj::ClearBoneVisibility() {
    ModelData& model = Get(this);
    const SkeletonData& skeleton = *model.skeleton;
    for (int i = 0; i < skeleton.boneCount; i++) {
        SetBit(model.boneVisibility, i, (skeleton.bones[i].flag & BoneFlag_Visible) != 0);
    }
}

void ModelObj::ClearMatVisibility() {
    ModelData& model = Get(this);
    for (int i = 0; i < model.materialCount; i++) {
        SetBit(model.materialVisibility, i, (model.materials[i].res->flag & 1) != 0);
    }
}

size_t ModelObj::CalculateBlockBufferSize(nn::gfx::Device*) { return GetBlockBufferSize(Get(this)); }

size_t ModelObj::GetBlockBufferAlignment(nn::gfx::Device*) const { return BlockAlignment; }

void ModelObj::SetupBlockBuffer(nn::gfx::Device* device, nn::gfx::MemoryPool* pool, ptrdiff_t offset, size_t size) {
    ModelData& model = Get(this);
    if (model.blockBufferValid || size < GetBlockBufferSize(model)) {
        return;
    }
    model.memoryPool = pool;
    model.memoryPoolOffset = offset;
    auto setup = [&](nn::gfx::Buffer* blocks, size_t blockSize) {
        for (int i = 0; i < model.bufferCount; i++) {
            nn::gfx::BufferInfo info;
            info.SetDefault();
            info.SetSize(blockSize);
            info.SetGpuAccessFlags(nn::gfx::GpuAccess_ConstantBuffer);
            new (&blocks[i]) nn::gfx::Buffer();
            blocks[i].Initialize(device, info, pool, offset, blockSize);
            memset(blocks[i].Map(), 0, blockSize);
            blocks[i].FlushMappedRange(0, blockSize);
            blocks[i].Unmap();
            offset += static_cast<ptrdiff_t>(AlignUp(blockSize, BlockAlignment));
        }
    };
    if (model.skeleton->blockSize != 0) {
        setup(model.skeleton->blocks, model.skeleton->blockSize);
        TellTwins(model.skeleton->blocks, model.bufferCount, model.skeleton->blockSize, pce::gfx::BYTES_MATRICES);
        model.skeleton->flag |= SkeletonObj::BLOCK_BUFFER_VALID;
    }
    for (int i = 0; i < model.shapeCount; i++) {
        setup(model.shapes[i].blocks, ShapeBlockSize);
        TellTwins(model.shapes[i].blocks, model.bufferCount, ShapeBlockSize, pce::gfx::BYTES_SHAPE);
        model.shapes[i].flag |= ShapeObj::BLOCK_BUFFER_VALID;
    }
    // A character, but not a room: there one door that swings open at once should not hold up all else that moves. Most of the paper
    // characters have a matrix for each shape and no others, as many rooms do, but only they are drawn without depth.
    const bool hasBones = model.skeleton->blockSize != 0;
    const bool isFigure = model.bufferCount == 2 && (hasBones || model.shapeCount != 0);
    uint64_t figure = 0;
    if (isFigure) {
        figure = AddressOf(hasBones ? model.skeleton->blocks[0] : model.shapes[0].blocks[0]);
        figure |= hasBones && model.skeleton->blockSize <= 160 * 48 ? 0 : 1;
    }
    if (isFigure && hasBones) {
        pce::gfx::TellFigure(figure & ~1ull, figure);
    }
    for (int i = 0; isFigure && i < model.shapeCount; i++) {
        pce::gfx::TellFigure(AddressOf(model.shapes[i].blocks[0]), figure);
    }
    for (int i = 0; i < model.materialCount; i++) {
        MaterialData& material = model.materials[i];
        if (material.blockSize != 0) {
            setup(material.blocks, material.blockSize);
            uint16_t scrolls[16];
            size_t scrollCount = 0;
            for (int k = 0; k < material.res->paramCount && scrollCount < 16; k++) {
                const ShaderParamRes& param = material.res->params[k];
                if (param.type == ParamType_TexSrt && param.offset >= 0) {
                    scrolls[scrollCount++] = static_cast<uint16_t>(param.offset);
                }
            }
            TellTwins(material.blocks, model.bufferCount, material.blockSize, pce::gfx::BYTES_NUMBERS, scrolls, scrollCount);
            material.blockFlag |= 1;
            MarkAllDirty(material);
        }
    }
    model.blockBufferValid = true;
}

void ModelObj::CleanupBlockBuffer(nn::gfx::Device* device) {
    ModelData& model = Get(this);
    if (!model.blockBufferValid) {
        return;
    }
    if (model.skeleton->blockSize != 0) {
        FinalizeBlocks(device, model.skeleton->blocks, model.bufferCount);
        model.skeleton->flag &= ~SkeletonObj::BLOCK_BUFFER_VALID;
    }
    for (int i = 0; i < model.shapeCount; i++) {
        FinalizeBlocks(device, model.shapes[i].blocks, model.bufferCount);
        model.shapes[i].flag &= ~ShapeObj::BLOCK_BUFFER_VALID;
    }
    for (int i = 0; i < model.materialCount; i++) {
        MaterialData& material = model.materials[i];
        if ((material.blockFlag & 1) != 0) {
            FinalizeBlocks(device, material.blocks, model.bufferCount);
            material.blockFlag &= ~1;
        }
    }
    model.memoryPool = nullptr;
    model.memoryPoolOffset = 0;
    model.blockBufferValid = false;
}

void ModelObj::CalculateWorld(const Mtx43& baseMtx) { layout::CalculateWorld(*Get(this).skeleton, baseMtx); }

void ModelObj::CalculateSkeleton(int bufferIndex) { CalculateSkeletonBlock(*Get(this).skeleton, bufferIndex); }

void ModelObj::CalculateMaterial(int bufferIndex) {
    ModelData& model = Get(this);
    for (int i = 0; i < model.materialCount; i++) {
        CalculateMaterialBlock(model.materials[i], bufferIndex);
    }
}

void ModelObj::CalculateShape(int bufferIndex) {
    ModelData& model = Get(this);
    for (int i = 0; i < model.shapeCount; i++) {
        ShapeData& shape = model.shapes[i];
        WriteShapeBlock(shape, model.skeleton->worlds[shape.res->bone], bufferIndex);
    }
}

/** There is one set of blocks for all views, so billboards face the last camera given. The game only has view 0. */
void ModelObj::CalculateView(int, const Mtx43& cameraMtx, int bufferIndex) {
    CalculateBillboards(Get(this), cameraMtx, bufferIndex);
}

void ModelObj::CalculateBounding(int viewIndex) {
    // The game always passes 0; it is the level of detail.
    ModelData& model = Get(this);
    if (model.bounding == nullptr || viewIndex >= model.lodCount) {
        return;
    }
    bool first = true;
    for (int i = 0; i < model.shapeCount; i++) {
        ShapeData& shape = model.shapes[i];
        if (viewIndex >= shape.res->meshCount) {
            continue;
        }
        GetShape(i)->CalculateBounding(GetSkeleton(), viewIndex);
        if (first) {
            model.bounding[viewIndex] = shape.bounding[viewIndex];
            first = false;
        } else {
            model.bounding[viewIndex].Merge(Sphere(model.bounding[viewIndex]), shape.bounding[viewIndex]);
        }
    }
}

}  // namespace g3d
}  // namespace nn
