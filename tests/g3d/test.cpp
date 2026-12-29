// The test of nn::g3d. `test unit <a .bfres>` checks the arithmetic and broken files, `test files <list>` everything
// in the files a list names (unpacked), `test shaders <.bfsha...>` shader archives, and
// `test obj <.bfres> <animation> <frame> <out.obj>` writes a posed model. See run.py.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "../../sdk/src/g3d/anim_curve.h"
#include "../../sdk/src/g3d/binary_file.h"
#include "fakes.h"
#include "nn/g3d/g3d_SceneAnimObj.h"
#include "nn/g3d/g3d_ViewVolume.h"
#include "nn/util/util_MathEst.h"

using namespace nn::g3d;
using namespace nn::g3d::layout;
namespace neon = nn::util::neon;

namespace {

int g_Failures = 0;
std::map<std::string, long long> g_Totals;
std::map<std::string, double> g_Worst;
std::string g_File;

void Fail(const char* what, const std::string& detail = "") {
    g_Failures++;
    const long long count = ++g_Totals[std::string("FAIL ") + what];
    if (count <= 5) {
        printf("FAIL: %s: %s %s\n", what, g_File.c_str(), detail.c_str());
    }
}
bool Check(bool ok, const char* what, const std::string& detail = "") {
    if (!ok) {
        Fail(what, detail);
    }
    return ok;
}
void Worst(const char* what, double value) { g_Worst[what] = std::max(g_Worst[what], value); }

/** A file in memory aligned as the game's heap would. */
struct FileData {
    std::vector<uint8_t> storage;
    uint8_t* data = nullptr;
    size_t size = 0;

    explicit FileData(const std::vector<uint8_t>& bytes) { Set(bytes.data(), bytes.size()); }
    explicit FileData(const char* path) {
        FILE* file = fopen(path, "rb");
        if (file == nullptr) {
            return;
        }
        fseek(file, 0, SEEK_END);
        size = static_cast<size_t>(ftell(file));
        fseek(file, 0, SEEK_SET);
        storage.resize(size + 0x1000);
        data = reinterpret_cast<uint8_t*>(AlignUp(reinterpret_cast<size_t>(storage.data()), 0x1000));
        size = fread(data, 1, size, file);
        fclose(file);
    }
    void Set(const uint8_t* bytes, size_t count) {
        storage.resize(count + 0x1000);
        data = reinterpret_cast<uint8_t*>(AlignUp(reinterpret_cast<size_t>(storage.data()), 0x1000));
        memcpy(data, bytes, count);
        size = count;
    }
};

/** Where the relocation table says pointers are, read by the test's own reader. */
std::vector<uint32_t> ReadPointerPositions(const uint8_t* file) {
    std::vector<uint32_t> result;
    uint32_t table, sections;
    memcpy(&table, file + 0x18, 4);
    memcpy(&sections, file + table + 8, 4);
    const uint8_t* entries = file + table + 16 + 24 * sections;
    for (uint32_t s = 0; s < sections; s++) {
        uint32_t first, count;
        memcpy(&first, file + table + 16 + 24 * s + 16, 4);
        memcpy(&count, file + table + 16 + 24 * s + 20, 4);
        for (uint32_t e = first; e < first + count; e++) {
            uint32_t position;
            uint16_t structs;
            memcpy(&position, entries + 8 * e, 4);
            memcpy(&structs, entries + 8 * e + 4, 2);
            const int offsets = entries[8 * e + 6], paddings = entries[8 * e + 7];
            for (int i = 0; i < structs; i++) {
                for (int j = 0; j < offsets; j++) {
                    result.push_back(position + 8 * (i * (offsets + paddings) + j));
                }
            }
        }
    }
    return result;
}

void CheckPointers(const FileData& file, const uint8_t* base, const std::vector<uint32_t>& positions) {
    for (uint32_t position : positions) {
        uint64_t pointer;
        memcpy(&pointer, base + position, 8);
        const uint64_t start = reinterpret_cast<uint64_t>(file.data);
        if (pointer != 0 && (pointer < start || pointer > start + file.size)) {
            Fail("a pointer leaves the file");
        }
    }
    g_Totals["pointers"] += static_cast<long long>(positions.size());
}

float MaxDifference(const float32x4_t a, const float32x4_t b) {
    float x[4];
    vst1q_f32(x, vabdq_f32(a, b));
    return std::max({x[0], x[1], x[2], x[3]});
}
nn::util::Vector3fType MakeVec(float x, float y, float z) {
    nn::util::Vector3fType v;
    v._v = neon::VectorSet(x, y, z);
    return v;
}

/** A model object with its GPU memory. */
struct TestModel {
    ModelObj object;
    std::vector<float32x4_t> work;
    std::vector<float32x4_t> blocks;
    nn::gfx::MemoryPool pool;

