#pragma once
// Decoding of ASTC blocks (2D, normal dynamic range) to 8-bit RGBA, from the Khronos Data Format Specification.
// Most of the game's textures are ASTC, which graphics cards for PCs cannot read.

#include <stdint.h>

namespace pce {
namespace vk {

/**
 * Decodes one block of 16 bytes to `blockWidth` x `blockHeight` texels at `out`, whose rows are `rowBytes` apart.
 * A block that is not valid, or has a high dynamic range, comes out magenta, as the specification asks.
 */
void DecodeAstcBlock(const uint8_t* block, int blockWidth, int blockHeight, bool srgb, uint8_t* out, int rowBytes);

/** Decodes rows [firstRow, lastRow) of blocks of an image of `width` x `height` texels without row padding. */
void DecodeAstcRows(const uint8_t* blocks, int width, int height, int blockWidth, int blockHeight, bool srgb,
                    uint8_t* out, int firstRow, int lastRow);

}  // namespace vk
}  // namespace pce
