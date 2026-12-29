#include "whole_copy.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace pce {
namespace host {
namespace {

namespace stdfs = std::filesystem;

const size_t HEAD_SIZE = 0x1000;

uint32_t Get32(const unsigned char* at) { return at[0] | at[1] << 8 | at[2] << 16 | static_cast<uint32_t>(at[3]) << 24; }

/** Whether a Zstandard file has its last block. */
bool IsZstdWhole(std::ifstream& file, const unsigned char* head, uint64_t size) {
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
            file.seekg(static_cast<std::streamoff>(at));
            if (!file.read(reinterpret_cast<char*>(block), sizeof(block))) {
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

bool IsWhole(const stdfs::path& path, uint64_t size) {
    unsigned char head[HEAD_SIZE] = {};
    std::ifstream file(path, std::ios::binary);
    if (!file || size == 0) {
        return false;
    }
    file.read(reinterpret_cast<char*>(head), sizeof(head));
    if (static_cast<uint64_t>(file.gcount()) != std::min<uint64_t>(size, sizeof(head))) {
        return false;
    }
    file.clear();
    if (size < 0x20) {
        return true;  // too short to tell
    }
    if (Get32(head) == 0xfd2fb528) {
        return IsZstdWhole(file, head, size);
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

}  // namespace

std::string FindCutFile(const stdfs::path& game, const std::function<void(double)>& progress, const std::atomic<bool>& isCancelled) {
    std::vector<std::pair<stdfs::path, uint64_t>> files;
    std::error_code error;
    for (stdfs::recursive_directory_iterator at(game, error), end; !error && at != end; at.increment(error)) {
        std::error_code unknown;
        if (at->is_regular_file(unknown)) {
            files.emplace_back(at->path(), at->file_size(unknown));
        }
    }
    for (size_t i = 0; i < files.size() && !isCancelled; i++) {
        const std::string extension = files[i].first.extension().string();
        // (nothing else in the folder is the game's to judge: notes, pictures of the system)
        if ((extension == ".zst" || extension == ".bfsar" || extension == ".msbt" || extension == ".msbp" || extension == ".opus") &&
            !IsWhole(files[i].first, files[i].second)) {
            return files[i].first.lexically_relative(game).generic_u8string();
        }
        if (i % 64 == 0) {
            progress(static_cast<double>(i) / static_cast<double>(files.size()));
        }
    }
    return {};
}

}  // namespace host
}  // namespace pce
