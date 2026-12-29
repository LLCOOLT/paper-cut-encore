// The block-linear layout: against the address formula, worked out bit by bit here, and against sizes that are known
// from the game's files.
#include <stdio.h>
#include <string.h>

#include "vulkan/tiling.h"

using namespace pce::vk;
static int s_Failures = 0;

/** Where byte `x` of row `y` is in a GOB: the bits of x and y in the order of the Tegra X1's manual. */
static uint32_t InGob(uint32_t x, uint32_t y) {
    return (x & 15) | (y & 1) << 4 | (y & 6) << 5 | (x & 16) << 1 | (x & 32) << 3;
}

static void CheckLevel(uint32_t width, uint32_t height, uint32_t depth, uint32_t blockBytes, uint32_t levels) {
    TextureShape shape;
    shape.width = width;
    shape.height = height;
    shape.depth = depth;
    shape.levels = levels;
    shape.blockBytes = blockBytes;
    TileLayout layout = ComputeTileLayout(shape);
    for (const TileLevel& level : layout.levels) {
        const size_t size = size_t(level.columns) * level.rows * level.slices * blockBytes;
        std::vector<uint8_t> linear(size), back(size), tiled(level.size, 0xee), expected(level.size, 0xee);
        for (size_t i = 0; i < size; i++) {
            linear[i] = static_cast<uint8_t>(i * 31 + (i >> 8) * 7 + (i >> 16));
        }
        const uint32_t gobsAcross = (level.columns * blockBytes + 63) / 64;
        const uint32_t blockRows = 8u << level.gobHeightLog2, blockSlices = 1u << level.gobDepthLog2;
        const uint32_t blocksDown = (level.rows + blockRows - 1) / blockRows;
        for (uint32_t z = 0; z < level.slices; z++) {
            for (uint32_t y = 0; y < level.rows; y++) {
                for (uint32_t x = 0; x < level.columns * blockBytes; x++) {
                    const uint64_t block = (uint64_t(z / blockSlices) * blocksDown + y / blockRows) * gobsAcross + x / 64;
                    const uint64_t gob = block * blockSlices * (blockRows / 8) + z % blockSlices * (blockRows / 8) + y % blockRows / 8;
                    expected[gob * 512 + InGob(x % 64, y % 8)] = linear[(size_t(z) * level.rows + y) * level.columns * blockBytes + x];
                }
            }
        }
        Tile(level, blockBytes, linear.data(), tiled.data());
        Detile(level, blockBytes, tiled.data(), back.data());
        if (tiled != expected || back != linear) {
            printf("  FAILED %ux%ux%u, %u bytes: tile %d, detile %d\n", width, height, depth, blockBytes, tiled == expected, back == linear);
            s_Failures++;
        }
    }
}

static void CheckSize(TextureShape shape, uint64_t expected, const char* what) {
    const uint64_t size = ComputeTileLayout(shape).size;
    if (size != expected) {
        printf("  FAILED %s: 0x%llx, not 0x%llx\n", what, static_cast<unsigned long long>(size), static_cast<unsigned long long>(expected));
        s_Failures++;
    }
}

int main() {
    for (uint32_t bytes : {1, 2, 4, 8, 16}) {
        CheckLevel(64, 64, 1, bytes, 7);
        CheckLevel(33, 129, 1, bytes, 1);
        CheckLevel(257, 40, 1, bytes, 3);
        CheckLevel(1, 1, 1, bytes, 1);
        CheckLevel(20, 30, 21, bytes, 4);
    }
    TextureShape bc7;
    bc7.width = bc7.height = 1024;
    bc7.levels = 11;
    bc7.blockWidth = bc7.blockHeight = 4;
    bc7.blockBytes = 16;
    CheckSize(bc7, 0x155e00, "1024x1024 BC7 with all levels");
    printf(s_Failures == 0 ? "  all passed\n" : "  %d checks FAILED\n", s_Failures);
    return s_Failures != 0;
}
