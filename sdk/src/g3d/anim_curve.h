#pragma once
// Animation curves: a value over the frames, from keys. Formats in docs/MODELS.md.

#include "layout.h"

namespace nn {
namespace g3d {
namespace layout {

/** Where a curve was evaluated last: the next frame is nearly always between the same two keys, or the next two. */
struct CurveCache {
    f32 begin;  // not less than `end`: nothing yet
    f32 end;
    s32 key;
};
static_assert(sizeof(CurveCache) == 12, "AnimContext's entries have 12 bytes");

enum CurveType {
    CurveType_Cubic = 0,
    CurveType_Linear = 1,
    CurveType_BakedFloat = 2,
    CurveType_StepInt = 4,
    CurveType_BakedInt = 5,
    CurveType_StepBool = 6,
    CurveType_BakedBool = 7,
};
inline CurveType GetCurveType(const CurveRes& curve) { return static_cast<CurveType>((curve.flag >> 4) & 7); }
inline bool IsFloatCurve(const CurveRes& curve) { return GetCurveType(curve) <= CurveType_BakedFloat; }

/** The value of a cubic, linear or baked float curve. `cache` may be null. */
f32 EvaluateFloat(const CurveRes& curve, f32 frame, CurveCache* cache);
/** The value of an int curve; a bool curve gives 0 or 1. */
s32 EvaluateInt(const CurveRes& curve, f32 frame, CurveCache* cache);

/** Either kind, as the 4 bytes that are its result. */
inline u32 EvaluateBits(const CurveRes& curve, f32 frame, CurveCache* cache) {
    if (!IsFloatCurve(curve)) {
        return static_cast<u32>(EvaluateInt(curve, frame, cache));
    }
    const f32 value = EvaluateFloat(curve, frame, cache);
    u32 bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/** The caches of an animation object, or null when it was made for fewer curves. */
inline CurveCache* GetCaches(const AnimContext& context) {
    return context.m_FrameCacheCount <= context.m_MaxFrameCache
               ? static_cast<CurveCache*>(context.m_pFrameCacheArray)
               : nullptr;
}

/** Gives the object its curves' caches; `count` -1: none. */
inline void SetCaches(AnimContext& context, CurveCache* caches, int count) {
    context.m_pFrameCacheArray = caches;
    context.m_MaxFrameCache = caches != nullptr ? count : 0;
    context.m_FrameCacheCount = 0;
    context.m_LastFrame = 0.0f;
}

/** What every SetResource does: the frames of the animation, and forgets what was evaluated. */
void ResetAnim(AnimObj& anim, s32 frameCount, bool loops, int curveCount);

/** Whether the object has to be evaluated at the controller's frame, which it then counts as evaluated at. */
inline bool AdvanceContext(AnimObj& anim, f32* frame) {
    *frame = anim.m_pFrameCtrl->m_Frame;
    if (anim.m_Context.m_LastFrame == *frame) {
        return false;
    }
    anim.m_Context.m_LastFrame = *frame;
    return true;
}
/** Makes the next Calculate evaluate, whatever the frame (NaN equals nothing). */
inline void InvalidateContext(AnimObj& anim) { anim.m_Context.m_LastFrame = __builtin_nanf(""); }

}  // namespace layout
}  // namespace g3d
}  // namespace nn
