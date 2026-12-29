// BRSTM: the RSTM header, HEAD (the stream, its tracks, each channel's ADPCM coefficients and loop history) and DATA
// (blocks, each with the channels one after another). Written from the format's public description (WiiBrew, "BRSTM
// file"). Big-endian throughout.

#include <string.h>

#include <algorithm>
#include <new>

#include "pcc/audio.h"

namespace pcc {
namespace audio {

namespace {

const uint32_t BLOCK_MAX = 0x40000;
const uint32_t HEAD_MAX = 0x2000;
const uint32_t FRAME_SAMPLES = 14, FRAME_BYTES = 8;  // ADPCM's

enum Codec { CODEC_PCM8 = 0, CODEC_PCM16 = 1, CODEC_ADPCM = 2 };

uint32_t Get32(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

uint16_t Get16(const uint8_t* p) {
    return uint16_t(p[0] << 8 | p[1]);
}

/** The two samples before a place, which ADPCM goes on from. */
struct History {
    int16_t last = 0, before = 0;
};

struct Channel {
    int16_t coefficients[16] = {};
    History now, loop;  // loop: just before the loop's first sample
    std::vector<uint8_t> block;
    std::vector<History> starts;  // each block's starting history as decoded, where known (Brstm::m_Known)
};

class Brstm : public Stream {
public:
    /** nullptr, or why it can't play. */
    const char* Open(ReadFunction read);
    size_t Read(int16_t* out, size_t frames) override;
    bool Seek(uint32_t frame) override;

private:
    bool ReadAll(uint64_t offset, void* out, size_t size) { return m_Read(offset, out, size) == size; }
    bool LoadBlock(uint32_t block);
    bool DecodeOne(int16_t out[2]);
    bool SkipTo(uint32_t frame);

    ReadFunction m_Read;
    int m_Codec = 0;
    int m_Used = 0;  // channels decoded: 1 or 2
    uint32_t m_DataAt = 0, m_Blocks = 0, m_BlockSize = 0, m_BlockSamples = 0;
    uint32_t m_LastSize = 0, m_LastSamples = 0, m_LastPadded = 0;  // the last block's
    std::vector<uint8_t> m_Known;  // for each block: its starting history is in each channel's `starts`
    Channel m_Channels[2];
    uint32_t m_Block = UINT32_MAX;  // the block loaded
    uint64_t m_Position = 0;        // the next frame
};

const char* Brstm::Open(ReadFunction read) {
    m_Read = std::move(read);
    uint8_t header[0x40];
    if (!m_Read || !ReadAll(0, header, sizeof(header))) {
        return "too short";
    }
    if (memcmp(header, "RSTM", 4) != 0 || Get16(header + 4) != 0xFEFF) {
        return "not a BRSTM";
    }
    const uint32_t headAt = Get32(header + 0x10), size = Get32(header + 0x14);
    if (size < 0x40 || size > HEAD_MAX) {
        return "no HEAD";
    }
    std::vector<uint8_t> bytes(size);
    const uint8_t* head = bytes.data();
    if (!ReadAll(headAt, bytes.data(), size) || memcmp(head, "HEAD", 4) != 0) {
        return "no HEAD";
    }
    // three references (marker, offset from HEAD + 8): the stream, its tracks, its channels
    if (Get32(head + 12) > size - 8 || Get32(head + 28) > size - 8) {
        return "HEAD too short";
    }
    const uint32_t streamAt = 8 + Get32(head + 12), channelsAt = 8 + Get32(head + 28);
    if (streamAt > size - 0x34 || channelsAt > size - 4) {
        return "HEAD too short";
    }
    const uint8_t* stream = head + streamAt;
    m_Codec = stream[0];
    m_Info.loops = stream[1] != 0;
    m_Info.channels = stream[2];
    m_Info.rate = Get16(stream + 4);
    m_Info.loopStart = Get32(stream + 8);
    m_Info.length = Get32(stream + 12);
    m_DataAt = Get32(stream + 16);
    m_Blocks = Get32(stream + 20);
    m_BlockSize = Get32(stream + 24);
    m_BlockSamples = Get32(stream + 28);
    m_LastSize = Get32(stream + 32);
    m_LastSamples = Get32(stream + 36);
    m_LastPadded = Get32(stream + 40);
    if (m_Codec > CODEC_ADPCM) {
        return "an unknown codec";
    }
    if (m_Info.channels < 1 || m_Info.channels > 16 || m_Blocks == 0 || m_Blocks > 0x100000 || m_BlockSize == 0 ||
        m_BlockSize > BLOCK_MAX || m_LastPadded > BLOCK_MAX || m_BlockSamples == 0 || m_Info.rate == 0) {
        return "a stream with no data";
    }
    const uint64_t blockBytes = m_Codec == CODEC_ADPCM
                                    ? (uint64_t(m_BlockSamples) + FRAME_SAMPLES - 1) / FRAME_SAMPLES * FRAME_BYTES
                                    : uint64_t(m_BlockSamples) * (m_Codec == CODEC_PCM16 ? 2 : 1);
    if (blockBytes > m_BlockSize) {
        return "bad block sample count";
    }
    if (m_Info.loopStart >= m_Info.length) {
        m_Info.loops = false;
    }
    if (m_Info.loops) {
        m_Info.loopEnd = m_Info.length;
    } else {
        m_Info.loopStart = 0;
    }
    m_Used = m_Info.channels >= 2 ? 2 : 1;
    if (head[channelsAt] < m_Used || uint64_t(channelsAt) + 4 + m_Used * 8 > size) {
        return "fewer channels than it says";
    }
    for (int i = 0; i < m_Used; i++) {
        Channel& channel = m_Channels[i];
        channel.block.resize(std::max(m_BlockSize, m_LastPadded));
        if (m_Codec != CODEC_ADPCM) {
            continue;
        }
        const uint32_t reference = Get32(head + channelsAt + 4 + i * 8 + 4);
        if (reference > size - 16) {
            return "a channel past HEAD";
        }
        const uint32_t offset = Get32(head + 8 + reference + 4);
        if (offset > size - 8 || 8 + offset > size - 0x2E) {
            return "a channel past HEAD";
        }
        const uint8_t* adpcm = head + 8 + offset;
        for (int k = 0; k < 16; k++) {
            channel.coefficients[k] = int16_t(Get16(adpcm + k * 2));
        }
        channel.now.last = int16_t(Get16(adpcm + 0x24));
        channel.now.before = int16_t(Get16(adpcm + 0x26));
        channel.loop.last = int16_t(Get16(adpcm + 0x2A));
        channel.loop.before = int16_t(Get16(adpcm + 0x2C));
        // The seek history. The file's own table, ADPC, is no help: its entries are one every 1024 samples (not a
        // block's), and even there they are the encoder's samples, not the decode's (one stream's entry 1 is 15001,
        // 10568 where the decode has 15202, 10857), so a seek from it opened on wrong history: a transient for the
        // first milliseconds. Each block's starting history is kept as decoded instead (block 0's is the header's),
        // and a seek decodes on from the nearest one known (or the loop start's) to its frame.
        channel.starts.resize(m_Blocks);
        channel.starts[0] = channel.now;
    }
    if (m_Codec == CODEC_ADPCM) {
        m_Known.resize(m_Blocks);
        m_Known[0] = 1;
    }
    return nullptr;
}

bool Brstm::LoadBlock(uint32_t block) {
    const bool isLast = block + 1 == m_Blocks;
    const uint32_t size = isLast ? m_LastPadded : m_BlockSize;
    const uint32_t filled = isLast ? std::min(m_LastSize, size) : size;
    const uint64_t start = m_DataAt + uint64_t(block) * m_BlockSize * uint32_t(m_Info.channels);
    m_Block = UINT32_MAX;  // (a read that fails leaves a part of this one in the last one's place)
    for (int i = 0; i < m_Used; i++) {
        std::vector<uint8_t>& bytes = m_Channels[i].block;
        if (!ReadAll(start + uint64_t(i) * size, bytes.data(), filled)) {
            return false;
        }
        // (a damaged file can have more samples in its last block than bytes: silence, not the block before)
        std::fill(bytes.begin() + filled, bytes.end(), uint8_t(0));
    }
    m_Block = block;
    return true;
}

/** The next frame of each channel used. */
bool Brstm::DecodeOne(int16_t out[2]) {
    const uint64_t block = m_Position / m_BlockSamples;
    const uint32_t sample = uint32_t(m_Position % m_BlockSamples);
    if (m_Position >= m_Info.length || block >= m_Blocks || (block != m_Block && !LoadBlock(uint32_t(block)))) {
        return false;
    }
    if (sample == 0 && !m_Known.empty() && !m_Known[block]) {
        for (int i = 0; i < m_Used; i++) {
            m_Channels[i].starts[block] = m_Channels[i].now;
        }
        m_Known[block] = 1;
    }
    for (int i = 0; i < m_Used; i++) {
        Channel& channel = m_Channels[i];
        if (m_Codec == CODEC_ADPCM) {
            // one sample: its nibble moved to the frame's first place
            const uint8_t* frame = channel.block.data() + sample / FRAME_SAMPLES * FRAME_BYTES;
            const uint32_t index = sample % FRAME_SAMPLES;
            const uint8_t byte = frame[1 + index / 2];
            const uint8_t one[2] = {frame[0], uint8_t(((index & 1) != 0 ? byte & 0xF : byte >> 4) << 4)};
            DecodeAdpcm(one, channel.coefficients, &channel.now.last, &channel.now.before, &out[i], 1);
        } else if (m_Codec == CODEC_PCM16) {
            out[i] = int16_t(Get16(channel.block.data() + sample * 2));
        } else {
            out[i] = int16_t(int8_t(channel.block[sample]) * 256);
        }
    }
    m_Position++;
    return true;
}

size_t Brstm::Read(int16_t* out, size_t frames) {
    size_t done = 0;
    int16_t one[2];
    while (done < frames && DecodeOne(one)) {
        out[done * 2] = one[0];
        out[done * 2 + 1] = m_Used == 2 ? one[1] : one[0];
        done++;
    }
    return done;
}

/** On to `frame` from here, where the history is right: whole ADPCM frames where it can, each block's starting history
 *  kept on the way (DecodeOne). */
bool Brstm::SkipTo(uint32_t frame) {
    int16_t drop[FRAME_SAMPLES];
    while (m_Position < frame) {
        const uint64_t block = m_Position / m_BlockSamples;
        const uint32_t sample = uint32_t(m_Position % m_BlockSamples);
        const uint32_t inBlock = block + 1 == m_Blocks ? std::min(m_LastSamples, m_BlockSamples) : m_BlockSamples;
        if (sample != 0 && sample % FRAME_SAMPLES == 0 && m_Position + FRAME_SAMPLES <= frame &&
            uint64_t(sample) + FRAME_SAMPLES <= inBlock && block == m_Block) {
            for (int i = 0; i < m_Used; i++) {
                Channel& channel = m_Channels[i];
                DecodeAdpcm(channel.block.data() + sample / FRAME_SAMPLES * FRAME_BYTES, channel.coefficients,
                            &channel.now.last, &channel.now.before, drop, FRAME_SAMPLES);
            }
            m_Position += FRAME_SAMPLES;
        } else if (!DecodeOne(drop)) {
            return false;
        }
    }
    return true;
}

bool Brstm::Seek(uint32_t frame) {
    if (frame >= m_Info.length) {
        return false;
    }
    if (m_Codec != CODEC_ADPCM) {
        m_Position = frame;
        return true;
    }
    // The nearest place before `frame` whose history is the decode's: a block's start already decoded through, the loop
    // start (its history is the header's, the decode's own there), or where it is now.
    uint32_t block = std::min(frame / m_BlockSamples, m_Blocks - 1);
    while (block > 0 && !m_Known[block]) {
        block--;
    }
    const uint64_t start = uint64_t(block) * m_BlockSamples;
    const bool toLoop = m_Info.loops && frame == m_Info.loopStart;
    if (!toLoop && m_Position <= frame && m_Position >= start) {
        // on from here: its history is right
    } else if (toLoop || (m_Info.loops && m_Info.loopStart <= frame && m_Info.loopStart > start)) {
        for (int i = 0; i < m_Used; i++) {
            m_Channels[i].now = m_Channels[i].loop;
        }
        m_Position = m_Info.loopStart;
    } else {
        for (int i = 0; i < m_Used; i++) {
            m_Channels[i].now = m_Channels[i].starts[block];
        }
        m_Position = start;
    }
    return SkipTo(frame);
}

}  // namespace

void DecodeAdpcm(const uint8_t* frame, const int16_t* coefficients, int16_t* last, int16_t* before, int16_t* out,
                 int count) {
    const int scale = 1 << (frame[0] & 0xF);
    const int16_t* pair = coefficients + (frame[0] >> 4 & 7) * 2;
    for (int i = 0; i < count && i < int(FRAME_SAMPLES); i++) {
        const int raw = (i & 1) != 0 ? frame[1 + i / 2] & 0xF : frame[1 + i / 2] >> 4;
        const int nibble = raw >= 8 ? raw - 16 : raw;
        // (64 bits: a damaged file's coefficients can pass 32 before the shift)
        const int64_t sum =
            int64_t(nibble) * scale * 2048 + 1024 + int64_t(pair[0]) * *last + int64_t(pair[1]) * *before;
        *before = *last;
        *last = int16_t(std::clamp<int64_t>(sum >> 11, -32768, 32767));
        out[i] = *last;
    }
}

std::unique_ptr<Stream> OpenBrstm(ReadFunction read, std::string* error) {
    const char* why = nullptr;
    try {
        auto stream = std::make_unique<Brstm>();
        why = stream->Open(std::move(read));
        if (why == nullptr) {
            return stream;
        }
    } catch (const std::bad_alloc&) {
        why = "out of memory";
    }
    if (error != nullptr) {
        *error = why;
    }
    return nullptr;
}

}  // namespace audio
}  // namespace pcc
