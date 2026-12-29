// The rest of nn::util the game imports.

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "nn/gfx/gfx_Texture.h"
#include "nn/util/util_BitArray.h"
#include "nn/util/util_FormatString.h"

namespace nn {
namespace util {

int SNPrintf(char* buffer, size_t bufferLength, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(buffer, bufferLength, format, args);
    va_end(args);
    return length;
}

void BitArray::reset() { memset(m_Words, 0, static_cast<size_t>((m_Count + 63) / 64) * sizeof(u64)); }

// A block of the SDK's binary files starts with its signature, the offset of the next block, its size (all 4 bytes)
// and 4 more bytes. The size counts this header.
size_t BinaryBlockHeader::GetBlockSize() const {
    uint32_t size;
    memcpy(&size, &reserved[8], sizeof(size));
    return size;
}

}  // namespace util
}  // namespace nn
