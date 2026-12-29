// nn::g3d's animations of a model: skeletal, bone visibility, material and shape.
//
// Each object has its bind table (the header of ModelAnimObj has its format), the values it evaluates to and a cache
// per curve in the work memory Initialize is given.

#include "anim_curve.h"

namespace nn {
namespace util {
namespace detail {
extern const u32 AngleIndexHalfRound;
struct SinCosSample {
    float cosValue;
    float sinValue;
    float cosDelta;
    float sinDelta;
};
extern const SinCosSample SinCosSampleTable[];
extern const float FloatPi;
}  // namespace detail
}  // namespace util

namespace g3d {

using namespace layout;

namespace {

const u32 NotBound = 0x7fff;
/** The target is left alone: it was not found, or SetBindFlag turned it off. */
const u32 BindBit_Off = 0x80000000;

BindResult MakeResult(int found, int count) {
    // Bit 0: something was found, bit 1: something was not. The game does not look.
    const u32 flags = (found != 0 ? 1u : 0u) | (found != count ? 2u : 0u);
    BindResult result;
    memcpy(static_cast<void*>(&result), &flags, sizeof(flags));
    return result;
}

/** What Initialize made room for, kept in the gap after the object's flags. */
u16& MaxBindCount(ModelAnimObj& anim) { return reinterpret_cast<u16&>(anim.pad_62); }

u32* EditBindTable(ModelAnimObj& anim) { return const_cast<u32*>(anim.m_pBindTable); }

void InitializeBase(ModelAnimObj& anim, void* buffer, u32* bindTable, int maxBindCount, void* result,
                    CurveCache* caches, int maxCurveCount) {
    anim.m_pFrameCtrl = &anim.m_DefaultFrameCtrl;
    anim.m_pBufferPtr = buffer;
    anim.m_pResult = static_cast<LightAnimResult*>(result);
    anim.m_pBindTable = bindTable;
    anim.m_BindCount = 0;
    anim.m_Flag = 0;
    MaxBindCount(anim) = static_cast<u16>(maxBindCount);
    SetCaches(anim.m_Context, caches, maxCurveCount);
}

/** Forgets the binding; false when the object was made for fewer targets than `count`. */
bool ResetBinding(ModelAnimObj& anim, int count) {
    anim.m_Flag &= ~1;
    anim.m_BindCount = 0;
    return count <= MaxBindCount(anim);
}

/** Fills the bind table: `find` gives each target's index in the model, or -1. */
template <class Function>
void BindTargets(ModelAnimObj& anim, int count, Function find) {
    if (count > MaxBindCount(anim)) {
        return;
    }
    u32* table = EditBindTable(anim);
    for (int i = 0; i < count; i++) {
        const int index = find(i);
        table[i] = index >= 0 ? static_cast<u32>(index) : NotBound | BindBit_Off;
    }
    anim.m_BindCount = static_cast<u16>(count);
    anim.m_Flag |= 1;
    InvalidateContext(anim);
}

inline int FromResIndex(u16 index) { return index != UnboundIndex ? index : -1; }

template <class Function>
BindResult PreBindTargets(u16* table, int count, Function find) {
    int found = 0;
    for (int i = 0; i < count; i++) {
        const int index = find(i);
        table[i] = index >= 0 ? static_cast<u16>(index) : UnboundIndex;
        found += index >= 0;
    }
    return MakeResult(found, count);
}

inline CurveCache* CacheAt(CurveCache* caches, int index) { return caches != nullptr ? caches + index : nullptr; }

}  // namespace

// --- Skeletal ---

namespace {

/** The result for a bone; the curves' target offsets and the blender (skeletal_anim_blender.cpp) use this layout. */
struct alignas(16) BoneResult {  // the blender loads `rotate` whole
    u32 flag;
    f32 scale[3];
    f32 translate[3];  // 0x10
    u32 pad_1c;
    f32 rotate[4];     // 0x20
};
static_assert(sizeof(BoneResult) == 0x30, "BoneResult layout");

struct SkeletalMemory {
    BoneResult* results;
    u32* bindTable;
    CurveCache* caches;
    size_t size;

