#include "tiling.h"

#include <string.h>

#include <algorithm>

namespace pce {
namespace vk {

static const uint32_t GOB_WIDTH = 64;
static const uint32_t GOB_ROWS = 8;
static const uint32_t GOB_SIZE = GOB_WIDTH * GOB_ROWS;

static uint32_t DivideUp(uint32_t a, uint32_t b) { return (a + b - 1) / b; }
static uint32_t Log2Up(uint32_t value) {
    uint32_t log = 0;
    while ((1u << log) < value) {
        log++;
    }
    return log;
}

TileLayout ComputeTileLayout(const TextureShape& shape) {
    TileLayout layout;
    uint32_t gobRows = DivideUp(DivideUp(shape.height, shape.blockHeight), GOB_ROWS);
    uint32_t height = shape.gobHeightLog2 >= 0 ? shape.gobHeightLog2 : std::min(Log2Up(gobRows), 4u);
    uint32_t depth = shape.gobDepthLog2 >= 0 ? shape.gobDepthLog2 : std::min(Log2Up(shape.depth), 4u);
    layout.alignment = GOB_SIZE;
    uint64_t blockSize = static_cast<uint64_t>(GOB_SIZE) << (height + depth);
    uint64_t offset = 0;
    for (uint32_t i = 0; i < shape.levels; i++) {
        TileLevel level;
        level.columns = DivideUp(std::max(shape.width >> i, 1u), shape.blockWidth);
        level.rows = DivideUp(std::max(shape.height >> i, 1u), shape.blockHeight);
        level.slices = std::max(shape.depth >> i, 1u);
        // Smaller levels have smaller blocks: halved as long as one half still holds the level.
        uint32_t rowsInGobs = DivideUp(level.rows, GOB_ROWS);
        while (height > 0 && rowsInGobs <= (1u << height) / 2) {
            height--;
        }
        while (depth > 0 && level.slices <= (1u << depth) / 2) {
            depth--;
        }
        level.gobHeightLog2 = height;
        level.gobDepthLog2 = depth;
        level.offset = offset;
        uint64_t gobColumns = DivideUp(level.columns * shape.blockBytes, GOB_WIDTH);
        uint64_t blockRows = DivideUp(rowsInGobs, 1u << height);
        uint64_t blockSlices = DivideUp(level.slices, 1u << depth);
        level.size = (gobColumns * blockRows * blockSlices * GOB_SIZE) << (height + depth);
        offset += level.size;
        layout.levels.push_back(level);
    }
    layout.layerStride = offset;
    if (shape.layers > 1) {
        // Every layer starts on a block of the first level.
        layout.layerStride = (offset + blockSize - 1) / blockSize * blockSize;
    }
    layout.size = layout.layerStride * shape.layers;
    return layout;
}

/** Calls `copy(tiledOffset, linearOffset, bytes)` for every piece of 16 bytes: the largest that is in one place. */
template <class Copy>
static void ForEachPiece(const TileLevel& level, uint32_t blockBytes, Copy copy) {
    const uint32_t rowBytes = level.columns * blockBytes;
    const uint64_t gobColumns = DivideUp(rowBytes, GOB_WIDTH);
    const uint64_t blockSize = static_cast<uint64_t>(GOB_SIZE) << (level.gobHeightLog2 + level.gobDepthLog2);
    const uint64_t blockRows = DivideUp(DivideUp(level.rows, GOB_ROWS), 1u << level.gobHeightLog2);
    const uint32_t heightMask = (1u << level.gobHeightLog2) - 1;
    const uint32_t depthMask = (1u << level.gobDepthLog2) - 1;
    uint64_t linear = 0;
    for (uint32_t z = 0; z < level.slices; z++) {
        uint64_t slice = (z >> level.gobDepthLog2) * blockRows * gobColumns * blockSize +
                         (static_cast<uint64_t>(z & depthMask) << level.gobHeightLog2) * GOB_SIZE;
        for (uint32_t y = 0; y < level.rows; y++) {
            uint32_t gobY = y / GOB_ROWS;
            uint64_t row = slice + (gobY >> level.gobHeightLog2) * gobColumns * blockSize +
                           static_cast<uint64_t>(gobY & heightMask) * GOB_SIZE;
            // Inside a GOB: x bits 0-3, y bit 0, x bit 4, y bits 1-2, x bit 5.
            row += (y & 1) << 4 | (y & 6) << 5;
            for (uint32_t x = 0; x < rowBytes; x += 16) {
                uint64_t at = row + (x / GOB_WIDTH) * blockSize + ((x & 0x10) << 1) + ((x & 0x20) << 3);
                copy(at, linear + x, std::min(16u, rowBytes - x));
            }
            linear += rowBytes;
        }
    }
}

void Detile(const TileLevel& level, uint32_t blockBytes, const uint8_t* tiled, uint8_t* linear) {
    ForEachPiece(level, blockBytes, [=](uint64_t t, uint64_t l, uint32_t size) {
        if (size == 16) {
            memcpy(linear + l, tiled + t, 16);
        } else {
            memcpy(linear + l, tiled + t, size);
        }
    });
}

void Tile(const TileLevel& level, uint32_t blockBytes, const uint8_t* linear, uint8_t* tiled) {
    ForEachPiece(level, blockBytes,
                 [=](uint64_t t, uint64_t l, uint32_t size) { memcpy(tiled + t, linear + l, size); });
}

}  // namespace vk
}  // namespace pce
