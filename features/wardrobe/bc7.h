#pragma once
// Reads and writes the compressed pictures of the characters (BC7: blocks of 4 by 4 pixels, 16 bytes each).

#include <stdint.h>

namespace pce {
namespace bc7 {

struct Block {
    uint8_t pixels[16][4];  // red, green, blue, alpha
};

/** False: not a block of this format. */
bool Read(const uint8_t* data, Block* block);
/** Writes the block with one line of colours, which is close for the few shades of a small block. */
void Write(const Block& block, uint8_t* data);

}  // namespace bc7
}  // namespace pce