    SkeletalMemory(void* base, const SkeletalAnimObj::InitializeArgument& arg) {
        WorkMemory memory(base);
        results = memory.Take<BoneResult>(arg.m_MaxBoneAnimCount);
        bindTable = memory.Take<u32>(arg.m_MaxBoneAnimCount);
        caches = arg.m_MaxCurveCount > 0 ? memory.Take<CurveCache>(arg.m_MaxCurveCount) : nullptr;
        size = AlignUp(memory.GetUsed() + 1, 8);  // never 0: the game allocates and frees it
    }
};

const SkeletalAnimRes& GetRes(const SkeletalAnimObj& anim) { return As<const SkeletalAnimRes>(*anim.m_pRes); }

void SetBasePose(BoneResult* result, const BoneAnimRes& bone, bool isQuaternion) {
    result->flag = bone.flag & BoneFlag_AnimMask;
    result->pad_1c = 0;
    // Every animation of the game has all three; the others are what an identity is.
    const f32* base = bone.base;
    for (int i = 0; i < 3; i++) {
        result->scale[i] = (bone.flag & BaseFlag_Scale) != 0 ? base[i] : 1.0f;
    }
    base += (bone.flag & BaseFlag_Scale) != 0 ? 3 : 0;
    for (int i = 0; i < 4; i++) {
        result->rotate[i] = (bone.flag & BaseFlag_Rotate) != 0 ? base[i] : (i == 3 && isQuaternion ? 1.0f : 0.0f);
    }
    base += (bone.flag & BaseFlag_Rotate) != 0 ? 4 : 0;
    for (int i = 0; i < 3; i++) {
        result->translate[i] = (bone.flag & BaseFlag_Translate) != 0 ? base[i] : 0.0f;
    }
}

}  // namespace

BindResult ResSkeletalAnim::PreBind(const ResSkeleton* pSkeleton) {
    SkeletalAnimRes& res = As<SkeletalAnimRes>(*this);
    res.boundSkeleton = pSkeleton;
    return PreBindTargets(res.bindTable, res.boneAnimCount,
                          [&](int i) { return FindIndex(pSkeleton->GetBoneDic(), res.boneAnims[i].name); });
}

void SkeletalAnimObj::InitializeArgument::CalculateMemorySize() {
    m_WorkMemorySize = SkeletalMemory(nullptr, *this).size;
    m_WorkMemoryAlignment = 8;
}

bool SkeletalAnimObj::Initialize(const InitializeArgument& arg, void* pBuffer, size_t bufferSize) {
    const SkeletalMemory memory(pBuffer, arg);
    if (memory.size > bufferSize) {
        return false;
    }
    InitializeBase(*this, pBuffer, memory.bindTable, arg.m_MaxBoneAnimCount, memory.results, memory.caches,
                   arg.m_MaxCurveCount);
    m_pRes = nullptr;
    return true;
}

void SkeletalAnimObj::SetResource(const ResSkeletalAnim* pRes) {
    const SkeletalAnimRes& res = As<const SkeletalAnimRes>(*pRes);
    if (!ResetBinding(*this, res.boneAnimCount)) {
        return;
    }
    m_pRes = pRes;
    ResetAnim(*this, res.frameCount, (res.flag & AnimFlag_Loop) != 0, res.curveCount);
    BoneResult* results = reinterpret_cast<BoneResult*>(m_pResult);
    for (int i = 0; i < res.boneAnimCount; i++) {
        SetBasePose(&results[i], res.boneAnims[i], (res.flag & BoneFlag_RotateModeMask) == 0);
    }
}

void SkeletalAnimObj::Reserved1() {}

void SkeletalAnimObj::Calculate() {
    f32 frame;
    if (m_pRes == nullptr || !AdvanceContext(*this, &frame)) {
        return;
    }
    const SkeletalAnimRes& res = GetRes(*this);
    BoneResult* results = reinterpret_cast<BoneResult*>(m_pResult);
    CurveCache* caches = GetCaches(m_Context);
    // Unbound, all of them are evaluated.
    const int bindCount = m_BindCount;
    for (int i = 0; i < res.boneAnimCount; i++) {
        if (i < bindCount && (m_pBindTable[i] & BindBit_Off) != 0) {
            continue;
        }
        const BoneAnimRes& bone = res.boneAnims[i];
        u8* target = reinterpret_cast<u8*>(&results[i]);
        for (int j = 0; j < bone.curveCount; j++) {
            const CurveRes& curve = bone.curves[j];
            const f32 value = EvaluateFloat(curve, frame, CacheAt(caches, bone.beginCurve + j));
            memcpy(target + curve.targetOffset, &value, sizeof(value));
        }
    }
}

void SkeletalAnimObj::Bind(const ResModel* pModel) {
    const SkeletalAnimRes& res = GetRes(*this);
    const ResDic* bones = pModel->GetSkeleton()->GetBoneDic();
    BindTargets(*this, res.boneAnimCount, [&](int i) { return FindIndex(bones, res.boneAnims[i].name); });
}

void SkeletalAnimObj::Bind(const ModelObj* pModel) { Bind(pModel->GetResource()); }

/** With the indices of PreBind, when that was for this model. */
void SkeletalAnimObj::BindFast(const ResModel* pModel) {
    const SkeletalAnimRes& res = GetRes(*this);
    if (res.boundSkeleton != pModel->GetSkeleton()) {
        Bind(pModel);
        return;
    }
    BindTargets(*this, res.boneAnimCount, [&](int i) { return FromResIndex(res.bindTable[i]); });
}

void SkeletalAnimObj::SetBindFlag(const ResSkeleton* pSkeleton, int boneIndex, BindFlag flag) {
    // 0 binds the bones again, 1 turns them off.
    const SkeletonRes& skeleton = As<const SkeletonRes>(*pSkeleton);
    u32* table = EditBindTable(*this);
    for (int i = 0; i < m_BindCount; i++) {
        const u32 target = table[i] & NotBound;
        if (target == NotBound) {
            continue;
        }
        int bone = static_cast<int>(target);
        while (bone != boneIndex && skeleton.bones[bone].parent != ResBone::InvalidIndex) {
            bone = skeleton.bones[bone].parent;
        }
        if (bone == boneIndex) {
            table[i] = static_cast<int>(flag) != 0 ? target | BindBit_Off : target;
        }
    }
    InvalidateContext(*this);
}

void SkeletalAnimObj::ApplyTo(ModelObj* pModel) const { ApplyTo(pModel->GetSkeleton()); }

namespace {

/** The sine and cosine of `radian` from the SDK's table, as the blender reads it. */
inline void SinCosTable(f32 radian, f32* sine, f32* cosine) {
    using namespace nn::util::detail;
    const u32 angle =
        static_cast<u32>(static_cast<s64>(radian * (static_cast<f32>(AngleIndexHalfRound) / FloatPi)));
    const SinCosSample& sample = SinCosSampleTable[angle >> 24];
    const f32 rest = static_cast<f32>(angle & 0xffffff) / 0x1000000;
    *sine = sample.sinValue + sample.sinDelta * rest;
    *cosine = sample.cosValue + sample.cosDelta * rest;
}

void SetRotationEuler(float32x4x4_t* mtx, const f32* rotate) {
    using nn::util::neon::VectorSet;
    f32 sx, cx, sy, cy, sz, cz;
    SinCosTable(rotate[0], &sx, &cx);
    SinCosTable(rotate[1], &sy, &cy);
    SinCosTable(rotate[2], &sz, &cz);
    mtx->val[0] = VectorSet(cy * cz, cy * sz, -sy);
    mtx->val[1] = VectorSet(sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy);
    mtx->val[2] = VectorSet(sx * sz + sy * (cx * cz), sy * (cx * sz) - sx * cz, cx * cy);
}

void SetRotationQuaternion(float32x4x4_t* mtx, const f32* q) {
    using nn::util::neon::VectorSet;
    const f32 x2 = q[0] + q[0], y2 = q[1] + q[1], z2 = q[2] + q[2];
    const f32 xx = q[0] * x2, yy = q[1] * y2, zz = q[2] * z2;
    const f32 xy = q[0] * y2, xz = q[0] * z2, yz = q[1] * z2;
    const f32 xw = q[3] * x2, yw = q[3] * y2, zw = q[3] * z2;
    mtx->val[0] = VectorSet(1.0f - yy - zz, xy + zw, xz - yw);
    mtx->val[1] = VectorSet(xy - zw, 1.0f - xx - zz, yz + xw);
    mtx->val[2] = VectorSet(xz + yw, yz - xw, 1.0f - xx - yy);
}

}  // namespace

void SkeletalAnimObj::ApplyTo(SkeletonObj* skeleton) const {
    if (m_pRes == nullptr) {
        return;
    }
    const bool isQuaternion = (GetRes(*this).flag & BoneFlag_RotateModeMask) == 0;
    const BoneResult* results = reinterpret_cast<const BoneResult*>(m_pResult);
    LocalMtx* locals = skeleton->GetLocalMtxArray();
    for (int i = 0; i < m_BindCount; i++) {
        const u32 bind = m_pBindTable[i];
        if ((bind & BindBit_Off) != 0) {
            continue;
        }
        const BoneResult& result = results[i];
        LocalMtx& local = locals[bind & NotBound];
        local.flag = (local.flag & ~BoneFlag_AnimMask) | (result.flag & BoneFlag_AnimMask);
        local.scale._v = LoadFloat3(result.scale);
        if (isQuaternion) {
            SetRotationQuaternion(&local.mtx._m, result.rotate);
        } else {
            SetRotationEuler(&local.mtx._m, result.rotate);
        }
        local.mtx._m.val[3] = LoadFloat3(result.translate);
    }
}

// --- Bone visibility ---

namespace {

struct VisibilityMemory {
    u32* bindTable;
    u32* results;  // a bit per bone
    CurveCache* caches;
    size_t size;