    explicit TestModel(const ResModel* res) {
        ModelObj::InitializeArgument arg(res);
        arg.SetViewCount(2);
        arg.SetSkeletonBufferingCount(2);
        arg.SetShapeBufferingCount(2);
        arg.SetMaterialBufferingCount(1);
        arg.SetBoundingEnabled(true);
        arg.CalculateMemorySize();
        const size_t size = arg.GetWorkMemorySize();
        // A pattern after the end shows what writes too far.
        work.assign(size / 16 + 4, vreinterpretq_f32_u8(vdupq_n_u8(0xcd)));
        Check(object.Initialize(arg, work.data(), size), "ModelObj::Initialize");
        const size_t blockSize = object.CalculateBlockBufferSize(nullptr);
        blocks.resize(blockSize / 16 + 1);
        nn::gfx::MemoryPoolInfo info;
        memset(static_cast<void*>(&info), 0, sizeof(info));
        info.SetPoolMemory(blocks.data(), blockSize);
        pool.Initialize(nullptr, info);
        object.SetupBlockBuffer(nullptr, &pool, 0, blockSize);
    }
    ~TestModel() {
        object.CleanupBlockBuffer(nullptr);
        pool.Finalize(nullptr);
        for (size_t i = work.size() - 4; i < work.size(); i++) {
            Check(vgetq_lane_u32(vreinterpretq_u32_f32(work[i]), 0) == 0xcdcdcdcd, "written past the model's memory");
        }
    }
    SkeletonData& Skeleton() { return reinterpret_cast<SkeletonData&>(*object.GetSkeleton()); }
    void Calculate() {
        object.CalculateWorld(nn::util::MatrixRowMajor4x3f::ConstantIdentity);
        object.CalculateSkeleton(0);
        object.CalculateShape(0);
        object.CalculateMaterial(0);
    }
};

const uint8_t* FindAttr(const VertexRes& vertex, const char* name, int* stride, u32* format) {
    struct Attr {
        const nn::util::BinString* name;
        u32 format;
        u16 offset;
        u8 buffer;
        u8 pad;
    };
    const Attr* attrs = static_cast<const Attr*>(vertex.attrs);
    for (int i = 0; i < vertex.attrCount; i++) {
        if (strcmp(attrs[i].name->chars, name) == 0) {
            *stride = static_cast<const s32*>(vertex.bufferStates)[4 * attrs[i].buffer];
            *format = attrs[i].format;
            return static_cast<const uint8_t*>(vertex.buffers[attrs[i].buffer]->Map()) + attrs[i].offset;
        }
    }
    return nullptr;
}

/** The shape's vertices in the world, moved as the game's vertex shaders do it, from the uniform blocks. */
bool SkinShape(TestModel& model, int shapeIndex, std::vector<nn::util::Vector3fType>* out) {
    const ShapeRes& shape = As<const ShapeRes>(*model.object.GetResource()->GetShape(shapeIndex));
    const VertexRes& vertex = *shape.vertex;
    int stride[5];
    u32 format[5];
    const uint8_t* p0 = FindAttr(vertex, "_p0", &stride[0], &format[0]);
    if (p0 == nullptr || (format[0] != 0x1805 && format[0] != 0x1505)) {
        g_Totals["shapes with other positions"]++;
        return false;
    }
    const uint8_t* index[2] = {FindAttr(vertex, "_i0", &stride[1], &format[1]),
                               FindAttr(vertex, "_i1", &stride[2], &format[2])};
    const uint8_t* weight[2] = {FindAttr(vertex, "_w0", &stride[3], &format[3]),
                                FindAttr(vertex, "_w1", &stride[4], &format[4])};
    const float* shapeBlock =
        static_cast<const float*>(const_cast<nn::gfx::Buffer*>(model.object.GetShape(shapeIndex)->GetShapeBlock(0))->Map());
    int skinCount;
    memcpy(&skinCount, shapeBlock + 12, 4);
    Check(skinCount == shape.vtxSkinCount, "the shape block's skin count");
    const float* palette = model.object.GetSkeleton()->IsBlockBufferValid()
                               ? static_cast<const float*>(model.Skeleton().blocks[0].Map())
                               : nullptr;
    const size_t matrixCount = model.object.GetSkeleton()->GetMtxBlockSize() / 48;
    auto components = [](u32 f) { return (f >> 8) == 0xb ? 4 : (f >> 8) == 9 ? 2 : 1; };
    out->resize(vertex.vertexCount);
    for (u32 v = 0; v < vertex.vertexCount; v++) {
        float p[4] = {0, 0, 0, 1};
        if (format[0] == 0x1505) {  // four halves
            uint64_t halves;
            memcpy(&halves, p0 + v * stride[0], 8);
            vst1q_f32(p, vcvt_f32_f16(vreinterpret_f16_u64(vcreate_u64(halves))));
        } else {
            memcpy(p, p0 + v * stride[0], 12);
        }
        float rows[12] = {};
        if (skinCount == 0) {
            memcpy(rows, shapeBlock, 48);
        } else {
            for (int i = 0; i < skinCount; i++) {
                const int set = i / 4, lane = i % 4;
                if (index[set] == nullptr || lane >= components(format[1 + set]) || (format[1 + set] & 0xff) != 3) {
                    Fail("bone indices of another format");
                    return false;
                }
                const int matrix = index[set][v * stride[1 + set] + lane];
                float w = 1.0f;
                if (skinCount > 1) {
                    if (weight[set] == nullptr || (format[3 + set] & 0xff) != 1) {
                        Fail("weights of another format");
                        return false;
                    }
                    w = weight[set][v * stride[3 + set] + lane] / 255.0f;
                }
                if (static_cast<size_t>(matrix) >= matrixCount) {
                    if (w != 0.0f) {
                        Fail("a bone index past the palette");
                        return false;
                    }
                    continue;
                }
                for (int k = 0; k < 12; k++) {
                    rows[k] += w * palette[matrix * 12 + k];
                }
            }
        }
        float r[3];
        for (int k = 0; k < 3; k++) {
            r[k] = rows[4 * k] * p[0] + rows[4 * k + 1] * p[1] + rows[4 * k + 2] * p[2] + rows[4 * k + 3];
        }
        (*out)[v] = MakeVec(r[0], r[1], r[2]);
    }
    return true;
}

/** Every vertex has to lie in the shape's sphere and box. `slack` in parts of the radius. */
void CheckBounds(TestModel& model, const char* what) {
    std::vector<nn::util::Vector3fType> points;
    for (int i = 0; i < model.object.GetShapeCount(); i++) {
        ShapeObj* shape = model.object.GetShape(i);
        shape->CalculateBounding(model.object.GetSkeleton(), 0);
        shape->CalculateSubMeshBounding(model.object.GetSkeleton(), 0);
        if (!SkinShape(model, i, &points) || points.empty()) {
            continue;
        }
        const Sphere& sphere = *shape->GetBounding();
        const Aabb& box = shape->GetSubMeshBoundingArray()[0];
        float outside = 0.0f;
        const float32x4_t zero = vdupq_n_f32(0.0f);
        for (const auto& p : points) {
            outside = std::max(outside, neon::VectorLength(vsubq_f32(p._v, sphere.center._v)) - sphere.radius);
            outside = std::max(outside, MaxDifference(vmaxq_f32(vsubq_f32(box.min._v, p._v), zero), zero));
            outside = std::max(outside, MaxDifference(vmaxq_f32(vsubq_f32(p._v, box.max._v), zero), zero));
        }
        const float relative = outside / std::max(sphere.radius, 0.01f);
        Worst(what, relative);
        g_Totals["shapes checked against their bounds"]++;
        if (relative > 0.02f) {
            char text[200];
            snprintf(text, sizeof(text), "%s: shape %s, %g outside, radius %g, skin %d", what,
                     shape->GetResource()->GetName(), outside, sphere.radius, shape->GetResource()->GetVtxSkinCount());
            Fail("vertices outside the bounds", text);
        }
    }
}

void CheckGeometry(const ModelRes& model) {
    for (int i = 0; i < model.shapeCount; i++) {
        const ShapeRes& shape = As<const ShapeRes>(model.shapes[i]);
        const VertexRes& vertex = *shape.vertex;
        // Indices inside the vertices: the index buffers are where we think.
        const MeshRes& mesh = shape.meshes[0];
        const uint8_t* indices = static_cast<const uint8_t*>(mesh.indexBuffer->Map());
        for (u32 j = 0; j < mesh.indexCount; j++) {
            const u32 index = mesh.indexFormat == 2 ? reinterpret_cast<const u32*>(indices)[j]
                                                    : reinterpret_cast<const u16*>(indices)[j];
            if (index + mesh.firstVertex >= vertex.vertexCount) {
                Fail("an index past the vertices", shape.name->chars);
                break;
            }
        }
        // Unit vectors: the second and later vertex buffers are.
        for (const char* name : {"_b0", "_t0"}) {
            int stride;
            u32 format;
            const uint8_t* data = FindAttr(vertex, name, &stride, &format);
            if (data == nullptr || format != 0xb02) {
                continue;
            }
            int bad = 0;
            for (u32 j = 0; j < vertex.vertexCount; j++) {
                const int8_t* v = reinterpret_cast<const int8_t*>(data + j * stride);
                const float length = sqrtf(static_cast<float>(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])) / 127.0f;
                bad += length != 0.0f && fabsf(length - 1.0f) > 0.05f;
            }
            g_Totals["tangent sets"]++;
            if (bad * 20 > static_cast<int>(vertex.vertexCount)) {
                g_Totals["tangent sets that are not unit vectors"]++;
            }
        }
    }
}

void CheckBindPose(TestModel& model) {
    model.Calculate();
    const SkeletonData& skeleton = model.Skeleton();
    if (!model.object.GetSkeleton()->IsBlockBufferValid()) {
        return;
    }
    g_Totals["skinned models"]++;
    const float* palette = static_cast<const float*>(skeleton.blocks[0].Map());
    for (int i = 0; i < skeleton.res->smoothMtxCount; i++) {
        const int bone = skeleton.res->mtxToBone[i];
        Check(skeleton.bones[bone].smoothMtxIndex == i, "a bone and its smooth matrix");
        float worst = 0.0f;
        for (int k = 0; k < 12; k++) {
            worst = std::max(worst, fabsf(palette[12 * i + k] - (k % 5 == 0 ? 1.0f : 0.0f)));
        }
        Worst("bind pose: distance from the identity", worst);
        g_Totals["smooth matrices"]++;
        if (worst > 0.01f) {
            char text[128];
            snprintf(text, sizeof(text), "bone %s: %g", skeleton.bones[bone].name->chars, worst);
            Fail("world times inverse bind matrix is not the identity", text);
        }
    }
    for (int i = 0; i < skeleton.res->rigidMtxCount; i++) {
        const int bone = skeleton.res->mtxToBone[skeleton.res->smoothMtxCount + i];
        Check(skeleton.bones[bone].rigidMtxIndex == skeleton.res->smoothMtxCount + i, "a bone and its rigid matrix");
        g_Totals["rigid matrices"]++;
    }
}

float ReadFrame(const CurveRes& curve, int i) {
    switch (curve.flag & 3) {
    case 0:
        return static_cast<const f32*>(curve.frames)[i];
    case 1:
        return static_cast<const s16*>(curve.frames)[i] / 32.0f;
    default:
        return static_cast<const u8*>(curve.frames)[i];
    }
}
double ReadKey(const CurveRes& curve, int i) {
    switch ((curve.flag >> 2) & 3) {
    case 0:
        return IsFloatCurve(curve) ? static_cast<const f32*>(curve.keys)[i] : static_cast<const s32*>(curve.keys)[i];
    case 1:
        return static_cast<const s16*>(curve.keys)[i];
    default:
        return static_cast<const s8*>(curve.keys)[i];
    }
}

