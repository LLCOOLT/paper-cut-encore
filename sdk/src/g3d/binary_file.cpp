#include "binary_file.h"

#include <string.h>

#include <mutex>

namespace pce {
namespace g3d {

namespace {

struct RelocationSection {
    uint64_t base;  // 0 in a file: its offsets count from the file's start
    uint32_t position;
    uint32_t size;
    uint32_t firstEntry;
    uint32_t entryCount;
};
static_assert(sizeof(RelocationSection) == 0x18, "RelocationSection layout");

/** `structCount` times: `offsetCount` offsets in a row, then `paddingCount` words that are none. */
struct RelocationEntry {
    uint32_t position;
    uint16_t structCount;
    uint8_t offsetCount;
    uint8_t paddingCount;
};
static_assert(sizeof(RelocationEntry) == 8, "RelocationEntry layout");

struct RelocationTable {
    char signature[4];
    uint32_t position;
    uint32_t sectionCount;
    uint32_t reserved;
};

/** Runs over the table: checks it, or with `apply` writes the pointers. */
template <bool Apply>
bool WalkTable(uint8_t* file, const RelocationTable& table, const RelocationSection* sections,
               const RelocationEntry* entries, uint64_t entryLimit, uint64_t fileSize) {
    for (uint32_t s = 0; s < table.sectionCount; s++) {
        const RelocationSection& section = sections[s];
        if (!Apply && (section.base != 0 || uint64_t(section.firstEntry) + section.entryCount > entryLimit)) {
            return false;
        }
        for (uint32_t e = 0; e < section.entryCount; e++) {
            const RelocationEntry& entry = entries[section.firstEntry + e];
            uint64_t position = entry.position;
            if (!Apply && ((position & 7) != 0 || position < sizeof(BinaryFileHeader))) {
                return false;
            }
            for (uint32_t i = 0; i < entry.structCount; i++) {
                for (uint32_t j = 0; j < entry.offsetCount; j++, position += 8) {
                    if (!Apply && position + 8 > fileSize) {
                        return false;
                    }
                    uint64_t offset;
                    memcpy(&offset, file + position, 8);
                    if (offset == 0) {
                        continue;
                    }
                    if (!Apply) {
                        // An empty array at the very end may point at the end.
                        if (offset > fileSize) {
                            return false;
                        }
                    } else if (offset <= fileSize) {  // a broken table can name a place twice
                        const uint64_t pointer = reinterpret_cast<uint64_t>(file) + offset;
                        memcpy(file + position, &pointer, 8);
                    }
                }
                position += uint64_t(entry.paddingCount) * 8;
            }
        }
    }
    return true;
}

}  // namespace

bool RelocateBinaryFile(void* data, const char* signature) {
    if (data == nullptr) {
        return false;
    }
    uint8_t* const file = static_cast<uint8_t*>(data);
    BinaryFileHeader* const header = static_cast<BinaryFileHeader*>(data);
    if (__atomic_load_n(&header->flag, __ATOMIC_ACQUIRE) & 1) {
        return true;
    }
    const size_t signatureLength = strlen(signature);
    if (memcmp(header->signature, signature, signatureLength) != 0 || header->byteOrderMark != 0xfeff) {
        return false;
    }
    // Two threads can ask for one file at the same time.
    static std::mutex s_Mutex;
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (header->flag & 1) {
        return true;
    }
    const uint64_t fileSize = header->fileSize;
    const uint64_t tablePosition = header->relocationOffset;
    if (tablePosition != 0) {
        if ((tablePosition & 7) != 0 || tablePosition + sizeof(RelocationTable) > fileSize) {
            return false;
        }
        const RelocationTable& table = *reinterpret_cast<const RelocationTable*>(file + tablePosition);
        const uint64_t entryPosition =
            tablePosition + sizeof(RelocationTable) + uint64_t(table.sectionCount) * sizeof(RelocationSection);
        if (memcmp(table.signature, "_RLT", 4) != 0 || table.position != tablePosition || entryPosition > fileSize) {
            return false;
        }
        const RelocationSection* sections = reinterpret_cast<const RelocationSection*>(&table + 1);
        const RelocationEntry* entries = reinterpret_cast<const RelocationEntry*>(file + entryPosition);
        const uint64_t entryLimit = (fileSize - entryPosition) / sizeof(RelocationEntry);
        // The offsets lie before the table, so that applying it does not change it.
        if (!WalkTable<false>(file, table, sections, entries, entryLimit, tablePosition)) {
            return false;
        }
        WalkTable<true>(file, table, sections, entries, entryLimit, tablePosition);
    }
    __atomic_store_n(&header->flag, static_cast<uint16_t>(header->flag | 1), __ATOMIC_RELEASE);
    return true;
}

}  // namespace g3d
}  // namespace pce
