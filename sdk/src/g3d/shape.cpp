// nn::g3d::ShapeObj: the shape's uniform block and its bounding volumes.

#include <math.h>

#include "layout.h"
#include "nn/g3d/g3d_ViewVolume.h"
#include "nn/util/util_MathTypes.h"

namespace nn {
namespace g3d {

using namespace nn::util::neon;
using namespace layout;

namespace layout {

void WriteShapeBlock(ShapeData& shape, const Mtx43& world, int bufferIndex) {
    if (shape.blocks == nullptr || (shape.flag & ShapeObj::BLOCK_BUFFER_VALID) == 0) {
        return;
    }
    struct Block {
        nn::util::FloatColumnMajor4x3 world;  // transposed, 3 rows
        s32 vtxSkinCount;                     // 0x30
        s32 pad[3];
    };
    static_assert(sizeof(Block) == 0x40, "the shaders' shape block");
    nn::gfx::Buffer& buffer = shape.blocks[bufferIndex];
    Block* block = static_cast<Block*>(buffer.Map());
    nn::util::MatrixStore(&block->world, world);
    block->vtxSkinCount = shape.res->vtxSkinCount;
    buffer.FlushMappedRange(0, sizeof(Block));
    buffer.Unmap();
}

namespace {

/** The bounds of mesh `level`: its submeshes' boxes, then the one around the whole. */
const BoundsRes* GetBounds(const ShapeRes& res, int level) {
    const BoundsRes* bounds = res.bounds;
    for (int i = 0; i < level; i++) {
        bounds += res.meshes[i].subMeshCount + 1;
    }
    return bounds;
}

/**
 * Calls `function` with each matrix the bounds have to be placed by. Those of a skinned shape are around where its
 * vertices are in the space of each bone that moves them, all bones together. A vertex lies between the places its bones
 * give it, so what is around the bounds placed by every bone is around the shape.
 */
template <class Function>
void ForEachMatrix(const ShapeRes& res, const SkeletonData& skeleton, Function function) {
    if (res.vtxSkinCount == 0) {
        function(skeleton.worlds[res.bone]);
        return;
    }
    for (int i = 0; i < res.skinBoneCount; i++) {
        function(skeleton.worlds[res.skinBones[i]]);
    }
}

}  // namespace
}  // namespace layout

void ShapeObj::CalculateBounding(const SkeletonObj* skeletonObj, int lodLevel) {
    ShapeData& shape = As<ShapeData>(*this);
    const ShapeRes& res = *shape.res;
    if (shape.bounding == nullptr || res.bounds == nullptr || lodLevel >= res.meshCount) {
        return;
    }
    const BoundsRes& whole = GetBounds(res, lodLevel)[res.meshes[lodLevel].subMeshCount];
    Sphere local;
    local.center._v = LoadFloat3(whole.center);
    local.radius = res.radii[lodLevel];
    bool first = true;
    Sphere result = local;
    ForEachMatrix(res, As<const SkeletonData>(*skeletonObj), [&](const Mtx43& mtx) {
        Sphere placed;
        placed.Transform(local, mtx);
        if (first) {
            result = placed;
            first = false;
        } else {
            result.Merge(Sphere(result), placed);
        }
    });
    shape.bounding[lodLevel] = result;
}

void ShapeObj::CalculateSubMeshBounding(const SkeletonObj* skeletonObj, int lodLevel) {
    ShapeData& shape = As<ShapeData>(*this);
    const ShapeRes& res = *shape.res;
    // The object has room for the first level's boxes only.
    if (shape.subMeshBounding == nullptr || res.bounds == nullptr || lodLevel != 0) {
        return;
    }
    const int count = res.meshes[0].subMeshCount;
    bool first = true;
    ForEachMatrix(res, As<const SkeletonData>(*skeletonObj), [&](const Mtx43& mtx) {
        for (int i = 0; i < count; i++) {
            const float32x4_t center = VectorTransform(LoadFloat3(res.bounds[i].center), mtx._m);
            float32x4_t extent = vmulq_n_f32(vabsq_f32(mtx._m.val[0]), res.bounds[i].extent[0]);
            extent = vfmaq_n_f32(extent, vabsq_f32(mtx._m.val[1]), res.bounds[i].extent[1]);
            extent = vfmaq_n_f32(extent, vabsq_f32(mtx._m.val[2]), res.bounds[i].extent[2]);
            Aabb placed;
            placed.min._v = vsubq_f32(center, extent);
            placed.max._v = vaddq_f32(center, extent);
            if (first) {
                shape.subMeshBounding[i] = placed;
            } else {
                shape.subMeshBounding[i].Merge(shape.subMeshBounding[i], placed);
            }
        }
        first = false;
    });
}

bool ShapeObj::MakeSubMeshRange(SubMeshRange* range, const ViewVolume& volume, int lodLevel) const {
    const ShapeData& shape = As<const ShapeData>(*this);
    if (lodLevel >= shape.res->meshCount) {
        return false;
    }
    const int count = shape.res->meshes[lodLevel].subMeshCount;
    // Without boxes for the level all of it is one run.
    const bool hasBoxes = shape.subMeshBounding != nullptr && lodLevel == 0;
    int index = range->m_Next;
    while (index < count && hasBoxes && !volume.TestIntersection(shape.subMeshBounding[index])) {
        index++;
    }
    range->m_Start = index;
    while (index < count && (!hasBoxes || volume.TestIntersection(shape.subMeshBounding[index]))) {
        index++;
    }
    range->m_Count = index - range->m_Start;
    range->m_Next = index;
    return range->m_Count > 0;
}

void ShapeObj::ClearBlendWeights() {
    ShapeData& shape = As<ShapeData>(*this);
    for (int i = 0; shape.blendWeights != nullptr && i < shape.res->keyShapeCount; i++) {
        shape.blendWeights[i] = 0.0f;
    }
}

size_t ShapeObj::GetBlockBufferAlignment(nn::gfx::Device*) const { return BlockAlignment; }

}  // namespace g3d
}  // namespace nn
