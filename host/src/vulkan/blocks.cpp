#include "blocks.h"

#include <string.h>

#include <algorithm>

// The shared core's (extern/paper_cut/settings/hd/remake_tex.cpp): a block to 4 x 4 texels of RGBA.
namespace rtex {
void decodeBc1(const uint8_t* block, uint8_t* out, bool punchThrough);
void decodeBc2(const uint8_t* block, uint8_t* out);
void decodeBc3(const uint8_t* block, uint8_t* out);
void decodeBc4(const uint8_t* block, uint8_t* out);
void decodeBc5(const uint8_t* block, uint8_t* out);
void decodeBc5s(const uint8_t* block, uint8_t* out);
bool decodeBc7(const uint8_t* block, uint8_t* out);
}  // namespace rtex

namespace pce {
namespace vk {

static void DecodeBlock(const uint8_t* block, int kind, bool isSigned, uint8_t* texels) {
    switch (kind) {
    case 1: rtex::decodeBc1(block, texels, true); return;
    case 2: rtex::decodeBc2(block, texels); return;
    case 3: rtex::decodeBc3(block, texels); return;
    case 4:
        if (isSigned) {
            uint8_t both[16];  // (there is no signed BC4 there: BC5 with the same block twice)
            memcpy(both, block, 8);
            memcpy(both + 8, block, 8);
            rtex::decodeBc5s(both, texels);
        } else {
            rtex::decodeBc4(block, texels);
        }
        for (int i = 0; i < 16; i++) {  // Vulkan's BC4 has only red
            texels[i * 4 + 1] = texels[i * 4 + 2] = 0;
        }
        break;
    case 5: isSigned ? rtex::decodeBc5s(block, texels) : rtex::decodeBc5(block, texels); break;
    default:
        if (!rtex::decodeBc7(block, texels)) {
            memset(texels, 0, 64);
        }
        return;
    }
    if (isSigned) {  // it gives -127 to 127 as 0 to 255, the image wants them as they are
        const auto back = [](uint8_t value) { return static_cast<uint8_t>((value * 254 + 254) / 255 - 127); };
        for (int i = 0; i < 16; i++) {
            texels[i * 4] = back(texels[i * 4]);
            texels[i * 4 + 1] = kind == 4 ? 0 : back(texels[i * 4 + 1]);
            texels[i * 4 + 2] = 0;
            texels[i * 4 + 3] = 127;
        }
    }
}

void DecodeBcRows(const uint8_t* blocks, int blockBytes, int width, int height, int kind, bool isSigned, uint8_t* out, int firstRow, int lastRow) {
    const int columns = (width + 3) / 4;
    for (int row = firstRow; row < lastRow; row++) {
        for (int column = 0; column < columns; column++) {
            uint8_t texels[64];
            DecodeBlock(blocks + (static_cast<size_t>(row) * columns + column) * blockBytes, kind, isSigned, texels);
            const int rows = std::min(4, height - row * 4), used = std::min(4, width - column * 4);
            for (int y = 0; y < rows; y++) {
                memcpy(out + ((static_cast<size_t>(row) * 4 + y) * width + column * 4) * 4, texels + y * 16, static_cast<size_t>(used) * 4);
            }
        }
    }
}

}  // namespace vk
}  // namespace pce