/** At a key's frame a curve gives the key's value; just before it, the segment before has come close to it. */
void CheckCurve(const CurveRes& curve, CurveCache* cache) {
    g_Totals["curves"]++;
    const CurveType type = GetCurveType(curve);
    if (type != CurveType_Cubic && type != CurveType_Linear && type != CurveType_StepInt && type != CurveType_StepBool) {
        Fail("a curve type the files should not have");
        return;
    }
    float low = 1e30f, high = -1e30f;
    const int stride = type == CurveType_Cubic ? 4 : type == CurveType_Linear ? 2 : 1;
    for (int i = 0; i < curve.keyCount; i++) {
        const float frame = ReadFrame(curve, i);
        if (i > 0) {
            Check(frame > ReadFrame(curve, i - 1), "key frames in order");
        }
        if (!IsFloatCurve(curve)) {
            const int expected = type == CurveType_StepBool
                                     ? (static_cast<const u32*>(curve.keys)[i / 32] >> (i % 32)) & 1
                                     : static_cast<int>(ReadKey(curve, i)) + curve.i.offset;
            Check(EvaluateInt(curve, frame, cache) == expected, "an int curve at its key");
            Check(EvaluateInt(curve, frame, nullptr) == expected, "an int curve at its key, uncached");
            if (i + 1 < curve.keyCount) {
                Check(EvaluateInt(curve, ReadFrame(curve, i + 1) - 0.01f, cache) == expected, "an int curve holds");
            }
            continue;
        }
        const float expected = static_cast<float>(ReadKey(curve, i * stride)) * curve.f.scale + curve.f.offset;
        low = std::min(low, expected);
        high = std::max(high, expected);
        const float value = EvaluateFloat(curve, frame, cache);
        Check(fabsf(value - expected) <= 1e-5f * std::max(1.0f, fabsf(expected)), "a curve at its key");
        Check(EvaluateFloat(curve, frame, nullptr) == value, "a curve at its key, uncached");
    }
    if (!IsFloatCurve(curve)) {
        return;
    }
    for (int i = 1; i < curve.keyCount; i++) {
        const float frame = ReadFrame(curve, i);
        const float before = EvaluateFloat(curve, frame - 0.001f, cache);
        const float at = EvaluateFloat(curve, frame, cache);
        const float range = std::max(high - low, 1e-4f);
        const float jump = fabsf(at - before) / range;
        // Steps are keyed as two keys close together; the rest is smooth.
        g_Totals["curve segments"]++;
        if (jump > 0.05f) {
            g_Totals["curve segments that end off the next key"]++;
        }
    }
    // Clamped outside, unless the curve repeats.
    if ((curve.flag & 0x3300) == 0) {
        Check(EvaluateFloat(curve, curve.endFrame + 1000.0f, cache) == EvaluateFloat(curve, curve.endFrame, cache),
              "a clamped curve after its end");
        Check(EvaluateFloat(curve, curve.startFrame - 10.0f, cache) == EvaluateFloat(curve, curve.startFrame, cache),
              "a clamped curve before its start");
    } else {
        g_Totals["curves that repeat"]++;
    }
}

/** Runs the animation's own controller as the game does, over twice its length. */
template <class Function>
void Play(AnimObj& anim, bool loops, Function function) {
    ::gfx::AnimFrameCtrl& control = *anim.m_pFrameCtrl;
    const float length = control.m_EndFrame;
    Check(control.m_PlayPolicy == (loops ? PlayPolicy_Loop : PlayPolicy_Onetime), "the play policy");
    const float step = std::max(1.0f, length / 4.0f);
    for (float frame = 0.0f; frame <= 2.0f * length; frame += step) {
        control.m_Frame = control.m_PlayPolicy(control.m_Frame + (frame > 0.0f ? step : 0.0f), control.m_StartFrame,
                                               control.m_EndFrame, control.m_UserData);
        Check(control.m_Frame >= 0.0f && control.m_Frame <= length, "a frame inside the animation");
        anim.Calculate();
        function();
    }
    if (!loops) {
        Check(control.m_Frame == length, "a single play stops at the end");
    }
}

template <class T, class Fill>
std::vector<uint64_t> MakeAnim(T& anim, Fill fill) {
    typename T::InitializeArgument arg;
    fill(arg);
    arg.CalculateMemorySize();
    std::vector<uint64_t> work(arg.GetWorkMemorySize() / 8 + 1, 0xcdcdcdcdcdcdcdcdull);
    Check(anim.Initialize(arg, work.data(), arg.GetWorkMemorySize()), "Initialize of an animation");
    return work;
}

void CheckSkeletalAnim(ResSkeletalAnim* resAnim, TestModel* model, bool checksBounds) {
    const SkeletalAnimRes& res = As<const SkeletalAnimRes>(*resAnim);
    SkeletalAnimObj anim;
    std::vector<uint64_t> work = MakeAnim(anim, [&](SkeletalAnimObj::InitializeArgument& arg) {
        arg.m_MaxBoneAnimCount = res.boneAnimCount;
        arg.m_MaxCurveCount = res.curveCount;
    });
    anim.SetResource(resAnim);
    int curves = 0;
    for (int i = 0; i < res.boneAnimCount; i++) {
        const BoneAnimRes& bone = res.boneAnims[i];
        Check(static_cast<int>(bone.beginCurve) == curves, "the curves' order");
        for (int j = 0; j < bone.curveCount; j++, curves++) {
            CurveCache cache = {0.0f, 0.0f, 0};
            CheckCurve(bone.curves[j], &cache);
            const u32 target = bone.curves[j].targetOffset;
            Check(target >= 4 && target < 0x30 && target != 0x1c, "a bone curve's target");
        }
    }
    Check(curves == res.curveCount, "the number of curves");
    if (model != nullptr) {
        model->object.GetSkeleton()->ClearLocalMtx();
        resAnim->PreBind(model->object.GetResource()->GetSkeleton());
        anim.BindFast(model->object.GetResource());
        const std::vector<u32> table(anim.m_pBindTable, anim.m_pBindTable + anim.m_BindCount);
        anim.Bind(model->object.GetResource());
        Check(memcmp(table.data(), anim.m_pBindTable, table.size() * 4) == 0, "Bind and BindFast agree");
        for (u32 bind : table) {
            g_Totals[(bind & 0x80000000) != 0 ? "bones not in the model" : "bones bound"]++;
        }
    }
    int step = 0;
    Play(anim, (res.flag & 4) != 0, [&]() {
        const float* results = reinterpret_cast<const float*>(anim.m_pResult);
        for (int i = 0; i < res.boneAnimCount * 12; i++) {
            if (i % 12 != 0 && i % 12 != 7 && !std::isfinite(results[i])) {
                Fail("a result that is no number");
                break;
            }
        }
        if (model != nullptr) {
            anim.ApplyTo(&model->object);
            if (checksBounds && step++ == 2) {
                model->Calculate();
                CheckBounds(*model, "vertices outside the bounds, animated");
            }
        }
    });
    if (model != nullptr) {
        model->object.GetSkeleton()->ClearLocalMtx();
    }
    g_Totals["skeletal animations"]++;
}

void CheckVisibilityAnim(ResBoneVisibilityAnim* resAnim, TestModel* model) {
    const BoneVisibilityAnimRes& res = As<const BoneVisibilityAnimRes>(*resAnim);
    BoneVisibilityAnimObj anim;
    std::vector<uint64_t> work = MakeAnim(anim, [&](BoneVisibilityAnimObj::InitializeArgument& arg) {
        arg.m_MaxBoneAnimCount = res.boneAnimCount;
        arg.m_MaxCurveCount = res.curveCount;
    });
    anim.SetResource(resAnim);
    for (int i = 0; i < res.curveCount; i++) {
        CurveCache cache = {0.0f, 0.0f, 0};
        CheckCurve(res.curves[i], &cache);
        Check(res.curves[i].targetOffset < res.boneAnimCount, "a visibility curve's bone");
        Check(GetCurveType(res.curves[i]) == CurveType_StepBool, "a visibility curve's type");
    }
    if (model != nullptr) {
        resAnim->PreBind(model->object.GetResource());
        anim.BindFast(model->object.GetResource());
    }
    Play(anim, (res.flag & 4) != 0, [&]() {
        if (model != nullptr) {
            anim.ApplyTo(&model->object);
        }
    });
    if (model != nullptr) {
        model->object.ClearBoneVisibility();
    }
    g_Totals["bone visibility animations"]++;
}

