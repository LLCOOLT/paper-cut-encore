#pragma once
// The block-linear layout textures have in the memory of the Tegra X1 (public documentation: the Tegra X1 technical
// reference manual, and Mesa's description of the same layout). A block is 1, 2, 4 ... 32 GOBs high and, for 3D
// textures, deep; a GOB is 64 bytes by 8 rows.

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace pce {
namespace vk {

struct TextureShape {
    uint32_t width = 1;  // in texels
    uint32_t height = 1;
    uint32_t depth = 1;
    uint32_t levels = 1;
    uint32_t layers = 1;
    uint32_t blockWidth = 1;  // of the format
    uint32_t blockHeight = 1;
    uint32_t blockBytes = 1;
    // The height and depth of a layout block at the first level, as powers of two of GOBs; negative: the usual ones
    // for the size.
    int gobHeightLog2 = -1;
    int gobDepthLog2 = -1;
};

struct TileLevel {
    uint64_t offset;  // from the start of a layer
    uint64_t size;
    uint32_t columns;  // in blocks of the format
    uint32_t rows;
    uint32_t slices;
    uint32_t gobHeightLog2;
    uint32_t gobDepthLog2;
};

struct TileLayout {
    std::vector<TileLevel> levels;
    uint64_t layerStride;
    uint64_t size;
    uint32_t alignment;
};

TileLayout ComputeTileLayout(const TextureShape& shape);

/** Copies one level of one layer to or from rows without padding, slice after slice. */
void Detile(const TileLevel& level, uint32_t blockBytes, const uint8_t* tiled, uint8_t* linear);
void Tile(const TileLevel& level, uint32_t blockBytes, const uint8_t* linear, uint8_t* tiled);

}  // namespace vk
}  // namespace pce
