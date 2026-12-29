#pragma once
// The container all of the console SDK's resource files share (.bfres, .bfsha, .bnsh, .bntx): a 0x20-byte header, and a
// table ("_RLT") of the places that hold offsets, which become pointers when the file is loaded.
// See docs/MODELS.md.

#include <stddef.h>
#include <stdint.h>

namespace pce {
namespace g3d {

struct BinaryFileHeader {
    char signature[8];           // padded with spaces or zeros
    uint32_t version;            // 0x08
    uint16_t byteOrderMark;      // 0x0c: 0xfeff
    uint8_t alignmentShift;      // 0x0e
    uint8_t addressSize;         // 0x0f
    uint32_t nameOffset;         // 0x10
    uint16_t flag;               // 0x14: bit 0: relocated
    uint16_t firstBlockOffset;   // 0x16
    uint32_t relocationOffset;   // 0x18
    uint32_t fileSize;           // 0x1c
};
static_assert(sizeof(BinaryFileHeader) == 0x20, "BinaryFileHeader layout");

/**
 * Turns the offsets of the file at `file` into pointers, once; later calls only look at the flag. The table is checked
 * as a whole first: false when the signature is not `signature` (which may be shorter than 8 characters), or when an
 * entry or an offset leaves the file. The file is unchanged then.
 */
bool RelocateBinaryFile(void* file, const char* signature);

}  // namespace g3d
}  // namespace pce
