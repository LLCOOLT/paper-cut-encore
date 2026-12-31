#pragma once
// A file that lies in a container as one Zstandard frame. Such a frame can only be unpacked from its beginning, but the
// game reads its sounds here and there in a file of 650 MB. So a large file is never held whole: while it is unpacked the
// state of the decoder is kept every few megabytes, and a read goes on from the last one before it. A small file is
// unpacked at its first read and stays in memory while somebody has it open.

#include <stdint.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "mount.h"
#include "rom_tree.h"

namespace pce {
namespace fs {

/** Shared by all who have the file open. Any thread. */
class PackedFile {
public:
    /** `wholeSize`: the container's, as it was when its list was read. */
    PackedFile(const std::filesystem::path& path, int64_t wholeSize, int64_t begin, int64_t packedSize, int64_t size);
    ~PackedFile();
    PackedFile(const PackedFile&) = delete;
    PackedFile& operator=(const PackedFile&) = delete;

    int64_t GetSize() const { return m_Size; }
    /** Error_Unexpected: the container can't be read now. Error_DataCorrupted: it never will. */
    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize);

    /** The most that is held for one file: for its size and the decoder's (see GetStep). */
    static constexpr int64_t WHOLE_SIZE_MAX = 8 << 20;
    static constexpr size_t CHUNK_SIZE = 0x40000;

private:
    // The decoder as it was behind `position` bytes of the file. All of it, with the last bytes that it may repeat, lies in
    // m_Decoder, so a copy of that memory is enough. It has addresses in itself: it goes back to the same place.
    struct State {
        int64_t position = 0, packedPosition = 0;
        std::vector<uint8_t> memory;
    };
    struct Chunk {
        int64_t number = -1;
        uint64_t lastUse = 0;
        std::vector<uint8_t> bytes;
    };

    Error Prepare();
    Error ReadPacked(int64_t offset, void* buffer, size_t size);
    Error UnpackWhole(uint8_t* buffer);
    Error Restart();
    /** Goes to the last known state at or before `position`. */
    Error GoBefore(int64_t position);
    void Keep(State* state);
    /** The next `size` bytes; null: they are left out. */
    Error Unpack(uint8_t* buffer, size_t size);
    Error ReadChunk(int64_t number, const std::vector<uint8_t>** bytes);
    int64_t GetStep() const;
    int64_t GetFarthest() const;
    /** Goes through the file once, so that there are states everywhere. */
    void Walk();

    const std::filesystem::path m_Path;
    const int64_t m_WholeSize, m_Begin, m_PackedSize, m_Size;

    std::mutex m_Mutex;  // for all below
    std::atomic<int> m_Waiting{0};
    std::unique_ptr<HostFile> m_Host;
    bool m_IsPrepared = false, m_IsDamaged = false;
    std::vector<uint8_t> m_Whole;

    std::vector<uint64_t> m_Decoder;  // (for its alignment)
    void* m_Stream = nullptr;         // in m_Decoder
    int64_t m_Position = -1, m_PackedPosition = 0;  // -1: the decoder has to begin anew
    std::vector<uint8_t> m_Input, m_Unwanted;
    size_t m_InputAt = 0, m_InputSize = 0;
    std::vector<State> m_States;
    State m_Front;  // the farthest that was reached, when it is none of m_States
    std::vector<Chunk> m_Chunks;
    uint64_t m_Uses = 0;
    int64_t m_LastEnd = 0;  // of the read before
    bool m_IsJumping = false;
    std::atomic<bool> m_IsClosing{false};
    std::thread m_Walker;
};

}  // namespace fs
}  // namespace pce