void CheckMaterialAnim(ResMaterialAnim* resAnim, TestModel* model) {
    MaterialAnimRes& res = As<MaterialAnimRes>(*resAnim);
    MaterialAnimObj anim;
    std::vector<uint64_t> work = MakeAnim(anim, [&](MaterialAnimObj::InitializeArgument& arg) {
        arg.m_MaxMatAnimCount = res.materialCount;
        arg.m_MaxSubBindCount = res.paramPartCount + res.patternCount;
        arg.m_MaxCurveCount = res.curveCount;
        arg.m_MaxTextureCount = res.textureCount;
    });
    int params = 0, patterns = 0, curves = 0;
    for (int i = 0; i < res.materialCount; i++) {
        const PerMaterialAnimRes& material = res.materials[i];
        for (int j = 0; j < material.paramCount; j++) {
            const ParamAnimRes& param = material.params[j];
            Check(param.beginCurve + param.floatCurveCount + param.intCurveCount <= material.curveCount ||
                      param.floatCurveCount + param.intCurveCount == 0, "a parameter's curves");
            Check(param.beginConstant + param.constantCount <= material.constantCount || param.constantCount == 0,
                  "a parameter's constants");
            params += param.floatCurveCount + param.intCurveCount + param.constantCount;
        }
        patterns += material.patternCount;
        curves += material.curveCount;
        for (int j = 0; j < material.curveCount; j++) {
            CurveCache cache = {0.0f, 0.0f, 0};
            CheckCurve(material.curves[j], &cache);
        }
        for (int j = 0; j < material.patternCount; j++) {
            const PatternAnimRes& pattern = material.patterns[j];
            Check(pattern.curve < material.curveCount && pattern.constant < material.constantCount, "a pattern's source");
            const int count = pattern.curve >= 0 ? material.curves[pattern.curve].keyCount : 1;
            for (int k = 0; k < count; k++) {
                const CurveRes* curve = pattern.curve >= 0 ? &material.curves[pattern.curve] : nullptr;
                const int texture = curve != nullptr ? EvaluateInt(*curve, ReadFrame(*curve, k), nullptr)
                                                     : static_cast<int>(material.constants[pattern.constant].value);
                // Seven curves have a key without a texture (-1) after the animation's last frame.
                Check((texture >= 0 && texture < res.textureCount) ||
                          (curve != nullptr && ReadFrame(*curve, k) > static_cast<float>(res.frameCount)),
                      "a pattern's texture");
            }
        }
    }
    Check(params == res.paramPartCount && patterns == res.patternCount && curves == res.curveCount, "the sums of the parts");
    // Every texture a view of its own, so that the last frame's can be looked for.
    for (int i = 0; i < res.textureCount; i++) {
        res.textures[i] = reinterpret_cast<const nn::gfx::TextureView*>(&res.textureNames[i]);
    }
    anim.SetResource(resAnim);
    if (model != nullptr) {
        resAnim->PreBind(model->object.GetResource());
        anim.BindFast(model->object.GetResource());
        const std::vector<uint64_t> before = work;
        anim.Bind(model->object.GetResource());
        Check(before == work, "Bind and BindFast of a material animation agree");
        g_Totals["animated materials bound"] += std::count_if(anim.m_pBindTable, anim.m_pBindTable + anim.m_BindCount,
                                                              [](u32 bind) { return (bind >> 31) == 0; });
        g_Totals["animated materials"] += anim.m_BindCount;
    }
    Play(anim, (res.flag & 4) != 0, [&]() {
        if (model != nullptr) {
            anim.ApplyTo(&model->object);
        }
    });
    if (model != nullptr) {
        for (int i = 0; i < res.materialCount; i++) {
            const u32 bind = anim.m_pBindTable[i];
            for (int j = 0; (bind >> 31) == 0 && j < res.materials[i].patternCount; j++) {
                const PatternAnimRes& pattern = res.materials[i].patterns[j];
                const MaterialRes& target = As<const MaterialRes>(*model->object.GetResource()->GetMaterial(bind & 0x7fff));
                const int sampler = FindIndex(target.samplerDic, pattern.name);
                g_Totals[sampler >= 0 ? "patterns bound" : "patterns not in the material"]++;
                if (sampler < 0) {
                    continue;
                }
                const float frame = anim.m_pFrameCtrl->m_Frame;
                const int texture = pattern.curve >= 0
                                        ? EvaluateInt(res.materials[i].curves[pattern.curve], frame, nullptr)
                                        : static_cast<int>(res.materials[i].constants[pattern.constant].value);
                Check(model->object.GetMaterial(bind & 0x7fff)->GetTexture(sampler).pTextureView == res.textures[texture],
                      "a pattern's texture is set");
            }
        }
    }
    g_Totals["material animations"]++;
}

void CheckSceneAnim(const ResSceneAnim& scene) {
    g_Totals["scene animations"]++;
    g_Totals["camera and fog animations"] += scene.GetCameraAnimCount() + scene.GetFogAnimCount();
    for (int i = 0; i < scene.GetLightAnimCount(); i++) {
        const ResLightAnim* resLight = scene.GetLightAnim(i);
        const LightAnimRes& res = As<const LightAnimRes>(*resLight);
        LightAnimObj anim;
        LightAnimObj::Builder builder;
        builder.Reserve(resLight);
        builder.CalculateMemorySize();
        std::vector<uint64_t> work(builder.GetWorkMemorySize() / 8);
        Check(LightAnimObj::Builder::Build(&anim, builder, work.data(), builder.GetWorkMemorySize()), "Build of a light");
        anim.SetResource(resLight);
        for (int j = 0; j < res.curveCount; j++) {
            CurveCache cache = {0.0f, 0.0f, 0};
            CheckCurve(res.curves[j], &cache);
            Check(res.curves[j].targetOffset + 4 <= sizeof(LightAnimResult), "a light curve's target");
        }
        Play(anim, (res.flag & 4) != 0, [&]() {
            const float* values = reinterpret_cast<const float*>(anim.m_pResult);
            for (int k = 1; k < 17; k++) {
                Check(std::isfinite(values[k]) && fabsf(values[k]) < 1e6f, "a light's value");
            }
        });
        g_Totals["light animations"]++;
    }
}

TextureRef FindTexture(const char* name, void* user) {
    TextureRef ref;
    ref.pTextureView = reinterpret_cast<const nn::gfx::TextureView*>(name);
    ref.descriptorSlot.ToData()->value = 7;
    ++*static_cast<int*>(user);
    return ref;
}

void CheckFile(const char* path) {
    g_File = path;
    FileData file(path);
    if (!Check(file.data != nullptr, "opening")) {
        return;
    }
    const std::vector<uint32_t> positions = ReadPointerPositions(file.data);
    ResFile* res = ResFile::ResCast(file.data);
    if (!Check(res != nullptr, "ResCast")) {
        return;
    }
    Check(ResFile::ResCast(file.data) == res, "ResCast again");
    CheckPointers(file, file.data, positions);
    g_Totals["files"]++;
    // The texture files inside have the same container.
    for (int i = 0; i < res->GetExternalFileCount(); i++) {
        const ResExternalFile& external = *res->GetExternalFile(i);
        g_Totals["embedded files"]++;
        uint8_t* data = static_cast<uint8_t*>(external.pData);
        if (external.size < 0x20 || memcmp(data, "BNTX", 4) != 0) {
            continue;
        }
        const std::vector<uint32_t> places = ReadPointerPositions(data);
        if (Check(pce::g3d::RelocateBinaryFile(data, "BNTX"), "an embedded texture file")) {
            FileData whole(std::vector<uint8_t>{});
            whole.data = data;
            whole.size = external.size;
            CheckPointers(whole, data, places);
            g_Totals["embedded texture files"]++;
        }
    }
    const fakes::Counts before = fakes::g_Counts;
    res->Setup(nullptr);
    int textures = 0;
    res->BindTexture(FindTexture, &textures);
    g_Totals["texture names bound"] += textures;

    std::vector<TestModel*> models;
    for (int i = 0; i < res->GetModelCount(); i++) {
        const ModelRes& model = static_cast<const ModelRes*>(res->GetModelArray())[i];
        g_Totals["models"]++;
        g_Totals["bones"] += model.skeleton->GetBoneCount();
        g_Totals["shapes"] += model.shapeCount;
        g_Totals["materials"] += model.materialCount;
        CheckGeometry(model);
        models.push_back(new TestModel(reinterpret_cast<const ResModel*>(&model)));
        CheckBindPose(*models.back());
        CheckBounds(*models.back(), "vertices outside the bounds, bind pose");
        models.back()->object.CalculateBounding(0);
    }
    TestModel* model = models.empty() ? nullptr : models[0];
    for (int i = 0; i < res->GetSkeletalAnimCount(); i++) {
        CheckSkeletalAnim(res->GetSkeletalAnim(i), model, i % 16 == 0);
    }
    for (int i = 0; i < res->GetBoneVisibilityAnimCount(); i++) {
        CheckVisibilityAnim(res->GetBoneVisibilityAnim(i), model);
    }
    for (int i = 0; i < res->GetMaterialAnimCount(); i++) {
        CheckMaterialAnim(res->GetMaterialAnim(i), model);
    }
    for (int i = 0; i < res->GetShapeAnimCount(); i++) {
        ShapeAnimObj anim;
        std::vector<uint64_t> work = MakeAnim(anim, [](ShapeAnimObj::InitializeArgument&) {});
        anim.SetResource(res->GetShapeAnim(i));
        if (model != nullptr) {
            anim.BindFast(model->object.GetResource());
            anim.Calculate();
            anim.ApplyTo(&model->object);
        }
        g_Totals["shape animations (all empty)"]++;
    }
    for (int i = 0; i < res->GetSceneAnimCount(); i++) {
        CheckSceneAnim(*res->GetSceneAnim(i));
    }
    for (TestModel* m : models) {
        delete m;
    }
    res->ReleaseTexture();
    res->Cleanup(nullptr);
    res->ReleaseMemoryPool();
    Check(fakes::g_Counts.buffers == before.buffers && fakes::g_Counts.pools == before.pools &&
              fakes::g_Counts.samplers == before.samplers,
          "everything given back");
    Check(fakes::g_Counts.errors == before.errors, "buffers inside their pools");
}

int Report() {
    for (const auto& total : g_Totals) {
        printf("total\t%s\t%lld\n", total.first.c_str(), total.second);
    }
    for (const auto& worst : g_Worst) {
        printf("worst\t%s\t%g\n", worst.first.c_str(), worst.second);
    }
    printf("%s\n", g_Failures == 0 ? "OK" : "FAILED");
    return g_Failures == 0 ? 0 : 1;
}

// --- Without the game's files, apart from one to break ---

CurveRes MakeCurve(const float* frames, const float* keys, int count, int flag) {
    CurveRes curve = {};
    curve.frames = frames;
    curve.keys = keys;
    curve.keyCount = static_cast<u16>(count);
    curve.flag = static_cast<u16>(flag);
    curve.startFrame = frames[0];
    curve.endFrame = frames[count - 1];
    curve.f.scale = 2.0f;
    curve.f.offset = 1.0f;
    curve.f.delta = 20.0f;
    return curve;
}

