// nn::g3d::SkeletonObj: local matrices from the bind pose, world matrices, the matrix palette, billboards.

#include "layout.h"
#include "nn/util/util_MathEst.h"
#include "nn/util/util_MathTypes.h"

namespace nn {
namespace g3d {

using namespace nn::util::neon;
using namespace layout;

namespace layout {

namespace {

const u16 NoParent = 0xffff;

ScaleMode GetScaleMode(const SkeletonRes& res) { return static_cast<ScaleMode>((res.flag >> 8) & 3); }

inline int GetBillboard(u32 flag) { return static_cast<int>((flag & BoneFlag_BillboardMask) >> BoneFlag_BillboardShift); }

/** The rows of the rotation by a unit quaternion. */
void RotateByQuaternion(float32x4x4_t* out, const f32* q) {
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    const f32 x2 = x + x, y2 = y + y, z2 = z + z;
    const f32 xx = x * x2, yy = y * y2, zz = z * z2;
    const f32 xy = x * y2, xz = x * z2, yz = y * z2;
    const f32 xw = w * x2, yw = w * y2, zw = w * z2;
    out->val[0] = VectorSet(1.0f - yy - zz, xy + zw, xz - yw);
    out->val[1] = VectorSet(xy - zw, 1.0f - xx - zz, yz + xw);
    out->val[2] = VectorSet(xz + yw, yz - xw, 1.0f - xx - yy);
}

/**
 * The world matrix of a bone from its parent's, without the bone's own scale. `parentScale` is what the parent's matrix
 * leaves out: the bone's translation follows it, its axes too, except with `compensates` (Maya's segment scale
 * compensation, and Softimage's scales, which add up apart).
 */
inline void MakeUnscaled(Mtx43* out, const LocalMtx& local, const Mtx43& parent, float32x4_t parentScale,
                         bool compensates) {
    const float32x4_t axisScale = compensates ? vdupq_n_f32(1.0f) : parentScale;
    const float32x4x4_t p = parent._m;
    for (int row = 0; row < 3; row++) {
        out->_m.val[row] = VectorTransformNormal(vmulq_f32(local.mtx._m.val[row], axisScale), p);
    }
    out->_m.val[3] = VectorTransform(vmulq_f32(local.mtx._m.val[3], parentScale), p);
}

inline void ApplyScale(Mtx43* out, const Mtx43& unscaled, float32x4_t scale) {
    out->_m.val[0] = vmulq_laneq_f32(unscaled._m.val[0], scale, 0);
    out->_m.val[1] = vmulq_laneq_f32(unscaled._m.val[1], scale, 1);
    out->_m.val[2] = vmulq_laneq_f32(unscaled._m.val[2], scale, 2);
    out->_m.val[3] = unscaled._m.val[3];
}

/** Bone `index` of a skeleton in scale mode `mode`; the bones' parents come before them. */
inline void CalculateBone(const SkeletonData& skeleton, ScaleMode mode, int index, const Mtx43& base,
                          const Mtx43* unscaled, const Vec3* scales, Mtx43* outUnscaled, float32x4_t* outScale) {
    const LocalMtx& local = skeleton.locals[index];
    const u16 parent = skeleton.bones[index].parent;
    const float32x4_t one = vdupq_n_f32(1.0f);
    const float32x4_t parentScale = parent != NoParent ? scales[parent]._v : one;
    const bool compensates = mode == ScaleMode_Softimage ||
                             (mode == ScaleMode_Maya && (local.flag & BoneFlag_SegmentScaleCompensate) != 0);
    MakeUnscaled(outUnscaled, local, parent != NoParent ? unscaled[parent] : base, parentScale, compensates);
    switch (mode) {
    case ScaleMode_None:
        *outScale = one;
        break;
    case ScaleMode_Softimage:
        *outScale = vmulq_f32(local.scale._v, parentScale);
        break;
    default:
        *outScale = local.scale._v;
        break;
    }
}

/**
 * The palette entry of a smooth matrix: inverse bind matrix times world matrix. Both sides are stored as the shaders
 * take them, transposed: three rows, whose dot products with (x, y, z, 1) are the result.
 */
inline void StoreSmooth(f32* out, const f32* inverse, const Mtx43& world) {
    const float32x4_t i0 = vld1q_f32(inverse);
    const float32x4_t i1 = vld1q_f32(inverse + 4);
    const float32x4_t i2 = vld1q_f32(inverse + 8);
    nn::util::FloatColumnMajor4x3 columns;
    nn::util::MatrixStore(&columns, world);
    const float32x4_t onlyW = {0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; i++) {
        const float32x4_t column = vld1q_f32(columns.m[i]);
        float32x4_t row = vmulq_f32(column, onlyW);
        row = vfmaq_laneq_f32(row, i0, column, 0);
        row = vfmaq_laneq_f32(row, i1, column, 1);
        row = vfmaq_laneq_f32(row, i2, column, 2);
        vst1q_f32(out + 4 * i, row);
    }
}

inline void StoreRigid(f32* out, const Mtx43& world) {
    nn::util::MatrixStore(reinterpret_cast<nn::util::FloatColumnMajor4x3*>(out), world);
}

/** Turns `mtx` towards the camera, keeping the lengths of its axes. */
void FaceCamera(Mtx43* mtx, int billboard, const Mtx43& view) {
    // The camera's axes in the world are the columns of its matrix.
    nn::util::FloatColumnMajor4x3 columns;
    nn::util::MatrixStore(&columns, view);
    const float32x4_t right = VectorMaskW(vld1q_f32(columns.m[0]));
    const float32x4_t up = VectorMaskW(vld1q_f32(columns.m[1]));
    const float32x4_t back = VectorMaskW(vld1q_f32(columns.m[2]));
    f32 length;
    const bool toPoint = billboard == Billboard_WorldViewPoint || billboard == Billboard_ScreenViewPoint ||
                         billboard == Billboard_YAxisViewPoint;
    float32x4_t towards = back;
    if (toPoint) {
        float32x4_t camera = vmulq_n_f32(right, -columns.m[0][3]);
        camera = vfmsq_n_f32(camera, up, columns.m[1][3]);
        camera = vfmsq_n_f32(camera, back, columns.m[2][3]);
        towards = VectorNormalize(&length, vsubq_f32(camera, mtx->_m.val[3]));
    }
    const bool usesScreen = billboard == Billboard_ScreenViewVector || billboard == Billboard_ScreenViewPoint;
    float32x4_t y = VectorNormalize(&length, usesScreen ? up : mtx->_m.val[1]);
    float32x4_t x = VectorNormalize(&length, VectorCross(y, towards));
    if (length == 0.0f) {
        return;  // looking along the axis: any turn is as good
    }
    float32x4_t z = towards;
    if (billboard == Billboard_YAxisViewVector || billboard == Billboard_YAxisViewPoint) {
        z = VectorCross(x, y);
    } else {
        y = VectorCross(z, x);
    }
    mtx->_m.val[0] = vmulq_n_f32(x, VectorLength(mtx->_m.val[0]));
    mtx->_m.val[1] = vmulq_n_f32(y, VectorLength(mtx->_m.val[1]));
    mtx->_m.val[2] = vmulq_n_f32(z, VectorLength(mtx->_m.val[2]));
}

/** WorldMtxManip and CalculateWorldCallbackArg, whose members the game's headers keep private. */
struct ManipData {
    Mtx43* mtx;
    Vec3* scale;
    u32* flag;
};
static_assert(sizeof(ManipData) == sizeof(WorldMtxManip), "WorldMtxManip layout");
struct CallbackArgData {
    const int* boneIndex;
    int callbackBoneIndex;
};
static_assert(sizeof(CallbackArgData) == sizeof(CalculateWorldCallbackArg), "CalculateWorldCallbackArg layout");

}  // namespace

void ClearLocalMtx(SkeletonData& skeleton) {
    for (int i = 0; i < skeleton.boneCount; i++) {
        const BoneRes& bone = skeleton.bones[i];
        LocalMtx& local = skeleton.locals[i];
        local.flag = bone.flag & BoneFlag_LocalMask;
        local.scale._v = LoadFloat3(bone.scale);
        if ((bone.flag & BoneFlag_RotateModeMask) != 0) {
            // The arithmetic the game itself resets single bones with.
            local.mtx._m = MatrixSetRotateXyz(LoadFloat3(bone.rotate));
        } else {
            RotateByQuaternion(&local.mtx._m, bone.rotate);
        }
        local.mtx._m.val[3] = LoadFloat3(bone.translate);
    }
}

void CalculateWorld(SkeletonData& skeleton, const Mtx43& base) {
    const ScaleMode mode = GetScaleMode(*skeleton.res);
    int nextCallback = skeleton.callback != nullptr ? skeleton.callbackBone : -1;
    for (int i = 0; i < skeleton.boneCount; i++) {
        CalculateBone(skeleton, mode, i, base, skeleton.unscaled, skeleton.scales, &skeleton.unscaled[i],
                      &skeleton.scales[i]._v);
        if (i == nextCallback) {
            u32 flag = skeleton.locals[i].flag;
            ManipData manip = {&skeleton.unscaled[i], &skeleton.scales[i], &flag};
            CallbackArgData arg = {&i, -1};
            skeleton.callback->Exec(reinterpret_cast<CalculateWorldCallbackArg&>(arg),
                                    reinterpret_cast<WorldMtxManip&>(manip));
            nextCallback = arg.callbackBoneIndex;
        }
        ApplyScale(&skeleton.worlds[i], skeleton.unscaled[i], skeleton.scales[i]._v);
    }
}

void CalculateSkeletonBlock(SkeletonData& skeleton, int bufferIndex) {
    if (skeleton.blocks == nullptr || (skeleton.flag & SkeletonObj::BLOCK_BUFFER_VALID) == 0) {
        return;
    }
    const SkeletonRes& res = *skeleton.res;
    nn::gfx::Buffer& buffer = skeleton.blocks[bufferIndex];
    f32* out = static_cast<f32*>(buffer.Map());
    for (int i = 0; i < res.smoothMtxCount; i++, out += 12) {
        StoreSmooth(out, res.invModelMtx + 12 * i, skeleton.worlds[res.mtxToBone[i]]);
    }
    for (int i = 0; i < res.rigidMtxCount; i++, out += 12) {
        StoreRigid(out, skeleton.worlds[res.mtxToBone[res.smoothMtxCount + i]]);
    }
    buffer.FlushMappedRange(0, skeleton.blockSize);
    buffer.Unmap();
}

void CalculateBillboards(ModelData& model, const Mtx43& view, int bufferIndex) {
    SkeletonData& skeleton = *model.skeleton;
    if (!skeleton.hasBillboards) {
        return;
    }
    const SkeletonRes& res = *skeleton.res;
    const ScaleMode mode = GetScaleMode(res);
    // Those that turn, and all below them; the others are copied for their children to read.
    Mtx43* unscaled = skeleton.views;
    Mtx43* worlds = unscaled + skeleton.boneCount;
    u32* turned = reinterpret_cast<u32*>(worlds + skeleton.boneCount);
    memset(turned, 0, sizeof(u32) * ((skeleton.boneCount + 31) / 32));
    for (int i = 0; i < skeleton.boneCount; i++) {
        const int billboard = GetBillboard(skeleton.locals[i].flag);
        const u16 parent = skeleton.bones[i].parent;
        const bool follows = parent != NoParent && IsBitOn(turned, parent);
        unscaled[i] = skeleton.unscaled[i];
        if (follows) {
            float32x4_t scale;
            CalculateBone(skeleton, mode, i, unscaled[i], unscaled, skeleton.scales, &unscaled[i], &scale);
        }
        if (billboard > Billboard_Child) {
            FaceCamera(&unscaled[i], billboard, view);
        } else if (!follows) {
            continue;
        }
        SetBit(turned, i, 1);
        ApplyScale(&worlds[i], unscaled[i], skeleton.scales[i]._v);
    }
    if (skeleton.blocks != nullptr && (skeleton.flag & SkeletonObj::BLOCK_BUFFER_VALID) != 0) {
        nn::gfx::Buffer& buffer = skeleton.blocks[bufferIndex];
        f32* out = static_cast<f32*>(buffer.Map());
        for (int i = 0; i < res.smoothMtxCount + res.rigidMtxCount; i++, out += 12) {
            const int bone = res.mtxToBone[i];
            if (!IsBitOn(turned, bone)) {
                continue;
            }
            if (i < res.smoothMtxCount) {
                StoreSmooth(out, res.invModelMtx + 12 * i, worlds[bone]);
            } else {
                StoreRigid(out, worlds[bone]);
            }
        }
        buffer.FlushMappedRange(0, skeleton.blockSize);
        buffer.Unmap();
    }
    for (int i = 0; i < model.shapeCount; i++) {
        const int bone = model.shapes[i].res->bone;
        if (IsBitOn(turned, bone)) {
            WriteShapeBlock(model.shapes[i], worlds[bone], bufferIndex);
        }
    }
}

}  // namespace layout

void SkeletonObj::ClearLocalMtx() { layout::ClearLocalMtx(As<SkeletonData>(*this)); }

size_t SkeletonObj::CalculateBlockBufferSize(nn::gfx::Device*) const {
    const SkeletonData& skeleton = As<const SkeletonData>(*this);
    return AlignUp(skeleton.blockSize, BlockAlignment) * skeleton.bufferCount;
}

size_t SkeletonObj::GetBlockBufferAlignment(nn::gfx::Device*) const { return BlockAlignment; }

}  // namespace g3d
}  // namespace nn