    VisibilityMemory(void* base, const BoneVisibilityAnimObj::InitializeArgument& arg) {
        WorkMemory memory(base);
        bindTable = memory.Take<u32>(arg.m_MaxBoneAnimCount);
        results = memory.Take<u32>((arg.m_MaxBoneAnimCount + 31) / 32);
        caches = arg.m_MaxCurveCount > 0 ? memory.Take<CurveCache>(arg.m_MaxCurveCount) : nullptr;
        size = AlignUp(memory.GetUsed() + 1, 8);  // never 0: the game allocates and frees it
    }
};

const BoneVisibilityAnimRes& GetRes(const BoneVisibilityAnimObj& anim) {
    return As<const BoneVisibilityAnimRes>(*anim.m_pRes);
}

}  // namespace

BindResult ResBoneVisibilityAnim::PreBind(const ResModel* pModel) {
    BoneVisibilityAnimRes& res = As<BoneVisibilityAnimRes>(*this);
    res.boundModel = pModel;
    const ResDic* bones = pModel->GetSkeleton()->GetBoneDic();
    return PreBindTargets(res.bindTable, res.boneAnimCount, [&](int i) { return FindIndex(bones, res.names[i]); });
}

void BoneVisibilityAnimObj::InitializeArgument::CalculateMemorySize() {
    m_WorkMemorySize = VisibilityMemory(nullptr, *this).size;
    m_WorkMemoryAlignment = 8;
}

bool BoneVisibilityAnimObj::Initialize(const InitializeArgument& arg, void* pBuffer, size_t bufferSize) {
    const VisibilityMemory memory(pBuffer, arg);
    if (memory.size > bufferSize) {
        return false;
    }
    InitializeBase(*this, pBuffer, memory.bindTable, arg.m_MaxBoneAnimCount, memory.results, memory.caches,
                   arg.m_MaxCurveCount);
    m_pRes = nullptr;
    return true;
}

void BoneVisibilityAnimObj::SetResource(const ResBoneVisibilityAnim* pRes) {
    const BoneVisibilityAnimRes& res = As<const BoneVisibilityAnimRes>(*pRes);
    if (!ResetBinding(*this, res.boneAnimCount)) {
        return;
    }
    m_pRes = pRes;
    ResetAnim(*this, res.frameCount, (res.flag & AnimFlag_Loop) != 0, res.curveCount);
    if (res.boneAnimCount != 0) {
        memcpy(m_pResult, res.base, sizeof(u32) * ((res.boneAnimCount + 31) / 32));
    }
}

void BoneVisibilityAnimObj::Reserved1() {}

void BoneVisibilityAnimObj::Calculate() {
    f32 frame;
    if (m_pRes == nullptr || !AdvanceContext(*this, &frame)) {
        return;
    }
    const BoneVisibilityAnimRes& res = GetRes(*this);
    u32* results = reinterpret_cast<u32*>(m_pResult);
    CurveCache* caches = GetCaches(m_Context);
    for (int i = 0; i < res.curveCount; i++) {
        const CurveRes& curve = res.curves[i];
        // Here the target is a bone, not an offset.
        SetBit(results, static_cast<int>(curve.targetOffset), EvaluateInt(curve, frame, CacheAt(caches, i)) != 0);
    }
}

void BoneVisibilityAnimObj::Bind(const ResModel* pModel) {
    const BoneVisibilityAnimRes& res = GetRes(*this);
    const ResDic* bones = pModel->GetSkeleton()->GetBoneDic();
    BindTargets(*this, res.boneAnimCount, [&](int i) { return FindIndex(bones, res.names[i]); });
}

void BoneVisibilityAnimObj::Bind(const ModelObj* pModel) { Bind(pModel->GetResource()); }

void BoneVisibilityAnimObj::BindFast(const ResModel* pModel) {
    const BoneVisibilityAnimRes& res = GetRes(*this);
    if (res.boundModel != pModel) {
        Bind(pModel);
        return;
    }
    BindTargets(*this, res.boneAnimCount, [&](int i) { return FromResIndex(res.bindTable[i]); });
}

void BoneVisibilityAnimObj::ApplyTo(ModelObj* pModel) const {
    const u32* results = reinterpret_cast<const u32*>(m_pResult);
    for (int i = 0; i < m_BindCount; i++) {
        if ((m_pBindTable[i] & BindBit_Off) == 0) {
            pModel->SetBoneVisibility(static_cast<int>(m_pBindTable[i] & NotBound), IsBitOn(results, i));
        }
    }
}

// --- Material ---

namespace {

struct MaterialMemory {
    const nn::gfx::TextureView** textures;
    nn::gfx::DescriptorSlot* slots;
    u32* bindTable;
    u32* results;  // one per curve
    CurveCache* caches;
    u16* subBinds;  // all materials' parameters, then all their patterns: the index in the material
    size_t size;