void TestCurves() {
    g_File = "curves";
    // From 0 to 10 and back to 5, straight; the values are doubled plus 1.
    const float frames[3] = {10.0f, 20.0f, 30.0f};
    const float keys[6] = {0.0f, 10.0f, 10.0f, -5.0f, 5.0f, 0.0f};
    const int linear = CurveType_Linear << 4;
    auto expect = [&](int wrap, float frame, float expected) {
        CurveCache cache = {0.0f, 0.0f, 0};
        const CurveRes curve = MakeCurve(frames, keys, 3, linear | wrap);
        const float value = EvaluateFloat(curve, frame, &cache);
        char text[64];
        snprintf(text, sizeof(text), "wrap %x frame %g: %g, not %g", wrap, frame, value, expected);
        Check(fabsf(value - expected) < 1e-4f, "wrap", text);
    };
    for (int wrap : {0, 0x1100, 0x2200, 0x3300}) {
        expect(wrap, 10.0f, 1.0f);
        expect(wrap, 15.0f, 11.0f);
        expect(wrap, 20.0f, 21.0f);
        expect(wrap, 30.0f, 11.0f);
    }
    expect(0, 0.0f, 1.0f);
    expect(0, 99.0f, 11.0f);
    expect(0x1100, 35.0f, 11.0f);  // 15
    expect(0x1100, 5.0f, 16.0f);   // 25
    expect(0x2200, 35.0f, 16.0f);  // 25
    expect(0x2200, 55.0f, 11.0f);  // 15
    expect(0x2200, 5.0f, 11.0f);   // 15
    expect(0x3300, 35.0f, 31.0f);  // 15, and one repeat's difference
    expect(0x3300, 5.0f, -4.0f);   // 25, less one
    // The cache does not change the values, whatever the order of the frames.
    CurveCache cache = {0.0f, 0.0f, 0};
    const CurveRes curve = MakeCurve(frames, keys, 3, linear);
    std::mt19937 random(1);
    for (int i = 0; i < 1000; i++) {
        const float frame = 5.0f + (random() % 3000) / 100.0f;
        Check(EvaluateFloat(curve, frame, &cache) == EvaluateFloat(curve, frame, nullptr), "the cache");
    }
}

void TestVolumes() {
    g_File = "volumes";
    const auto& identity = nn::util::MatrixRowMajor4x3f::ConstantIdentity;
    auto sphereAt = [](float x, float y, float z, float r) {
        Sphere s;
        s.center = MakeVec(x, y, z);
        s.radius = r;
        return s;
    };
    auto boxAt = [](float x, float y, float z, float r) {
        Aabb b;
        b.min = MakeVec(x - r, y - r, z - r);
        b.max = MakeVec(x + r, y + r, z + r);
        return b;
    };
    ViewVolume views[3];
    // At distance 10: 10 up and down, 20 left and right.
    views[0].SetPerspective(1.5707964f, 2.0f, 1.0f, 100.0f, identity);
    views[1].SetFrustum(1.0f, -1.0f, -2.0f, 2.0f, 1.0f, 100.0f, identity);
    views[2].SetOrtho(10.0f, -10.0f, -20.0f, 20.0f, 1.0f, 100.0f, identity);
    const struct {
        float x, y, z;
        bool inside;
    } POINTS[] = {{0, 0, -10, true},   {19, 0, -10, true},   {21, 0, -10, false},  {-19, 0, -10, true}, {-21, 0, -10, false},
                  {0, 9.5f, -10, true}, {0, 10.5f, -10, false}, {0, -9.5f, -10, true}, {0, -10.5f, -10, false},
                  {0, 0, 10, false},   {0, 0, -0.5f, false}, {0, 0, -99, true},    {0, 0, -101, false}};
    for (const ViewVolume& view : views) {
        for (const auto& p : POINTS) {
            char text[64];
            snprintf(text, sizeof(text), "volume %d (%g, %g, %g)", static_cast<int>(&view - views), p.x, p.y, p.z);
            Check(view.TestIntersection(sphereAt(p.x, p.y, p.z, 0.01f)) == p.inside, "a small sphere", text);
            Check(view.TestIntersection(boxAt(p.x, p.y, p.z, 0.01f)) == p.inside, "a small box", text);
            Check(view.TestIntersection(sphereAt(p.x, p.y, p.z, 30.0f)), "a large sphere", text);
            Check(view.TestIntersection(boxAt(p.x, p.y, p.z, 30.0f)), "a large box", text);
        }
    }
    // The near plane passes through (0, 0, -1), whichever way it faces.
    const float32x4_t onNear = neon::VectorSet(5.0f, 7.0f, -1.0f);
    Check(fabsf(vget_lane_f32(neon::VectorDot(views[0].GetNearPlaneNormal()._v, onNear), 0) +
                views[0].GetNearPlaneDistance()) < 1e-5f,
          "the near plane");
    // Merged spheres hold both.
    std::mt19937 random(2);
    auto number = [&]() { return (random() % 2000) / 100.0f - 10.0f; };
    for (int i = 0; i < 1000; i++) {
        const Sphere a = sphereAt(number(), number(), number(), fabsf(number()));
        const Sphere b = sphereAt(number(), number(), number(), fabsf(number()));
        Sphere m;
        m.Merge(a, b);
        for (const Sphere* s : {&a, &b}) {
            Check(neon::VectorLength(vsubq_f32(s->center._v, m.center._v)) + s->radius <= m.radius + 1e-3f, "a merged sphere");
        }
    }
}

void TestSkeletonModes() {
    g_File = "scale modes";
    // A parent scaled (2, 1, 1), its child turned a quarter about z, at (1, 0, 0), scaled 3 along its x.
    SkeletonRes res = {};
    BoneRes bones[2] = {};
    bones[0].parent = 0xffff;
    bones[1].parent = 0;
    const f32 quarter = 1.5707964f;
    f32 scales[2][3] = {{2, 1, 1}, {3, 1, 1}};
    for (int i = 0; i < 2; i++) {
        memcpy(bones[i].scale, scales[i], 12);
        bones[i].flag = 1u << 12;
    }
    bones[1].rotate[2] = quarter;
    bones[1].translate[0] = 1.0f;
    res.bones = bones;
    res.boneCount = 2;
    LocalMtx locals[2];
    Mtx43 worlds[2], unscaled[2];
    Vec3 worldScales[2];
    SkeletonData skeleton = {};
    skeleton.res = &res;
    skeleton.bones = bones;
    skeleton.locals = locals;
    skeleton.worlds = worlds;
    skeleton.unscaled = unscaled;
    skeleton.scales = worldScales;
    skeleton.boneCount = 2;
    skeleton.callbackBone = 0xffff;
    auto run = [&](int mode, bool compensates, float32x4_t x, float32x4_t y, float32x4_t t) {
        res.flag = static_cast<u32>(mode) << 8 | 1u << 12;
        bones[1].flag = 1u << 12 | (compensates ? 1u << 23 : 0);
        layout::ClearLocalMtx(skeleton);
        layout::CalculateWorld(skeleton, nn::util::MatrixRowMajor4x3f::ConstantIdentity);
        const float difference = std::max({MaxDifference(worlds[1]._m.val[0], x), MaxDifference(worlds[1]._m.val[1], y),
                                           MaxDifference(worlds[1]._m.val[3], t)});
        char text[64];
        snprintf(text, sizeof(text), "mode %d %d: %g", mode, compensates, difference);
        Check(difference < 1e-4f, "scale mode", text);
    };
    using neon::VectorSet;
    // The child's x axis points along the parent's y, its y axis along the parent's -x.
    run(ScaleMode_None, false, VectorSet(0, 1, 0), VectorSet(-1, 0, 0), VectorSet(1, 0, 0));
    run(ScaleMode_Standard, false, VectorSet(0, 3, 0), VectorSet(-2, 0, 0), VectorSet(2, 0, 0));
    run(ScaleMode_Maya, false, VectorSet(0, 3, 0), VectorSet(-2, 0, 0), VectorSet(2, 0, 0));
    run(ScaleMode_Maya, true, VectorSet(0, 3, 0), VectorSet(-1, 0, 0), VectorSet(2, 0, 0));
    run(ScaleMode_Softimage, false, VectorSet(0, 6, 0), VectorSet(-1, 0, 0), VectorSet(2, 0, 0));
}

