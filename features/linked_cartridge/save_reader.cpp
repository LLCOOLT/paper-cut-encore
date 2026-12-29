#include "save_reader.h"

#include <filesystem>
#include <fstream>

#include "cartridge.h"

namespace pce {
namespace cartridge {
namespace {

const char SAVE_MAGIC[] = "Mario Story 006";
const size_t SAVE_MAGIC_LEN = sizeof(SAVE_MAGIC) - 1;
const size_t SAVE_PLAYER_OFFSET = 0x40;
const size_t PLAYER_LEVEL_OFFSET = 0x09;
const size_t PLAYER_BADGES_OFFSET = 0xb4;
const size_t BADGES_OWNED_COUNT = 128;

// The 17 PM64 badges exclusive to Paper Mario 64 (places in its table of moves).
const RowfBadgeEntry ROWF_BADGES[ROWF_BADGE_COUNT] = {
    {"attack_fx_a", "Attack FX A", 84},
    {"attack_fx_b", "Attack FX B", 86},
    {"attack_fx_c", "Attack FX C", 88},
    {"attack_fx_d", "Attack FX D", 85},
    {"attack_fx_e", "Attack FX E", 87},
    {"dizzy_stomp", "Dizzy Stomp", 34},
    {"mega_jump", "Mega Jump", 45},
    {"mega_smash", "Mega Smash", 23},
    {"power_quake", "Power Quake", 20},
    {"mega_quake", "Mega Quake", 14},
    {"triple_dip", "Triple Dip", 54},
    {"damage_dodge", "Damage Dodge", 51},
    {"peekaboo", "Peekaboo", 118},
    {"pay_off", "Pay-Off", 99},
    {"speedy_spin", "Speedy Spin", 109},
    {"spin_attack", "Spin Attack", 106},
    {"dizzy_attack", "Dizzy Attack", 107},
};

inline uint8_t ByteAt(const uint8_t* data, size_t at, size_t swap) { return data[at ^ swap]; }

}  // namespace

SaveScanResult ScanPm64Save(const uint8_t* data, size_t size) {
    SaveScanResult best;
    if (data == nullptr || size < 4 + SAVE_MAGIC_LEN) {
        return best;
    }
    const size_t whole = size & ~static_cast<size_t>(3);
    const size_t swaps[3] = {0, 1, 3};
    for (size_t swap : swaps) {
        SaveScanResult current;
        current.byteOrderSwap = static_cast<int>(swap);
        for (size_t p = 0; p + SAVE_MAGIC_LEN <= whole; p += 4) {
            size_t k = 0;
            while (k < SAVE_MAGIC_LEN && ByteAt(data, p + k, swap) == static_cast<uint8_t>(SAVE_MAGIC[k])) {
                k++;
            }
            if (k < SAVE_MAGIC_LEN) {
                continue;
            }
            current.blockCount++;
            const size_t badgesEnd = p + SAVE_PLAYER_OFFSET + PLAYER_BADGES_OFFSET + BADGES_OWNED_COUNT * 2;
            if (badgesEnd <= whole) {
                const int level = ByteAt(data, p + SAVE_PLAYER_OFFSET + PLAYER_LEVEL_OFFSET, swap);
                if (level >= 1 && level <= 27) {
                    SaveBlockSummary block;
                    block.level = level;
                    const size_t list = p + SAVE_PLAYER_OFFSET + PLAYER_BADGES_OFFSET;
                    for (size_t i = 0; i < BADGES_OWNED_COUNT; i++) {
                        const uint16_t hi = ByteAt(data, list + i * 2, swap);
                        const uint16_t lo = ByteAt(data, list + i * 2 + 1, swap);
                        const uint16_t id = static_cast<uint16_t>((hi << 8) | lo);
                        if (id != 0) {
                            block.badgeItemIds.push_back(id);
                        }
                    }
                    current.blocks.push_back(std::move(block));
                }
            }
        }
        if (current.blockCount > best.blockCount) {
            best = std::move(current);
        }
    }
    best.found = best.blockCount > 0;
    return best;
}

SaveScanResult ScanPm64SaveFile(const std::string& path) {
    SaveScanResult empty;
    if (!IsUtf8(path)) {
        return empty;
    }
    const std::filesystem::path file = std::filesystem::u8path(path);
    std::error_code error;
    const uintmax_t size = std::filesystem::file_size(file, error);
    if (error || size == 0 || size > SAVE_FILE_MAX) {
        return empty;
    }
    std::vector<uint8_t> data(static_cast<size_t>(size));
    std::ifstream stream(file, std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
        return empty;
    }
    return ScanPm64Save(data.data(), data.size());
}

const RowfBadgeEntry* GetRowfBadgeTable(int* count) {
    if (count != nullptr) {
        *count = ROWF_BADGE_COUNT;
    }
    return ROWF_BADGES;
}

uint32_t ComputeOwnedBadgeMask(const SaveScanResult& scan, const Cartridge* cart) {
    if (!scan.found || cart == nullptr || !cart->IsOpen()) {
        return 0;
    }
    uint32_t mask = 0;
    for (const SaveBlockSummary& block : scan.blocks) {
        for (uint16_t itemId : block.badgeItemIds) {
            ItemRecord item;
            if (!cart->GetItemRecord(itemId, &item) || item.moveId == 0) {
                continue;
            }
            for (int b = 0; b < ROWF_BADGE_COUNT; b++) {
                if (ROWF_BADGES[b].moveId == item.moveId) {
                    mask |= (1u << b);
                    break;
                }
            }
        }
    }
    return mask;
}

int CountBits(uint32_t mask) {
    int count = 0;
    while (mask != 0) {
        count += static_cast<int>(mask & 1u);
        mask >>= 1;
    }
    return count;
}

}  // namespace cartridge
}  // namespace pce