    MaterialMemory(void* base, const MaterialAnimObj::InitializeArgument& arg) {
        WorkMemory memory(base);
        textures = memory.Take<const nn::gfx::TextureView*>(arg.m_MaxTextureCount);
        slots = memory.Take<nn::gfx::DescriptorSlot>(arg.m_MaxTextureCount);
        bindTable = memory.Take<u32>(arg.m_MaxMatAnimCount);
        results = memory.Take<u32>(arg.m_MaxCurveCount);
        caches = arg.m_MaxCurveCount > 0 ? memory.Take<CurveCache>(arg.m_MaxCurveCount) : nullptr;
        subBinds = memory.Take<u16>(arg.m_MaxSubBindCount);
        size = AlignUp(memory.GetUsed() + 1, 8);  // never 0: the game allocates and frees it
    }
};

/** The members of MaterialAnimObj the game does not see: 0x70 and 0x84. */
struct MaterialAnimExtra {
    u16* subBinds;
    s32 maxSubBindCount;
    s32 maxTextureCount;
};
MaterialAnimExtra& GetExtra(MaterialAnimObj& anim) {
    static_assert(sizeof(MaterialAnimExtra) == sizeof(anim.pad_70), "MaterialAnimExtra layout");
    return reinterpret_cast<MaterialAnimExtra&>(anim.pad_70);
}
const MaterialAnimExtra& GetExtra(const MaterialAnimObj& anim) { return GetExtra(const_cast<MaterialAnimObj&>(anim)); }

const MaterialAnimRes& GetRes(const MaterialAnimObj& anim) { return As<const MaterialAnimRes>(*anim.m_pRes); }

const MaterialRes& GetMaterialRes(const ResModel* model, int index) {
    return As<const MaterialRes>(*model->GetMaterial(index));
}

/** Calls `function(material anim, index of its first parameter, pattern and curve in the whole)` for each. */
template <class Function>
void ForEachMaterialAnim(const MaterialAnimRes& res, Function function) {
    int param = 0;
    int pattern = res.paramPartCount;  // not less than there are parameters
    int curve = 0;
    for (int i = 0; i < res.materialCount; i++) {
        PerMaterialAnimRes& material = res.materials[i];
        function(i, material, param, pattern, curve);
        param += material.paramCount;
        pattern += material.patternCount;
        curve += material.curveCount;
    }
}

/** The parameters and textures of material `index` of the model that `material` animates, through `set(i, index)`. */
template <class ParamFunction, class PatternFunction>
void FindSubTargets(const PerMaterialAnimRes& material, const MaterialRes* target, ParamFunction setParam,
                    PatternFunction setPattern) {
    for (int i = 0; i < material.paramCount; i++) {
        const int index = target != nullptr ? FindIndex(target->paramDic, material.params[i].name) : -1;
        setParam(i, index >= 0 ? static_cast<u16>(index) : UnboundIndex);
    }
    for (int i = 0; i < material.patternCount; i++) {
        // By the sampler's name; a material's textures are in its samplers' order.
        const int index = target != nullptr ? FindIndex(target->samplerDic, material.patterns[i].name) : -1;
        setPattern(i, index >= 0 && index < target->textureCount ? static_cast<u16>(index) : UnboundIndex);
    }
}

}  // namespace

BindResult ResMaterialAnim::PreBind(const ResModel* pModel) {
    MaterialAnimRes& res = As<MaterialAnimRes>(*this);
    res.boundModel = pModel;
    const BindResult result = PreBindTargets(res.bindTable, res.materialCount, [&](int i) {
        return FindIndex(pModel->GetMaterialDic(), res.materials[i].name);
    });
    for (int i = 0; i < res.materialCount; i++) {
        PerMaterialAnimRes& material = res.materials[i];
        FindSubTargets(
            material, res.bindTable[i] != UnboundIndex ? &GetMaterialRes(pModel, res.bindTable[i]) : nullptr,
            [&](int j, u16 index) { material.params[j].paramIndex = index; },
            [&](int j, u16 index) { material.patterns[j].textureIndex = index; });
    }
    return result;
}

void MaterialAnimObj::InitializeArgument::CalculateMemorySize() {
    m_WorkMemorySize = MaterialMemory(nullptr, *this).size;
    m_WorkMemoryAlignment = 8;
}

bool MaterialAnimObj::Initialize(const InitializeArgument& arg, void* pBuffer, size_t bufferSize) {
    const MaterialMemory memory(pBuffer, arg);
    if (memory.size > bufferSize) {
        return false;
    }
    InitializeBase(*this, pBuffer, memory.bindTable, arg.m_MaxMatAnimCount, memory.results, memory.caches,
                   arg.m_MaxCurveCount);
    m_pRes = nullptr;
    m_TextureCount = 0;
    m_pTextureArray = memory.textures;
    m_pDescriptorSlotArray = memory.slots;
    GetExtra(*this) = MaterialAnimExtra{memory.subBinds, arg.m_MaxSubBindCount, arg.m_MaxTextureCount};
    return true;
}

void MaterialAnimObj::SetResource(const ResMaterialAnim* pRes) {
    const MaterialAnimRes& res = As<const MaterialAnimRes>(*pRes);
    const MaterialAnimExtra& extra = GetExtra(*this);
    if (!ResetBinding(*this, res.materialCount) || res.paramPartCount + res.patternCount > extra.maxSubBindCount ||
        res.textureCount > extra.maxTextureCount || res.curveCount > m_Context.m_MaxFrameCache) {
        return;
    }
    m_pRes = pRes;
    ResetAnim(*this, res.frameCount, (res.flag & AnimFlag_Loop) != 0, res.curveCount);
    // Copies: the game puts the textures of other files in their place.
    m_TextureCount = res.textureCount;
    for (int i = 0; i < res.textureCount; i++) {
        m_pTextureArray[i] = res.textures[i];
        m_pDescriptorSlotArray[i] = res.textureSlots[i];
    }
}

void MaterialAnimObj::Reserved1() {}

void MaterialAnimObj::Calculate() {
    f32 frame;
    if (m_pRes == nullptr || !AdvanceContext(*this, &frame)) {
        return;
    }
    u32* results = reinterpret_cast<u32*>(m_pResult);
    CurveCache* caches = GetCaches(m_Context);
    ForEachMaterialAnim(GetRes(*this), [&](int i, const PerMaterialAnimRes& material, int, int, int firstCurve) {
        if (i < m_BindCount && (m_pBindTable[i] & BindBit_Off) != 0) {
            return;
        }
        for (int j = 0; j < material.curveCount; j++) {
            results[firstCurve + j] = EvaluateBits(material.curves[j], frame, CacheAt(caches, firstCurve + j));
        }
    });
}

void MaterialAnimObj::Bind(const ResModel* pModel) {
    const MaterialAnimRes& res = GetRes(*this);
    u16* subBinds = GetExtra(*this).subBinds;
    BindTargets(*this, res.materialCount,
                [&](int i) { return FindIndex(pModel->GetMaterialDic(), res.materials[i].name); });
    ForEachMaterialAnim(res, [&](int i, const PerMaterialAnimRes& material, int firstParam, int firstPattern, int) {
        const bool isBound = i < m_BindCount && (m_pBindTable[i] & BindBit_Off) == 0;
        FindSubTargets(
            material, isBound ? &GetMaterialRes(pModel, static_cast<int>(m_pBindTable[i] & NotBound)) : nullptr,
            [&](int j, u16 index) { subBinds[firstParam + j] = index; },
            [&](int j, u16 index) { subBinds[firstPattern + j] = index; });
    });
}

void MaterialAnimObj::Bind(const ModelObj* pModel) { Bind(pModel->GetResource()); }

void MaterialAnimObj::BindFast(const ResModel* pModel) {
    const MaterialAnimRes& res = GetRes(*this);
    if (res.boundModel != pModel) {
        Bind(pModel);
        return;
    }
    u16* subBinds = GetExtra(*this).subBinds;
    BindTargets(*this, res.materialCount, [&](int i) { return FromResIndex(res.bindTable[i]); });
    ForEachMaterialAnim(res, [&](int, const PerMaterialAnimRes& material, int firstParam, int firstPattern, int) {
        for (int j = 0; j < material.paramCount; j++) {
            subBinds[firstParam + j] = material.params[j].paramIndex;
        }
        for (int j = 0; j < material.patternCount; j++) {
            subBinds[firstPattern + j] = material.patterns[j].textureIndex;
        }
    });
}

void MaterialAnimObj::ApplyTo(ModelObj* pModel) const {
    if (m_pRes == nullptr || m_BindCount == 0) {
        return;
    }
    const u32* results = reinterpret_cast<const u32*>(m_pResult);
    const u16* subBinds = GetExtra(*this).subBinds;
    ForEachMaterialAnim(GetRes(*this), [&](int i, const PerMaterialAnimRes& material, int firstParam, int firstPattern,
                                           int firstCurve) {
        const u32 bind = m_pBindTable[i];
        if ((bind & BindBit_Off) != 0) {
            return;
        }
        const int materialIndex = static_cast<int>(bind & NotBound);
        MaterialObj* target = pModel->GetMaterial(materialIndex);
        for (int j = 0; j < material.paramCount; j++) {
            const int paramIndex = subBinds[firstParam + j];
            if (paramIndex == UnboundIndex) {
                continue;
            }
            const ParamAnimRes& param = material.params[j];
            const u32 size = As<const ShaderParamRes>(*target->GetResource()->GetShaderParam(paramIndex)).srcSize;
            const u8* current = static_cast<const u8*>(target->GetShaderParam(paramIndex));
            // Only a change makes the parameter's uniform block be written again.
            auto write = [&](u32 offset, u32 value) {
                if (offset + sizeof(value) <= size && memcmp(current + offset, &value, sizeof(value)) != 0) {
                    memcpy(static_cast<u8*>(target->EditShaderParam(paramIndex)) + offset, &value, sizeof(value));
                }
            };
            for (int k = 0; k < param.constantCount; k++) {
                const AnimConstantRes& constant = material.constants[param.beginConstant + k];
                write(constant.targetOffset, constant.value);
            }
            for (int k = 0; k < param.floatCurveCount + param.intCurveCount; k++) {
                const int curve = param.beginCurve + k;
                write(material.curves[curve].targetOffset, results[firstCurve + curve]);
            }
        }
        for (int j = 0; j < material.patternCount; j++) {
            const PatternAnimRes& pattern = material.patterns[j];
            const int textureIndex = subBinds[firstPattern + j];
            if (textureIndex == UnboundIndex || (pattern.curve < 0 && pattern.constant < 0)) {
                continue;
            }
            const u32 texture =
                pattern.curve >= 0 ? results[firstCurve + pattern.curve] : material.constants[pattern.constant].value;
            // A texture nobody found leaves the one before.
            if (texture < static_cast<u32>(m_TextureCount) && m_pTextureArray[texture] != nullptr) {
                target->SetTexture(textureIndex, TextureRef{m_pTextureArray[texture], m_pDescriptorSlotArray[texture]});
            }
        }
        if (material.visibilityCurve >= 0 || material.visibilityConstant >= 0) {
            const u32 visible = material.visibilityCurve >= 0 ? results[firstCurve + material.visibilityCurve]
                                                              : material.constants[material.visibilityConstant].value;
            pModel->SetMatVisibility(materialIndex, visible != 0);
        }
    });
}

// --- Shape: the game's six files with one have it empty, so only an empty one can be played. ---

namespace {

struct ShapeAnimRes {
    char signature[4];
    u32 flag;
    u8 pad_08[0x40 - 0x08];
    s32 frameCount;  // 0x40
    u8 pad_44[0x4a - 0x44];
    u16 vertexShapeAnimCount;
    u16 keyShapeAnimCount;
    u16 curveCount;
};
static_assert(sizeof(ShapeAnimRes) == 0x50, "ShapeAnimRes layout");

void RequireEmpty(const ResShapeAnim* res) {
    if (res->m_VertexShapeAnimCount != 0) {
        pce_missing("nn::g3d: a shape animation with key shapes");
    }
}

}  // namespace

BindResult ResShapeAnim::PreBind(const ResModel*) {
    RequireEmpty(this);
    return MakeResult(0, 0);
}

void ShapeAnimObj::InitializeArgument::CalculateMemorySize() {
    m_WorkMemorySize = 8;  // the game frees it, so there has to be some
    m_WorkMemoryAlignment = 8;
}

bool ShapeAnimObj::Initialize(const InitializeArgument&, void* pBuffer, size_t bufferSize) {
    if (bufferSize < 8) {
        return false;
    }
    InitializeBase(*this, pBuffer, nullptr, 0, nullptr, nullptr, 0);
    m_pRes = nullptr;
    return true;
}

void ShapeAnimObj::SetResource(const ResShapeAnim* pRes) {
    RequireEmpty(pRes);
    ResetBinding(*this, 0);
    m_pRes = pRes;
    const ShapeAnimRes& res = As<const ShapeAnimRes>(*pRes);
    ResetAnim(*this, res.frameCount, (res.flag & AnimFlag_Loop) != 0, 0);
}

void ShapeAnimObj::Reserved1() {}
void ShapeAnimObj::Calculate() {}
void ShapeAnimObj::Bind(const ResModel*) { m_Flag |= 1; }
void ShapeAnimObj::Bind(const ModelObj*) { m_Flag |= 1; }
void ShapeAnimObj::BindFast(const ResModel*) { m_Flag |= 1; }
void ShapeAnimObj::ApplyTo(ModelObj*) const {}

}  // namespace g3d
}  // namespace nn