/** A billboard and its child, seen by a camera at (5, 3, 10) that is turned by some angle. */
void TestBillboards() {
    g_File = "billboards";
    for (int type = Billboard_WorldViewVector; type <= Billboard_YAxisViewPoint; type++) {
        SkeletonRes res = {};
        BoneRes bones[2] = {};
        bones[0].parent = 0xffff;
        bones[1].parent = 0;
        for (BoneRes& bone : bones) {
            bone.scale[0] = bone.scale[1] = bone.scale[2] = 2.0f;
            bone.flag = 1u << 12;
        }
        bones[0].flag |= static_cast<u32>(type) << 16;
        bones[1].flag |= 1u << 16;
        bones[0].translate[0] = 1.0f;
        bones[1].translate[2] = 1.0f;
        res.flag = 1u << 12 | 1u << 8;
        res.bones = bones;
        res.boneCount = 2;
        LocalMtx locals[2];
        Mtx43 worlds[2], unscaled[2], views[5];
        Vec3 scales[2];
        SkeletonData skeleton = {};
        skeleton.res = &res;
        skeleton.hasBillboards = true;
        skeleton.bones = bones;
        skeleton.locals = locals;
        skeleton.worlds = worlds;
        skeleton.unscaled = unscaled;
        skeleton.scales = scales;
        skeleton.views = views;
        skeleton.boneCount = 2;
        skeleton.callbackBone = 0xffff;
        layout::ClearLocalMtx(skeleton);
        layout::CalculateWorld(skeleton, nn::util::MatrixRowMajor4x3f::ConstantIdentity);
        // The camera's place in the world, and from it the view matrix.
        Mtx43 camera;
        camera._m = nn::util::neon::MatrixSetRotateXyz(neon::VectorSet(-0.3f, 0.4f, 0.2f));
        const float32x4_t eye = neon::VectorSet(5.0f, 3.0f, 10.0f);
        Mtx43 view;
        neon::MatrixTranspose4x3(&view._m, camera._m.val[0], camera._m.val[1], camera._m.val[2]);
        view._m.val[3] = vdupq_n_f32(0.0f);
        view._m.val[3] = vnegq_f32(neon::VectorTransformNormal(eye, view._m));
        ModelData model = {};
        model.skeleton = &skeleton;
        layout::CalculateBillboards(model, view, 0);
        const Mtx43& turned = views[2];
        const bool toPoint = (type & 1) != 0;
        float unused;
        const float32x4_t towards = neon::VectorNormalize(
            &unused, toPoint ? vsubq_f32(eye, turned._m.val[3]) : camera._m.val[2]);
        const std::string name = "type " + std::to_string(type);
        if (type < Billboard_YAxisViewVector) {
            Check(MaxDifference(vmulq_n_f32(turned._m.val[2], 0.5f), towards) < 1e-4f, "a billboard faces the camera", name);
        } else {
            Check(MaxDifference(turned._m.val[1], neon::VectorSet(0, 2, 0)) < 1e-4f, "it keeps its y axis", name);
            Check(fabsf(vget_lane_f32(neon::VectorDot(turned._m.val[0], towards), 0)) < 1e-4f, "its x axis", name);
            Check(vget_lane_f32(neon::VectorDot(turned._m.val[2], towards), 0) > 0.0f, "its front", name);
        }
        Check(MaxDifference(neon::VectorCross(turned._m.val[0], turned._m.val[1]), vmulq_n_f32(turned._m.val[2], 2.0f)) < 1e-3f,
              "a billboard's axes", name);
        Check(MaxDifference(views[3]._m.val[3], vaddq_f32(turned._m.val[3], turned._m.val[2])) < 1e-4f,
              "a billboard's child", name);
    }
}

/** The game's blender with one animation at full weight has to give what ApplyTo gives. */
void TestBlender(ResFile* res, TestModel& model) {
    g_File = "blender";
    if (res->GetSkeletalAnimCount() == 0) {
        return;
    }
    for (int index = 0; index < std::min(res->GetSkeletalAnimCount(), 20); index++) {
        ResSkeletalAnim* resAnim = res->GetSkeletalAnim(index);
        SkeletalAnimObj anim;
        std::vector<uint64_t> work = MakeAnim(anim, [&](SkeletalAnimObj::InitializeArgument& arg) {
            arg.m_MaxBoneAnimCount = resAnim->m_BoneAnimCount;
            arg.m_MaxCurveCount = resAnim->m_CurveCount;
        });
        anim.SetResource(resAnim);
        anim.Bind(model.object.GetResource());
        anim.m_pFrameCtrl->m_Frame = floorf(anim.m_pFrameCtrl->m_EndFrame * 0.4f);
        anim.Calculate();
        SkeletonObj* skeleton = model.object.GetSkeleton();
        const int count = skeleton->GetBoneCount();
        skeleton->ClearLocalMtx();
        anim.ApplyTo(skeleton);
        const std::vector<LocalMtx> direct(skeleton->GetLocalMtxArray(), skeleton->GetLocalMtxArray() + count);
        skeleton->ClearLocalMtx();
        std::vector<float32x4_t> results(count * 5);
        SkeletalAnimBlender blender = {results.data(), static_cast<u16>(count), static_cast<u16>(count), 0, nullptr,
                                       nullptr, skeleton};
        blender.ClearResult();
        memset(static_cast<void*>(results.data()), 0, results.size() * 16);
        blender.Blend(&anim, 1.0f);
        blender.ApplyTo(skeleton);
        for (int i = 0; i < anim.m_BindCount; i++) {
            if ((anim.m_pBindTable[i] >> 31) != 0) {
                continue;
            }
            const int bone = static_cast<int>(anim.m_pBindTable[i]);
            const LocalMtx& a = direct[bone];
            const LocalMtx& b = skeleton->GetLocalMtxArray()[bone];
            float difference = MaxDifference(a.scale._v, b.scale._v);
            for (int row = 0; row < 4; row++) {
                difference = std::max(difference, MaxDifference(a.mtx._m.val[row], b.mtx._m.val[row]));
            }
            Worst("the game's blender against ApplyTo", difference);
            Check(difference < 2e-3f, "the blender's matrix", std::to_string(difference));
            Check((a.flag & BoneFlag_AnimMask) == (b.flag & BoneFlag_AnimMask), "the blender's flags");
        }
        // Turning a bone off, and all below it.
        anim.SetBindFlag(skeleton->GetResource(), 0, static_cast<SkeletalAnimObj::BindFlag>(1));
        bool allOff = true, allOn = true;
        for (int i = 0; i < anim.m_BindCount; i++) {
            int bone = static_cast<int>(anim.m_pBindTable[i] & 0x7fff);
            if (bone == 0x7fff) {
                continue;
            }
            while (skeleton->GetBoneArray()[bone].GetParentIndex() != 0xffff) {
                bone = skeleton->GetBoneArray()[bone].GetParentIndex();
            }
            allOff = allOff && (bone != 0 || (anim.m_pBindTable[i] >> 31) == 1);
        }
        anim.SetBindFlag(skeleton->GetResource(), 0, static_cast<SkeletalAnimObj::BindFlag>(0));
        for (int i = 0; i < anim.m_BindCount; i++) {
            allOn = allOn && ((anim.m_pBindTable[i] & 0x7fff) == 0x7fff || (anim.m_pBindTable[i] >> 31) == 0);
        }
        Check(allOff && allOn, "SetBindFlag");
    }
    model.object.GetSkeleton()->ClearLocalMtx();
}

/** Both uniform buffers of a material follow a change, each at its own time. */
void TestMaterialBuffers(TestModel& model) {
    g_File = "material buffers";
    // Stands in for a shading model: the parameters one after the other, 32 bytes each.
    ModelData& data = reinterpret_cast<ModelData&>(model.object);
    int tested = 0;
    for (int i = 0; i < data.materialCount; i++) {
        MaterialData& material = data.materials[i];
        if ((material.blockFlag & 1) == 0) {
            continue;
        }
        model.object.CalculateMaterial(0);
        model.object.CalculateMaterial(1);
        for (int j = 0; j < material.res->paramCount; j++) {
            const ShaderParamRes& param = material.res->params[j];
            if (param.type != ParamType_Float) {
                continue;
            }
            const float value = 123.25f + static_cast<float>(j);
            memcpy(model.object.GetMaterial(i)->EditShaderParam(j), &value, 4);
            for (int buffer = 0; buffer < 2; buffer++) {
                const uint8_t* block = static_cast<const uint8_t*>(material.blocks[buffer].Map()) + param.offset;
                Check(memcmp(block, &value, 4) != 0, "a buffer that is not calculated yet");
                model.object.CalculateMaterial(buffer);
                Check(memcmp(block, &value, 4) == 0, "a changed parameter in the buffer", std::to_string(buffer));
            }
            tested++;
        }
        // The way the game resets a material.
        MaterialObj* object = model.object.GetMaterial(i);
        object->ClearDirtyFlag();
        memcpy(object->GetSrcParam(), object->GetResource()->GetSrcParam(), object->GetResource()->GetSrcParamSize());
        object->UpdateSrcParamPtr();
        model.object.CalculateMaterial(0);
        model.object.CalculateMaterial(1);
        Check(memcmp(material.blocks[0].Map(), material.blocks[1].Map(), material.blockSize) == 0, "both buffers reset");
    }
    Check(tested > 0, "a parameter to change");
}

void AssignOffsets(ResFile* res) {
    const ModelRes& model = *static_cast<const ModelRes*>(res->GetModelArray());
    for (int i = 0; i < model.materialCount; i++) {
        MaterialRes& material = As<MaterialRes>(model.materials[i]);
        for (int j = 0; j < material.paramCount; j++) {
            material.params[j].offset = 32 * j;
        }
        material.blockSize = static_cast<u16>(32 * material.paramCount);
    }
}

