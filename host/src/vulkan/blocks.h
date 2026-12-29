#pragma once
// Unpacks the BC formats to 8-bit RGBA for graphics chips that don't have them: iPhones and iPads before the newest ones,
// and most Android phones. Some of the game's textures are BC1 to BC7.

#include <stdint.h>

namespace pce {
namespace vk {

/** Unpacks rows [firstRow, lastRow) of blocks of an image of `width` x `height` texels without row padding. `kind`: FormatInfo::bc. */
void DecodeBcRows(const uint8_t* blocks, int blockBytes, int width, int height, int kind, bool isSigned, uint8_t* out, int firstRow, int lastRow);

}  // namespace vk
}  // namespace pce
