#include "whole_copy.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace pce {
namespace host {
namespace {

const size_t HEAD_SIZE = 0x1000;

uint32_t Get32(const unsigned char* at) { return at[0] | at[1] << 8 | at[2] << 16 | static_cast<uint32_t>(at[3]) << 24; }

/** Whether a Zstandard file has its last block. */
bool IsZstdWhole(files::RomFile& file, const unsigned char* head, uint64_t size) {
    const unsigned char flags = head[4];
    const bool isSingleSegment = (flags & 0x20) != 0;
    const int dictionarySizes[] = {0, 1, 2, 4};
    const int contentSizes[] = {isSingleSegment ? 1 : 0, 2, 4, 8};
    uint64_t at = 5 + (isSingleSegment ? 0 : 1) + dictionarySizes[flags & 3] + contentSizes[flags >> 6];
    bool isLast = false;
    while (!isLast) {
        unsigned char block[3];
        if (at + sizeof(block) > size) {
            return false;
        }
        if (at + sizeof(block) <= HEAD_SIZE) {
            std::memcpy(block, head + at, sizeof(block));
        } else {
            if (file.ReadAt(static_cast<int64_t>(at), block, sizeof(block)) != static_cast<int64_t>(sizeof(block))) {
                return false;
            }
        }
        const uint32_t value = block[0] | block[1] << 8 | block[2] << 16;
        isLast = (value & 1) != 0;
        const bool isRepeated = (value >> 1 & 3) == 1;  // one byte, many times
        at += sizeof(block) + (isRepeated ? 1 : value >> 3);
    }
    return at + ((flags & 4) != 0 ? 4 : 0) <= size;
}

bool IsWhole(files::RomFiles& game, const std::string& path, uint64_t size) {
    unsigned char head[HEAD_SIZE] = {};
    const std::unique_ptr<files::RomFile> file = game.OpenFile(path);
    if (file == nullptr || size == 0 || file->ReadAt(0, head, sizeof(head)) != static_cast<int64_t>(std::min<uint64_t>(size, sizeof(head)))) {
        return false;
    }
    if (size < 0x20) {
        return true;  // too short to tell
    }
    if (Get32(head) == 0xfd2fb528) {
        return IsZstdWhole(*file, head, size);
    }
    if (std::memcmp(head, "FSAR", 4) == 0) {
        return Get32(head + 0xc) <= size;
    }
    if (std::memcmp(head, "MsgStdBn", 8) == 0 || std::memcmp(head, "MsgPrjBn", 8) == 0) {
        return Get32(head + 0x12) <= size;
    }
    if (Get32(head) == 0x80000001) {  // Opus: where its sound begins, and there how long it is
        const uint64_t data = Get32(head + 0x10);
        return data + 8 > HEAD_SIZE ? data < size : data + 8 + Get32(head + data + 4) <= size;
    }
    return true;
}

typedef std::vector<std::pair<std::string, uint64_t>> Sizes;  // of the files, by their places

void ListAll(files::RomFiles& game, const std::string& folder, Sizes* files) {
    std::vector<files::RomEntry> entries;
    game.List(folder, &entries);
    for (const files::RomEntry& entry : entries) {
        const std::string path = folder.empty() ? entry.name : folder + "/" + entry.name;
        if (entry.isFolder) {
            ListAll(game, path, files);
        } else {
            files->emplace_back(path, entry.size);
        }
    }
}

}  // namespace

std::string FindCutFile(files::RomFiles& game, const std::function<void(double)>& progress, const std::atomic<bool>& isCancelled) {
    Sizes files;
    ListAll(game, "", &files);
    for (size_t i = 0; i < files.size() && !isCancelled; i++) {
        const std::string extension = files[i].first.substr(std::min(files[i].first.rfind('.'), files[i].first.size()));
        // (nothing else in the folder is the game's to judge: notes, pictures of the system)
        if ((extension == ".zst" || extension == ".bfsar" || extension == ".msbt" || extension == ".msbp" || extension == ".opus") &&
            !IsWhole(game, files[i].first, files[i].second)) {
            return files[i].first;
        }
        if (i % 64 == 0) {
            progress(static_cast<double>(i) / static_cast<double>(files.size()));
        }
    }
    return {};
}

}  // namespace host
}  // namespace pce