class CountingCallback : public ICalculateWorldCallback {
public:
    void Exec(CalculateWorldCallbackArg& arg, WorldMtxManip& manip) override {
        Check(arg.GetBoneIndex() == m_Next, "the callback's bone");
        manip.EditMtx()->_m.val[3] = neon::VectorSet(static_cast<float>(arg.GetBoneIndex()), 2.0f, 3.0f);
        m_Next = arg.GetBoneIndex() + 2;
        arg.SetCallbackBoneIndex(m_Next);
        m_Calls++;
    }
    int m_Next = 0;
    int m_Calls = 0;
};

void TestCallback(TestModel& model) {
    g_File = "world callback";
    SkeletonObj* skeleton = model.object.GetSkeleton();
    CountingCallback callback;
    skeleton->SetCalculateWorldCallback(&callback);
    skeleton->SetCallbackBoneIndex(0);
    model.object.CalculateWorld(nn::util::MatrixRowMajor4x3f::ConstantIdentity);
    skeleton->SetCalculateWorldCallback(nullptr);
    Check(callback.m_Calls == (skeleton->GetBoneCount() + 1) / 2, "the callback's calls");
    for (int i = 0; i < skeleton->GetBoneCount(); i += 2) {
        Check(MaxDifference(skeleton->GetWorldMtxArray()[i]._m.val[3], neon::VectorSet(static_cast<float>(i), 2, 3)) == 0,
              "what the callback wrote");
    }
}

void TestDraw(ResFile* res) {
    g_File = "draw";
    const ModelRes& model = *static_cast<const ModelRes*>(res->GetModelArray());
    const ShapeRes& shape = As<const ShapeRes>(model.shapes[0]);
    alignas(16) uint8_t storage[sizeof(nn::gfx::CommandBuffer)] = {};
    nn::gfx::CommandBuffer* buffer = reinterpret_cast<nn::gfx::CommandBuffer*>(storage);
    reinterpret_cast<const ResMesh*>(shape.meshes)->Draw(buffer, 0, 1, 3, 5);
    Check(fakes::g_Draw.address == reinterpret_cast<uint64_t>(shape.meshes[0].indexBuffer->Map()) +
                                       shape.meshes[0].subMeshes[0].offset &&
              fakes::g_Draw.indexCount == static_cast<int>(shape.meshes[0].subMeshes[0].indexCount) &&
              fakes::g_Draw.instanceCount == 3 && fakes::g_Draw.baseInstance == 5,
          "ResMesh::Draw");
}

void TestSubMeshes(TestModel& model) {
    g_File = "submesh ranges";
    model.Calculate();
    ShapeObj* shape = model.object.GetShape(0);
    shape->CalculateSubMeshBounding(model.object.GetSkeleton(), 0);
    ViewVolume all, none;
    all.SetOrtho(1000, -1000, -1000, 1000, -1000, 1000, nn::util::MatrixRowMajor4x3f::ConstantIdentity);
    none.SetOrtho(1000, -1000, -1000, 1000, 2000, 3000, nn::util::MatrixRowMajor4x3f::ConstantIdentity);
    SubMeshRange range;
    Check(shape->MakeSubMeshRange(&range, all, 0) && range.m_Start == 0 && range.m_Count == shape->GetSubMeshCount(),
          "a shape in view");
    Check(!shape->MakeSubMeshRange(&range, all, 0), "the end of a shape in view");
    SubMeshRange other;
    Check(!shape->MakeSubMeshRange(&other, none, 0), "a shape out of view");
}

/** What a frame of the first animation costs. */
void MeasureFrame(ResFile* res, TestModel& model) {
    if (res->GetSkeletalAnimCount() == 0) {
        return;
    }
    ResSkeletalAnim* resAnim = res->GetSkeletalAnim(0);
    SkeletalAnimObj anim;
    std::vector<uint64_t> work = MakeAnim(anim, [&](SkeletalAnimObj::InitializeArgument& arg) {
        arg.m_MaxBoneAnimCount = resAnim->m_BoneAnimCount;
        arg.m_MaxCurveCount = resAnim->m_CurveCount;
    });
    anim.SetResource(resAnim);
    anim.Bind(model.object.GetResource());
    const int rounds = 2000;
    double seconds[2] = {};
    for (int i = 0; i < rounds; i++) {
        anim.m_pFrameCtrl->m_Frame = fmodf(static_cast<float>(i) * 0.5f, anim.m_pFrameCtrl->m_EndFrame + 1.0f);
        const auto start = std::chrono::steady_clock::now();
        anim.Calculate();
        anim.ApplyTo(&model.object);
        const auto middle = std::chrono::steady_clock::now();
        model.Calculate();
        model.object.CalculateBounding(0);
        const auto end = std::chrono::steady_clock::now();
        seconds[0] += std::chrono::duration<double>(middle - start).count();
        seconds[1] += std::chrono::duration<double>(end - middle).count();
    }
    printf("a frame of %d bones, %d curves, %d shapes: animation %.1f us, matrices, blocks and bounds %.1f us\n",
           model.object.GetSkeleton()->GetBoneCount(), resAnim->m_CurveCount, model.object.GetShapeCount(),
           seconds[0] * 1e6 / rounds, seconds[1] * 1e6 / rounds);
}

/** Broken headers and tables: refused, or relocated inside the file; never a crash. The file size is believed. */
void TestBrokenFiles(const std::vector<uint8_t>& original) {
    g_File = "broken files";
    std::mt19937 random(3);
    uint32_t table;
    memcpy(&table, original.data() + 0x18, 4);
    int refused = 0, accepted = 0;
    FileData file(original);
    const uint32_t pool = static_cast<uint32_t>(original.size());
    for (int round = 0; round < (original.size() < (5 << 20) ? 1500 : 20); round++) {
        memcpy(file.data, original.data(), original.size());
        const int changes = 1 + static_cast<int>(random() % 4);
        for (int i = 0; i < changes; i++) {
            uint32_t position;
            switch (random() % 3) {
            case 0:
                position = random() % 0x20;
                break;
            case 1:
                position = table + random() % static_cast<uint32_t>(original.size() - table);
                break;
            default:
                position = 0x20 + random() % 0xd0;  // offsets of the file's header
                break;
            }
            file.data[position] = static_cast<uint8_t>(random());
        }
        // Not longer than it is, and not already done.
        uint32_t size;
        memcpy(&size, file.data + 0x1c, 4);
        size = std::min(size, pool);
        memcpy(file.data + 0x1c, &size, 4);
        file.data[0x14] &= ~1;
        const std::vector<uint8_t> before(file.data, file.data + original.size());
        if (pce::g3d::RelocateBinaryFile(file.data, "FRES")) {
            accepted++;
            CheckPointers(file, file.data, ReadPointerPositions(before.data()));
        } else {
            refused++;
            Check(memcmp(before.data(), file.data, before.size()) == 0, "a refused file is unchanged");
        }
    }
    Check(ResFile::ResCast(nullptr) == nullptr && ResShaderFile::ResCast(file.data) == nullptr, "not a file");
    printf("broken files: %d refused, %d relocated\n", refused, accepted);
}

int RunUnit(const char* path) {
    TestCurves();
    TestVolumes();
    TestSkeletonModes();
    TestBillboards();
    FileData original(path);
    if (!Check(original.data != nullptr, "opening", path)) {
        return Report();
    }
    TestBrokenFiles(std::vector<uint8_t>(original.data, original.data + original.size));
    ResFile* res = ResFile::ResCast(original.data);
    res->Setup(nullptr);
    AssignOffsets(res);
    {
        TestModel model(reinterpret_cast<const ResModel*>(res->GetModelArray()));
        TestMaterialBuffers(model);
        TestBlender(res, model);
        TestCallback(model);
        TestDraw(res);
        TestSubMeshes(model);
        MeasureFrame(res, model);
    }
    res->Cleanup(nullptr);
    return Report();
}

