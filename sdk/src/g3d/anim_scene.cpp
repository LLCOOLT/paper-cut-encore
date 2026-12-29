// nn::g3d's scene animations: lights, cameras and fog. They belong to no model: the game reads their result.

#include "anim_curve.h"
#include "nn/g3d/g3d_SceneAnimObj.h"

namespace nn {
namespace g3d {

using namespace layout;

namespace {

/** A camera's result, in the order of its base values. */
struct CameraResult {
    f32 nearClip, farClip, aspect, fovy;
    f32 position[3];
    f32 aimOrRotation[3];
    f32 twist;
};
static_assert(sizeof(CameraResult) == 0x2c, "CameraResult layout");
struct FogResult {
    f32 distAttn[2];
    f32 color[3];
};
static_assert(sizeof(FogResult) == 0x14, "FogResult layout");

/** The builders are alike but private, each to its class. */
struct BuilderData {
    s32 curveCount;
    bool hasLoop;
    bool isBuilt;
    size_t workMemorySize;
    size_t workMemoryAlignment;
    LightAnimObj::Builder::MemoryBlock blocks[2];
};
static_assert(sizeof(BuilderData) == sizeof(LightAnimObj::Builder), "BuilderData layout");

template <class Result>
struct SceneMemory {
    Result* result;
    CurveCache* caches;
    size_t size;

    SceneMemory(void* base, s32 curveCount) {
        WorkMemory memory(base);
        result = memory.Take<Result>(1);
        caches = curveCount > 0 ? memory.Take<CurveCache>(curveCount) : nullptr;
        size = AlignUp(memory.GetUsed(), 8);
    }
};

template <class Result, class Builder>
void CalculateBuilder(Builder& builder) {
    BuilderData& data = As<BuilderData>(builder);
    data.workMemorySize = SceneMemory<Result>(nullptr, data.curveCount).size;
    data.workMemoryAlignment = 8;
}

template <class Result, class Object, class Builder>
bool BuildObject(Object* object, const Builder& builder, void* buffer, size_t size) {
    const BuilderData& data = As<const BuilderData>(builder);
    const SceneMemory<Result> memory(buffer, data.curveCount);
    if (memory.size > size) {
        return false;
    }
    object->m_pFrameCtrl = &object->m_DefaultFrameCtrl;
    object->m_pBufferPtr = buffer;
    object->m_pResult = reinterpret_cast<LightAnimResult*>(memory.result);
    object->m_pRes = nullptr;
    memset(static_cast<void*>(memory.result), 0, sizeof(Result));
    SetCaches(object->m_Context, memory.caches, data.curveCount);
    return true;
}

template <class Res>
void CalculateCurves(AnimObj& anim, const Res& res) {
    f32 frame;
    if (!AdvanceContext(anim, &frame)) {
        return;
    }
    CurveCache* caches = GetCaches(anim.m_Context);
    for (int i = 0; i < res.curveCount; i++) {
        const u32 value = EvaluateBits(res.curves[i], frame, caches != nullptr ? caches + i : nullptr);
        memcpy(reinterpret_cast<u8*>(anim.m_pResult) + res.curves[i].targetOffset, &value, sizeof(value));
    }
}

template <class Res>
void ResetSceneAnim(AnimObj& anim, const Res& res) {
    ResetAnim(anim, res.frameCount, (res.flag & AnimFlag_Loop) != 0, res.curveCount);
}

}  // namespace

/** Only the fields the light's type has are in its data, one after the other; the others stay as they are. */
void ResLightAnim::Initialize(LightAnimResult* pResult) const {
    const LightAnimRes& res = As<const LightAnimRes>(*this);
    static const struct {
        u8 flagBit;
        u8 offset;
        u8 words;
    } FIELDS[] = {
        {9, offsetof(LightAnimResult, enable), 1},    {10, offsetof(LightAnimResult, pos), 3},
        {11, offsetof(LightAnimResult, aim), 3},      {12, offsetof(LightAnimResult, distAttn), 2},
        {13, offsetof(LightAnimResult, angleAttn), 2}, {14, offsetof(LightAnimResult, color), 3},
        {15, offsetof(LightAnimResult, color) + 12, 3},
    };
    const u32* base = res.base;
    for (const auto& field : FIELDS) {
        if ((res.flag & (1u << field.flagBit)) != 0) {
            memcpy(reinterpret_cast<u8*>(pResult) + field.offset, base, field.words * sizeof(u32));
            base += field.words;
        }
    }
}

void LightAnimObj::Builder::CalculateMemorySize() { CalculateBuilder<LightAnimResult>(*this); }
bool LightAnimObj::Builder::Build(LightAnimObj* pObj, const Builder& builder, void* buffer, size_t size) {
    return BuildObject<LightAnimResult>(pObj, builder, buffer, size);
}
void LightAnimObj::SetResource(const ResLightAnim* pRes) {
    m_pRes = pRes;
    ResetSceneAnim(*this, As<const LightAnimRes>(*pRes));
    memset(static_cast<void*>(m_pResult), 0, sizeof(LightAnimResult));
    pRes->Initialize(m_pResult);
}
void LightAnimObj::Reserved1() {}
void LightAnimObj::Calculate() {
    if (m_pRes != nullptr) {
        CalculateCurves(*this, As<const LightAnimRes>(*m_pRes));
    }
}

// The game's files have no camera and no fog animations.

void CameraAnimObj::Builder::CalculateMemorySize() { CalculateBuilder<CameraResult>(*this); }
bool CameraAnimObj::Builder::Build(CameraAnimObj* pObj, const Builder& builder, void* buffer, size_t size) {
    return BuildObject<CameraResult>(pObj, builder, buffer, size);
}
void CameraAnimObj::SetResource(const ResCameraAnim* pRes) {
    const CameraAnimRes& res = As<const CameraAnimRes>(*pRes);
    m_pRes = pRes;
    ResetSceneAnim(*this, res);
    memcpy(static_cast<void*>(m_pResult), res.base, sizeof(CameraResult));
}
void CameraAnimObj::Reserved1() {}
void CameraAnimObj::Calculate() {
    if (m_pRes != nullptr) {
        CalculateCurves(*this, As<const CameraAnimRes>(*m_pRes));
    }
}

void FogAnimObj::Builder::CalculateMemorySize() { CalculateBuilder<FogResult>(*this); }
bool FogAnimObj::Builder::Build(FogAnimObj* pObj, const Builder& builder, void* buffer, size_t size) {
    return BuildObject<FogResult>(pObj, builder, buffer, size);
}
void FogAnimObj::SetResource(const ResFogAnim* pRes) {
    const FogAnimRes& res = As<const FogAnimRes>(*pRes);
    m_pRes = pRes;
    ResetSceneAnim(*this, res);
    memcpy(static_cast<void*>(m_pResult), res.base, sizeof(FogResult));
}
void FogAnimObj::Reserved1() {}
void FogAnimObj::Calculate() {
    if (m_pRes != nullptr) {
        CalculateCurves(*this, As<const FogAnimRes>(*m_pRes));
    }
}

}  // namespace g3d
}  // namespace nn
