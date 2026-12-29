#pragma once
// N64 save reader for Paper Mario 64 emulator saves (.fla, .flash, .srm, .sra, .eep, .sav)
// and Rowf's parcel badge mapping. Pure C++ with no game headers: testable standalone.
// Privacy rule: save files are read once in memory to detect valid blocks and badge IDs; raw contents
// and file paths are never copied or written to disk.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace pce {
namespace cartridge {

class Cartridge;

const size_t SAVE_FILE_MAX = 2u << 20;  // 2 MB (covers 128 KB FlashRAM & combined RetroArch .srm)
const int ROWF_BADGE_COUNT = 17;

struct SaveBlockSummary {
    int level = 0;  // PM64 Mario level (1..27)
    std::vector<uint16_t> badgeItemIds;
};

struct SaveScanResult {
    bool found = false;
    int blockCount = 0;
    int byteOrderSwap = 0;  // 0: big-endian, 1: 16-bit swapped, 3: 32-bit swapped
    std::vector<SaveBlockSummary> blocks;
};

struct RowfBadgeEntry {
    const char* id;
    const char* english;
    int moveId;  // its place in PM64's table of moves
};

/** Scans raw save bytes for "Mario Story 006" save blocks across N64 endian layouts. */
SaveScanResult ScanPm64Save(const uint8_t* data, size_t size);
/** Reads a save file from disk (size-capped) and scans it; never stores the path or file. */
SaveScanResult ScanPm64SaveFile(const std::string& path);

/** The 17 PM64 badges eligible for Rowf's parcel (bits 0..16). */
const RowfBadgeEntry* GetRowfBadgeTable(int* count);
/** Resolves owned badge item IDs from `scan` through `cart`'s table of items into a 17-bit mask. */
uint32_t ComputeOwnedBadgeMask(const SaveScanResult& scan, const Cartridge* cart);
int CountBits(uint32_t mask);

}  // namespace cartridge
}  // namespace pce
