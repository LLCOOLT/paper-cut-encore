#include "packed_file.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#define ZSTD_STATIC_LINKING_ONLY  // a decoder in memory of ours
#include "zstd/lib/zstd.h"

namespace pce {
namespace fs {
namespace {

#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
const int64_t STATES_SIZE_MAX = 48 << 20;
const size_t CHUNK_COUNT = 16;
#else
const int64_t STATES_SIZE_MAX = 160 << 20;
const size_t CHUNK_COUNT = 32;
#endif
const int64_t STEP_MIN = 4 << 20;
const size_t INPUT_SIZE = 0x40000;
const size_t WALK_SIZE = 0x80000;                 // under one lock: well below a millisecond
const uint64_t WINDOW_SIZE_MAX = 1ull << 27;      // what zstd's own decoder takes, too

ZSTD_DStream* Stream(void* stream) { return static_cast<ZSTD_DStream*>(stream); }

}  // namespace

PackedFile::PackedFile(const std::filesystem::path& path, int64_t wholeSize, int64_t begin, int64_t packedSize, int64_t size)
    : m_Path(path), m_WholeSize(wholeSize), m_Begin(begin), m_PackedSize(packedSize), m_Size(size) {}

PackedFile::~PackedFile() {
    m_IsClosing = true;
    if (m_Walker.joinable()) {
        m_Walker.join();
    }
}

Error PackedFile::ReadPacked(int64_t offset, void* buffer, size_t size) {
    if (m_Host == nullptr) {
        m_Host.reset(new HostFile(m_Path));
        if (m_Host->Size() != m_WholeSize) {  // (or another file is in its place)
            m_Host.reset();
            return Error_Unexpected;
        }
    }
    if (!m_Host->Read(m_Begin + offset, buffer, size)) {
        m_Host.reset();  // the card or drive is gone: the next read tries it anew
        m_Position = -1;
        return Error_Unexpected;
    }
    return Error_None;
}

Error PackedFile::Prepare() {
    if (m_IsDamaged) {
        return Error_DataCorrupted;
    }
    if (m_IsPrepared) {
        return Error_None;
    }
    uint8_t start[ZSTD_FRAMEHEADERSIZE_MAX];
    const size_t size = static_cast<size_t>(std::min<int64_t>(sizeof(start), m_PackedSize));
    if (const Error error = ReadPacked(0, start, size)) {
        return error;
    }
    // What the frame says of itself is compared before any memory is taken.
    ZSTD_frameHeader header;
    if (ZSTD_getFrameHeader(&header, start, size) != 0 || header.frameType != ZSTD_frame || header.dictID != 0 ||
        header.frameContentSize != static_cast<uint64_t>(m_Size) || header.windowSize > WINDOW_SIZE_MAX) {
        m_IsDamaged = true;
        return Error_DataCorrupted;
    }
    if (m_Size > WHOLE_SIZE_MAX) {
        m_Decoder.resize((ZSTD_estimateDStreamSize(static_cast<size_t>(header.windowSize)) + 7) / 8);
    }
    m_IsPrepared = true;
    return Error_None;
}

Error PackedFile::UnpackWhole(uint8_t* buffer) {
    std::vector<uint8_t> packed(static_cast<size_t>(m_PackedSize));
    if (const Error error = ReadPacked(0, packed.data(), packed.size())) {
        return error;
    }
    if (ZSTD_decompress(buffer, static_cast<size_t>(m_Size), packed.data(), packed.size()) != static_cast<size_t>(m_Size)) {
        m_IsDamaged = true;
        return Error_DataCorrupted;
    }
    return Error_None;
}

int64_t PackedFile::GetStep() const {
    const double states = static_cast<double>(STATES_SIZE_MAX) / static_cast<double>(m_Decoder.size() * 8);
    return std::max(STEP_MIN, static_cast<int64_t>(static_cast<double>(m_Size) / std::max(states, 1.0)));
}

int64_t PackedFile::GetFarthest() const {
    return std::max({m_States.empty() ? 0 : m_States.back().position, m_Front.position, m_Position});
}

void PackedFile::Keep(State* state) {
    const uint8_t* const memory = reinterpret_cast<const uint8_t*>(m_Decoder.data());
    state->position = m_Position;
    state->packedPosition = m_PackedPosition + static_cast<int64_t>(m_InputAt);
    state->memory.assign(memory, memory + m_Decoder.size() * 8);
}

Error PackedFile::Restart() {
    m_Stream = ZSTD_initStaticDStream(m_Decoder.data(), m_Decoder.size() * 8);
    if (m_Stream == nullptr || ZSTD_isError(ZSTD_initDStream(Stream(m_Stream)))) {
        return Error_Unexpected;
    }
    m_Position = m_PackedPosition = 0;
    m_InputAt = m_InputSize = 0;
    return Error_None;
}

Error PackedFile::GoBefore(int64_t position) {
    const State* best = nullptr;
    for (const State& state : m_States) {
        best = state.position <= position ? &state : best;
    }
    if (m_Front.position != 0 && m_Front.position <= position && (best == nullptr || best->position < m_Front.position)) {
        best = &m_Front;
    }
    const int64_t bestPosition = best != nullptr ? best->position : 0;
    if (m_Position >= bestPosition && m_Position <= position) {
        return Error_None;
    }
    if (m_IsJumping && m_Position > std::max(m_States.empty() ? 0 : m_States.back().position, m_Front.position) && best != &m_Front) {
        Keep(&m_Front);
    }
    if (best == nullptr) {
        return Restart();
    }
    memcpy(m_Decoder.data(), best->memory.data(), best->memory.size());
    m_Position = best->position;
    m_PackedPosition = best->packedPosition;
    m_InputAt = m_InputSize = 0;
    return Error_None;
}

Error PackedFile::Unpack(uint8_t* buffer, size_t size) {
    if (buffer == nullptr) {
        m_Unwanted.resize(CHUNK_SIZE);
    }
    m_Input.resize(INPUT_SIZE);
    while (size != 0) {
        if (m_InputAt == m_InputSize) {
            m_PackedPosition += static_cast<int64_t>(m_InputSize);
            m_InputAt = 0;
            m_InputSize = 0;
            const size_t next = static_cast<size_t>(std::min<int64_t>(INPUT_SIZE, m_PackedSize - m_PackedPosition));
            if (next != 0) {
                if (const Error error = ReadPacked(m_PackedPosition, m_Input.data(), next)) {
                    return error;
                }
            }
            m_InputSize = next;
        }
        ZSTD_inBuffer input = {m_Input.data(), m_InputSize, m_InputAt};
        ZSTD_outBuffer output = {buffer != nullptr ? buffer : m_Unwanted.data(), std::min(size, buffer != nullptr ? size : CHUNK_SIZE), 0};
        const size_t result = ZSTD_decompressStream(Stream(m_Stream), &output, &input);
        // (0: the frame is over)
        if (ZSTD_isError(result) || (output.pos == 0 && input.pos == m_InputAt) || (result == 0 && output.pos < size)) {
            m_Position = -1;
            m_IsDamaged = true;
            return Error_DataCorrupted;
        }
        m_InputAt = input.pos;
        m_Position += static_cast<int64_t>(output.pos);
        size -= output.pos;
        buffer = buffer != nullptr ? buffer + output.pos : nullptr;
        if (m_IsJumping && result != 0 && m_Position >= (m_States.empty() ? 0 : m_States.back().position) + GetStep()) {
            m_States.push_back({});
            Keep(&m_States.back());
            if (m_Front.position <= m_Position) {
                m_Front = {};
            }
        }
    }
    return Error_None;
}

Error PackedFile::ReadChunk(int64_t number, const std::vector<uint8_t>** bytes) {
    m_Chunks.resize(CHUNK_COUNT);
    Chunk* oldest = &m_Chunks[0];
    for (Chunk& chunk : m_Chunks) {
        if (chunk.number == number) {
            chunk.lastUse = ++m_Uses;
            *bytes = &chunk.bytes;
            return Error_None;
        }
        oldest = chunk.lastUse < oldest->lastUse ? &chunk : oldest;
    }
    const int64_t begin = number * static_cast<int64_t>(CHUNK_SIZE);
    Error error = GoBefore(begin);
    if (error == Error_None && m_Position < begin) {
        error = Unpack(nullptr, static_cast<size_t>(begin - m_Position));
    }
    if (error == Error_None) {
        oldest->number = -1;
        oldest->bytes.resize(static_cast<size_t>(std::min<int64_t>(CHUNK_SIZE, m_Size - begin)));
        error = Unpack(oldest->bytes.data(), oldest->bytes.size());
    }
    if (error == Error_None) {
        oldest->number = number;
        oldest->lastUse = ++m_Uses;
        *bytes = &oldest->bytes;
    }
    return error;
}

Error PackedFile::Read(int64_t offset, void* buffer, size_t size, size_t* readSize) {
    *readSize = 0;
    if (offset < 0 || offset >= m_Size) {
        return Error_None;
    }
    size = static_cast<size_t>(std::min<uint64_t>(size, static_cast<uint64_t>(m_Size - offset)));
    m_Waiting++;
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Waiting--;
    uint8_t* const out = static_cast<uint8_t*>(buffer);
    Error error = Prepare();
    if (error != Error_None) {
        return error;
    }
    if (m_Size <= WHOLE_SIZE_MAX) {
        if (m_Whole.empty() && size == static_cast<size_t>(m_Size)) {
            error = UnpackWhole(out);  // (who has all of it won't ask again)
        } else {
            if (m_Whole.empty()) {
                std::vector<uint8_t> whole(static_cast<size_t>(m_Size));
                error = UnpackWhole(whole.data());
                if (error == Error_None) {
                    m_Whole.swap(whole);
                }
            }
            if (error == Error_None) {
                memcpy(out, m_Whole.data() + offset, size);
            }
        }
        *readSize = error == Error_None ? size : 0;
        return error;
    }
    if (!m_IsJumping && offset != m_LastEnd) {
        // It isn't read from its beginning to its end.
        m_IsJumping = true;
        if (m_Position > GetStep()) {
            m_Position = -1;  // (its first states are missing)
        }
        m_Walker = std::thread([this] { Walk(); });
    }
    m_LastEnd = offset + static_cast<int64_t>(size);
    for (size_t done = 0; done < size;) {
        const int64_t at = offset + static_cast<int64_t>(done), number = at / static_cast<int64_t>(CHUNK_SIZE);
        const size_t in = static_cast<size_t>(at % static_cast<int64_t>(CHUNK_SIZE));
        const size_t left = size - done;
        if (m_Position == at && left >= CHUNK_SIZE) {
            // Large pieces need no copy: up to where the next chunk begins.
            const size_t count = std::min(left, 4 * CHUNK_SIZE - in);
            if ((error = Unpack(out + done, count)) != Error_None) {
                return error;
            }
            done += count;
            continue;
        }
        const std::vector<uint8_t>* bytes = nullptr;
        if ((error = ReadChunk(number, &bytes)) != Error_None) {
            return error;
        }
        const size_t count = std::min(left, bytes->size() - in);
        memcpy(out + done, bytes->data() + in, count);
        done += count;
    }
    *readSize = size;
    return Error_None;
}

void PackedFile::Walk() {
    const auto begin = std::chrono::steady_clock::now();
    while (!m_IsClosing) {
        if (m_Waiting != 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        const int64_t farthest = GetFarthest();
        // (behind the last state there is nothing left to do)
        if (farthest + GetStep() > m_Size || GoBefore(farthest) != Error_None ||
            Unpack(nullptr, static_cast<size_t>(std::min<int64_t>(WALK_SIZE, m_Size - m_Position))) != Error_None) {
            if (m_Size > 100 << 20) {
                fprintf(stderr, "[fs] a packed file of %d MB: %d places to go on from, after %d ms\n", static_cast<int>(m_Size >> 20), static_cast<int>(m_States.size()),
                        static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count()));
            }
            return;
        }
    }
}

}  // namespace fs
}  // namespace pce
