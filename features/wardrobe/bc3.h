#pragma once
// Writes the compressed pictures of the menus and the status bar (BC3: blocks of 4 by 4 pixels, 16 bytes each).

#include <stdint.h>

namespace pce {
namespace bc3 {

/** `pixels`: red, green, blue, alpha, row by row. */
void Write(const uint8_t pixels[16][4], uint8_t* data);
/** The same without the transparency, for the pictures that have none (BC1: 8 bytes a block). */
void WriteColours(const uint8_t pixels[16][4], uint8_t* data);

}  // namespace bc3
}  // namespace pce
