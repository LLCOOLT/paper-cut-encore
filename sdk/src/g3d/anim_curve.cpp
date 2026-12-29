#include "anim_curve.h"

#include <math.h>

namespace nn {
namespace g3d {
namespace layout {

namespace {

enum WrapMode { WrapMode_Clamp = 0, WrapMode_Repeat = 1, WrapMode_Mirror = 2, WrapMode_RelativeRepeat = 3 };

/** Key frames: floats, 16-bit with 5 bits after the point, or 8-bit whole frames. */
inline f32 GetFrame(const void* frames, int type, int index) {
    switch (type) {
    case 0:
        return static_cast<const f32*>(frames)[index];
    case 1:
        return static_cast<const s16*>(frames)[index] * (1.0f / 32.0f);
    default:
        return static_cast<const u8*>(frames)[index];
    }
}

/** `count` numbers of the key data from `first` on: floats or whole numbers of 4, 2 or 1 bytes. */
inline void GetFloatKeys(f32* out, const void* keys, int type, int first, int count) {
    for (int i = 0; i < count; i++) {
        switch (type) {
        case 0:
            out[i] = static_cast<const f32*>(keys)[first + i];
            break;
        case 1:
            out[i] = static_cast<const s16*>(keys)[first + i];
            break;
        default:
            out[i] = static_cast<const s8*>(keys)[first + i];
            break;
        }
    }
}

inline s32 GetIntKey(const void* keys, int type, int index) {
    switch (type) {
    case 0:
        return static_cast<const s32*>(keys)[index];
    case 1:
        return static_cast<const s16*>(keys)[index];
    default:
        return static_cast<const s8*>(keys)[index];
    }
}

/**
 * Brings a frame outside the curve inside, by its wrap mode at that side. Returns how often the curve is repeated in
 * between (negative before the start), which relative repeats add their difference for; 0 in the other modes.
 */
int WrapFrame(const CurveRes& curve, f32* frame) {
    const f32 start = curve.startFrame;
    const f32 end = curve.endFrame;
    const bool isBefore = *frame < start;
    if (!isBefore && *frame <= end) {
        return 0;
    }
    const int mode = isBefore ? (curve.flag >> 8) & 3 : (curve.flag >> 12) & 3;
    const f32 length = end - start;
    if (mode == WrapMode_Clamp || length <= 0.0f || !(fabsf(*frame) < 1.0e9f)) {
        *frame = isBefore ? start : end;
        return 0;
    }
    const f32 cycles = floorf((*frame - start) / length);
    f32 rest = (*frame - start) - cycles * length;
    // Rounding can leave a hair on either side.
    rest = rest < 0.0f ? 0.0f : (rest > length ? length : rest);
    const int count = static_cast<int>(cycles);
    if (mode == WrapMode_Mirror && (count & 1) != 0) {
        rest = length - rest;
    }
    *frame = start + rest;
    return mode == WrapMode_RelativeRepeat ? count : 0;
}

/**
 * The key at or before `frame`, at most `last`; its frame and the next key's go into `begin` and `end`. `frame` is
 * inside the curve.
 */
int FindKey(const CurveRes& curve, f32 frame, int last, CurveCache* cache, f32* begin, f32* end) {
    const int type = curve.flag & 3;
    int key = 0;
    if (cache != nullptr && cache->begin < cache->end) {
        if (cache->begin <= frame && frame < cache->end) {
            *begin = cache->begin;
            *end = cache->end;
            return cache->key;
        }
        key = cache->key + 1;
    }
    if (key > last || GetFrame(curve.frames, type, key) > frame ||
        (key < last && GetFrame(curve.frames, type, key + 1) <= frame)) {
        int low = 0;
        int high = last;
        while (low < high) {
            const int middle = (low + high + 1) / 2;
            if (GetFrame(curve.frames, type, middle) <= frame) {
                low = middle;
            } else {
                high = middle - 1;
            }
        }
        key = low;
    }
    *begin = GetFrame(curve.frames, type, key);
    *end = key + 1 < curve.keyCount ? GetFrame(curve.frames, type, key + 1) : HUGE_VALF;
    if (cache != nullptr) {
        cache->begin = *begin;
        cache->end = *end;
        cache->key = key;
    }
    return key;
}

}  // namespace

f32 EvaluateFloat(const CurveRes& curve, f32 frame, CurveCache* cache) {
    const int cycles = WrapFrame(curve, &frame);
    const int keyType = (curve.flag >> 2) & 3;
    f32 value;
    f32 k[4];
    if (GetCurveType(curve) == CurveType_BakedFloat) {
        // One value a frame; between two of them it goes straight.
        const f32 position = frame - curve.startFrame;
        int index = static_cast<int>(position);
        index = index < curve.keyCount - 1 ? index : curve.keyCount - 1;
        GetFloatKeys(k, curve.keys, keyType, index, index + 1 < curve.keyCount ? 2 : 1);
        value = index + 1 < curve.keyCount ? k[0] + (k[1] - k[0]) * (position - static_cast<f32>(index)) : k[0];
    } else {
        f32 begin, end;
        const int key = FindKey(curve, frame, curve.keyCount - 1, cache, &begin, &end);
        const int stride = GetCurveType(curve) == CurveType_Cubic ? 4 : 2;
        GetFloatKeys(k, curve.keys, keyType, key * stride, stride);
        const f32 t = (frame - begin) / (end - begin);  // 0 at the last key, whose end is infinity
        value = stride == 4 ? k[0] + t * (k[1] + t * (k[2] + t * k[3])) : k[0] + t * k[1];
    }
    value = value * curve.f.scale + curve.f.offset;
    return cycles != 0 ? value + static_cast<f32>(cycles) * curve.f.delta : value;
}

s32 EvaluateInt(const CurveRes& curve, f32 frame, CurveCache* cache) {
    const int cycles = WrapFrame(curve, &frame);
    const CurveType type = GetCurveType(curve);
    int key;
    if (type == CurveType_BakedInt || type == CurveType_BakedBool) {
        key = static_cast<int>(frame - curve.startFrame);
        key = key < curve.keyCount - 1 ? key : curve.keyCount - 1;
    } else {
        f32 begin, end;
        key = FindKey(curve, frame, curve.keyCount - 1, cache, &begin, &end);
    }
    if (type == CurveType_StepBool || type == CurveType_BakedBool) {
        // A bit per key.
        return static_cast<s32>((static_cast<const u32*>(curve.keys)[key >> 5] >> (key & 0x1f)) & 1);
    }
    return GetIntKey(curve.keys, (curve.flag >> 2) & 3, key) + curve.i.offset + cycles * curve.i.delta;
}

void ResetAnim(AnimObj& anim, s32 frameCount, bool loops, int curveCount) {
    ::gfx::AnimFrameCtrl& control = *anim.m_pFrameCtrl;
    control.m_Frame = 0.0f;
    control.m_StartFrame = 0.0f;
    control.m_EndFrame = static_cast<f32>(frameCount);
    control.m_Step = 1.0f;
    control.m_PlayPolicy = loops ? PlayPolicy_Loop : PlayPolicy_Onetime;
    control.m_UserData = nullptr;
    // The game reads the count: an animation without curves needs no more than its first frame.
    anim.m_Context.m_FrameCacheCount = curveCount;
    CurveCache* caches = GetCaches(anim.m_Context);
    for (int i = 0; caches != nullptr && i < curveCount; i++) {
        caches[i] = CurveCache{0.0f, 0.0f, 0};
    }
    InvalidateContext(anim);
}

}  // namespace layout
}  // namespace g3d
}  // namespace nn
