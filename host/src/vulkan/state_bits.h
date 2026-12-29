#pragma once
// The bits of the state objects. NVN's objects are only a few bytes (the game keeps them inside nn::gfx's and changes
// them in place), so ours hold their whole meaning in the same space.

#include <stdint.h>

namespace pce {
namespace vk {

template <int First, int Count, class Word>
constexpr Word GetBits(Word word) {
    return word >> First & ((Word(1) << Count) - 1);
}
template <int First, int Count, class Word>
constexpr Word PutBits(Word word, uint32_t value) {
    const Word mask = ((Word(1) << Count) - 1) << First;
    return (word & ~mask) | (Word(value) << First & mask);
}

/** Depth and stencil, 64 bits. Comparisons are NVN's: 1 never, 2 less ... 8 always; operations 1 keep, 2 zero ... */
struct DepthStencilBits {
    static uint64_t DepthTest(uint64_t w) { return GetBits<0, 1>(w); }
    static uint64_t DepthWrite(uint64_t w) { return GetBits<1, 1>(w); }
    static uint64_t StencilTest(uint64_t w) { return GetBits<2, 1>(w); }
    static uint64_t DepthFunc(uint64_t w) { return GetBits<4, 4>(w); }
    // `side` 0: front, 1: back. `what` 0: comparison, 1: stencil fails, 2: depth fails, 3: both pass.
    static uint32_t Side(uint64_t w, int side, int what) { return w >> (16 + side * 16 + what * 4) & 0xf; }
    static uint64_t PutSide(uint64_t w, int side, int what, uint32_t value) {
        const int first = 16 + side * 16 + what * 4;
        return (w & ~(0xfull << first)) | static_cast<uint64_t>(value & 0xf) << first;
    }
    /** No tests; depth is written; less; the stencil always passes and is kept. */
    static uint64_t Defaults() {
        uint64_t w = PutBits<4, 4>(PutBits<1, 1>(uint64_t(0), 1), 2);
        for (int side = 0; side < 2; side++) {
            w = PutSide(PutSide(PutSide(PutSide(w, side, 0, 8), side, 1, 1), side, 2, 1), side, 3, 1);
        }
        return w;
    }
};

/** One target's blending, 64 bits: factors and functions with nn::gfx's numbers, which are Vulkan's too. */
struct BlendBits {
    enum { TARGET = 0, SOURCE_COLOR = 8, DESTINATION_COLOR = 16, SOURCE_ALPHA = 24, DESTINATION_ALPHA = 32, COLOR_FUNCTION = 40, ALPHA_FUNCTION = 44 };
    static uint64_t Defaults() { return 1ull << SOURCE_COLOR | 1ull << SOURCE_ALPHA; }
};

/** Colour state, 32 bits: which targets blend, and the logic operation (nn::gfx's numbers, Vulkan's too). */
struct ColorBits {
    enum { LOGIC_OPERATION = 8, LOGIC_ENABLED = 12 };
};

/** Polygon state, 32 bits. */
struct PolygonBits {
    enum { CULL = 0, COUNTER_CLOCKWISE = 2, MODE = 3, OFFSET_ENABLED = 5 };
    static uint32_t Defaults() { return 1u << COUNTER_CLOCKWISE | 2u << MODE; }
};

}  // namespace vk
}  // namespace pce