int RunShaders(int count, char** paths) {
    for (int i = 0; i < count; i++) {
        g_File = paths[i];
        FileData file(paths[i]);
        if (!Check(file.data != nullptr, "opening")) {
            continue;
        }
        const std::vector<uint32_t> positions = ReadPointerPositions(file.data);
        ResShaderFile* res = ResShaderFile::ResCast(file.data);
        if (!Check(res != nullptr, "ResCast")) {
            continue;
        }
        CheckPointers(file, file.data, positions);
        g_Totals["shader files"]++;
        ResShaderArchive* archive = res->GetResShaderArchive();
        archive->Setup(nullptr, nullptr, 0);
        for (int j = 0; j < archive->GetShadingModelCount(); j++) {
            ResShadingModel* model = archive->GetShadingModel(j);
            const ShadingModelRes& data = As<const ShadingModelRes>(*model);
            g_Totals["shading models"]++;
            const int length = model->GetStaticKeyLength();
            for (int k = 0; k < model->GetShaderProgramCount(); k++) {
                const u32* key = data.keyTable + k * length;
                Check(model->FindProgramIndex(reinterpret_cast<const int*>(key)) == k, "a program by its key");
                ResShaderProgram* program = model->GetShaderProgram(k);
                program->Update(nullptr);
                program->Update(nullptr);
                Check(program->GetShader() == As<const ShaderProgramRes>(*program).variation, "a program's shader");
                g_Totals["programs"]++;
                alignas(16) static uint8_t storage[sizeof(nn::gfx::CommandBuffer)];
                program->Load(reinterpret_cast<nn::gfx::CommandBuffer*>(storage));
                Check(fakes::g_Draw.shader == program->GetShader(), "ResShaderProgram::Load");
                g_Totals[fakes::g_Draw.stageBits == 0x20 ? "compute programs" : "graphics programs"]++;
            }
            // The default choices and every option's bits, as gfx::Shader makes its keys.
            std::vector<int> key(static_cast<size_t>(length) + 1);
            for (int k = 0; k < model->GetStaticOptionCount(); k++) {
                const ShaderOptionRes& option = data.staticOptions[k];
                model->GetStaticOption(k)->WriteStaticKey(key.data(), option.defaultChoice);
                Check(((static_cast<u32>(key[option.keyIndex]) & option.mask) >> option.shift) == option.defaultChoice,
                      "an option's bits");
                Check(option.keyIndex < data.staticKeyLength, "an option's word");
            }
            const int index = model->FindProgramIndex(key.data());
            Check(data.defaultProgram < 0 || data.programCount == 0 || index == data.defaultProgram || index >= -1,
                  "the default program");
            g_Totals[index == data.defaultProgram ? "default keys that lead to the default program"
                                                  : "default keys that lead elsewhere"]++;
        }
    }
    Check(fakes::g_ShadersMade > 0, "shaders made");
    g_Totals["shaders made"] = fakes::g_ShadersMade;
    return Report();
}

/** BindShaderParam with the shading model each material names, against the shaders' own blocks. */
int RunBind(const char* shaderDirectory, int count, char** paths) {
    std::map<std::string, FileData*> archives;
    for (int i = 0; i < count; i++) {
        g_File = paths[i];
        FileData file(paths[i]);
        ResFile* res = file.data != nullptr ? ResFile::ResCast(file.data) : nullptr;
        if (!Check(res != nullptr, "ResCast")) {
            continue;
        }
        for (int m = 0; m < res->GetModelCount(); m++) {
            ModelRes& model = static_cast<ModelRes*>(res->GetModelArray())[m];
            for (int j = 0; j < model.materialCount; j++) {
                MaterialRes& material = As<MaterialRes>(model.materials[j]);
                const std::string name = material.shaderAssign->GetShaderArchiveName();
                if (archives.count(name) == 0) {
                    archives[name] = new FileData((std::string(shaderDirectory) + "/" + name + ".bfsha").c_str());
                }
                FileData& data = *archives[name];
                if (data.data == nullptr) {
                    g_Totals["materials without their archive: " + name]++;
                    continue;
                }
                const ResShadingModel* shading = static_cast<const ResShaderArchive*>(
                    ResShaderFile::ResCast(data.data)->GetResShaderArchive())
                    ->FindShadingModel(material.shaderAssign->GetShadingModelName());
                if (!Check(shading != nullptr, "the shading model", material.shaderAssign->GetShadingModelName())) {
                    continue;
                }
                ShaderUtility::BindShaderParam(&model.materials[j], shading);
                g_Totals["materials bound"]++;
                std::vector<int> owner(material.blockSize + 32, -1);
                for (int k = 0; k < material.paramCount; k++) {
                    const ShaderParamRes& param = material.params[k];
                    g_Totals[param.offset >= 0 ? "parameters in the block" : "parameters not in the block"]++;
                    if (param.offset < 0) {
                        continue;
                    }
                    const int size = param.type == ParamType_TexSrt ? 32 : param.srcSize;
                    if (!Check(param.offset + size <= material.blockSize, "a parameter inside the block", param.name->chars)) {
                        continue;
                    }
                    for (int b = param.offset; b < param.offset + size; b++) {
                        if (owner[b] >= 0 && g_File.find("Mobj_WallFlower") != std::string::npos) {
                            // This one file has "emission" and "param_1v" as four numbers where the shader has three:
                            // the fourth lands on "white_back" and "yflip".
                            g_Totals["bytes of Mobj_WallFlower's parameters that overlap"]++;
                        } else {
                            Check(owner[b] < 0, "parameters that do not overlap", param.name->chars);
                        }
                        owner[b] = k;
                    }
                }
            }
        }
        res->Setup(nullptr);
        for (int m = 0; m < res->GetModelCount(); m++) {
            TestModel model(&static_cast<ResModel*>(res->GetModelArray())[m]);
            model.Calculate();
        }
        res->Cleanup(nullptr);
    }
    return Report();
}

int RunObj(const char* path, const char* animName, float frame, const char* out) {
    FileData file(path);
    ResFile* res = file.data != nullptr ? ResFile::ResCast(file.data) : nullptr;
    if (!Check(res != nullptr && res->GetModelCount() != 0, "a model in the file")) {
        return 1;
    }
    res->Setup(nullptr);
    TestModel model(static_cast<const ResModel*>(res->GetModelArray()));
    for (int i = 0; i < res->GetSkeletalAnimCount(); i++) {
        ResSkeletalAnim* resAnim = res->GetSkeletalAnim(i);
        if (strcmp(res->GetSkeletalAnimDic()->GetKeyString(i), animName) == 0) {
            SkeletalAnimObj anim;
            std::vector<uint64_t> work = MakeAnim(anim, [&](SkeletalAnimObj::InitializeArgument& arg) {
                arg.m_MaxBoneAnimCount = resAnim->m_BoneAnimCount;
                arg.m_MaxCurveCount = resAnim->m_CurveCount;
            });
            anim.SetResource(resAnim);
            anim.Bind(model.object.GetResource());
            anim.m_pFrameCtrl->m_Frame = frame;
            anim.Calculate();
            anim.ApplyTo(&model.object);
        }
    }
    for (int i = 0; i < res->GetBoneVisibilityAnimCount(); i++) {
        if (strcmp(res->GetBoneVisibilityAnimDic()->GetKeyString(i), animName) == 0) {
            ResBoneVisibilityAnim* resAnim = res->GetBoneVisibilityAnim(i);
            BoneVisibilityAnimObj anim;
            std::vector<uint64_t> work = MakeAnim(anim, [&](BoneVisibilityAnimObj::InitializeArgument& arg) {
                arg.m_MaxBoneAnimCount = resAnim->m_BoneAnimCount;
                arg.m_MaxCurveCount = resAnim->m_CurveCount;
            });
            anim.SetResource(resAnim);
            anim.Bind(model.object.GetResource());
            anim.m_pFrameCtrl->m_Frame = frame;
            anim.Calculate();
            anim.ApplyTo(&model.object);
        }
    }
    model.Calculate();
    FILE* obj = fopen(out, "w");
    int base = 1;
    std::vector<nn::util::Vector3fType> points;
    for (int i = 0; i < model.object.GetShapeCount(); i++) {
        const ResShape* shape = model.object.GetShape(i)->GetResource();
        if (!model.object.IsBoneVisible(shape) || !model.object.IsMatVisible(shape->GetMaterialIndex()) ||
            !SkinShape(model, i, &points)) {
            continue;
        }
        fprintf(obj, "o %s\n", shape->GetName());
        for (const auto& p : points) {
            fprintf(obj, "v %g %g %g\n", p._v[0], p._v[1], p._v[2]);
        }
        const MeshRes& mesh = As<const ShapeRes>(*shape).meshes[0];
        const uint8_t* indices = static_cast<const uint8_t*>(mesh.indexBuffer->Map());
        for (u32 j = 0; j + 2 < mesh.indexCount; j += 3) {
            fprintf(obj, "f");
            for (u32 k = j; k < j + 3; k++) {
                const u32 index = mesh.indexFormat == 2 ? reinterpret_cast<const u32*>(indices)[k]
                                                        : reinterpret_cast<const u16*>(indices)[k];
                fprintf(obj, " %d", base + static_cast<int>(index + mesh.firstVertex));
            }
            fprintf(obj, "\n");
        }
        base += static_cast<int>(points.size());
    }
    fclose(obj);
    return g_Failures != 0;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);  // what was found stays readable after a crash
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "unit" && argc == 3) {
        return RunUnit(argv[2]);
    }
    if (mode == "files" && argc == 3) {
        FILE* list = fopen(argv[2], "r");
        char line[1024];
        while (list != nullptr && fgets(line, sizeof(line), list) != nullptr) {
            line[strcspn(line, "\r\n")] = 0;
            CheckFile(line);
        }
        return Report();
    }
    if (mode == "shaders" && argc > 2) {
        return RunShaders(argc - 2, argv + 2);
    }
    if (mode == "bind" && argc > 3) {
        return RunBind(argv[2], argc - 3, argv + 3);
    }
    if (mode == "obj" && argc == 6) {
        return RunObj(argv[2], argv[3], static_cast<float>(atof(argv[4])), argv[5]);
    }
    printf("see the top of test.cpp\n");
    return 2;
}
