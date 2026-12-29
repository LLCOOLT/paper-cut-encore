// Only libopus's public functions are used, those that even RFC 6716's reference decoder has. The whole file stays in
// memory (a few MB of compressed music), so a loop can go back to any frame: the decoders start afresh a few packets
// before it and what comes up to it is thrown away (Opus needs about 80 ms to settle).

#include "opus_packets.h"

#include <opus.h>
#include <string.h>

#include <algorithm>

namespace pcc {
namespace audio {

namespace {

const int STREAMS_MAX = 8;
const int CHANNELS_MAX = 2 * STREAMS_MAX;
const int PACKET_SAMPLES_MAX = 5760;  // 120 ms at 48 kHz, the longest an Opus packet can be
const uint32_t PREROLL_PACKETS = 16;  // decoded again before a seek's target
const uint32_t SAMPLES_MAX = 0xF0000000;

/** Reads a frame's length, of one or two bytes. False: there is none. */
bool ReadLength(const uint8_t* data, size_t size, size_t* at, size_t* length) {
    if (*at >= size) {
        return false;
    }
    *length = data[(*at)++];
    if (*length >= 252) {
        if (*at >= size) {
            return false;
        }
        *length += size_t(data[(*at)++]) * 4;
    }
    return true;
}

/** All streams of a packet but the last are "self-delimited" (RFC 6716, appendix B): one more length, the last frame's,
 *  says where the stream ends. Writes the stream's part without it, an ordinary packet, to `out`. Gives how many bytes
 *  the part has in `data`; 0: it is damaged. */
size_t TakeStream(const uint8_t* data, size_t size, std::vector<uint8_t>* out) {
    if (size < 1) {
        return 0;
    }
    size_t at = 1, padding = 0, length = 0;
    size_t others = 0;       // the bytes of the frames whose length is given
    size_t likeTheLast = 0;  // how many more frames are as long as the last
    const int code = data[0] & 3;
    if (code == 1) {
        likeTheLast = 1;
    } else if (code == 2) {
        if (!ReadLength(data, size, &at, &others)) {
            return 0;
        }
    } else if (code == 3) {
        if (size < 2 || (data[1] & 0x3F) == 0) {
            return 0;
        }
        const uint8_t kind = data[at++];
        const size_t count = kind & 0x3F;
        if ((kind & 0x40) != 0) {
            uint8_t more;
            do {
                if (at >= size) {
                    return 0;
                }
                more = data[at++];
                padding += more == 255 ? 254 : more;
            } while (more == 255);
        }
        if ((kind & 0x80) == 0) {
            likeTheLast = count - 1;
        } else {
            for (size_t i = 0; i + 1 < count; i++) {
                if (!ReadLength(data, size, &at, &length)) {
                    return 0;
                }
                others += length;
            }
        }
    }
    const size_t header = at;
    if (!ReadLength(data, size, &at, &length)) {
        return 0;
    }
    const size_t body = others + (likeTheLast + 1) * length + padding;
    if (body > size - at) {
        return 0;
    }
    out->assign(data, data + header);
    out->insert(out->end(), data + at, data + at + body);
    return at + body;
}

int16_t ToSample(float value) {
    value *= 32768.0f;
    return int16_t(value > 32767.0f    ? 32767
                   : value < -32768.0f ? -32768
                                       : int(value < 0.0f ? value - 0.5f : value + 0.5f));
}

struct DecoderDeleter {
    void operator()(OpusDecoder* decoder) const { opus_decoder_destroy(decoder); }
};

class PacketStream : public Stream {
public:
    /** nullptr, or why it can't play. */
    const char* Open(std::vector<uint8_t> file, std::vector<OpusPacket> packets, const OpusLayout& layout);
    size_t Read(int16_t* out, size_t frames) override;
    bool Seek(uint32_t frame) override;

private:
    bool DecodeNext();

    std::vector<uint8_t> m_File;
    std::vector<OpusPacket> m_Packets;
    OpusLayout m_Layout;
    std::unique_ptr<OpusDecoder, DecoderDeleter> m_Decoders[STREAMS_MAX];
    uint32_t m_End = 0;      // the sample it ends at, those of `skip` counted
    size_t m_Next = 0;       // the next packet to decode
    uint32_t m_Discard = 0;  // samples still to throw away (the encoder's, a seek's pre-roll)
    uint32_t m_Position = 0;  // the next sample out, counted as m_End is
    std::vector<uint8_t> m_Part;  // one stream's part of a packet
    std::vector<float> m_Pcm;     // that decoded
    std::vector<int16_t> m_Out;   // the decoded packet
    int m_Have = 0, m_At = 0;     // frames in m_Out, and the next
};

const char* PacketStream::Open(std::vector<uint8_t> file, std::vector<OpusPacket> packets, const OpusLayout& layout) {
    m_File = std::move(file);
    m_Packets = std::move(packets);
    m_Layout = layout;
    const int places = layout.streams + layout.coupled;
    if (layout.channels < 1 || layout.channels > CHANNELS_MAX || layout.streams < 1 || layout.streams > STREAMS_MAX ||
        layout.coupled > layout.streams || places < layout.channels) {
        return "its channel layout isn't one this reads";
    }
    for (int i = 0; i < layout.channels; i++) {
        if (layout.mapping[i] != SILENT && layout.mapping[i] >= places) {
            return "its channel layout isn't one this reads";
        }
    }
    if (m_Packets.empty()) {
        return "it holds no Opus packets";
    }
    uint32_t total = 0;
    for (OpusPacket& packet : m_Packets) {
        const int samples = CountSamples(m_File.data() + packet.offset, packet.size);
        if (samples == 0 || total > SAMPLES_MAX) {
            return "an Opus packet in it can't be read";
        }
        packet.start = total;
        total += uint32_t(samples);
    }
    if (m_Layout.skip >= total) {
        m_Layout.skip = 0;
    }
    // (an Ogg file's last page says where: the encoder's padding after the music is cut off)
    m_End = layout.end > m_Layout.skip && layout.end < total ? layout.end : total;
    m_Info.channels = layout.channels;
    m_Info.rate = 48000;  // (Opus decodes at 48 kHz whatever a header says)
    m_Info.length = m_End - m_Layout.skip;
    if (layout.loopEnd > layout.loopStart && layout.loopEnd <= m_End && layout.loopStart < m_Info.length) {
        m_Info.loops = true;
        m_Info.loopStart = layout.loopStart;
        m_Info.loopEnd = std::min(layout.loopEnd, m_Info.length);
    }
    for (int i = 0; i < layout.streams; i++) {
        int status = 0;
        m_Decoders[i].reset(opus_decoder_create(48000, i < layout.coupled ? 2 : 1, &status));
        if (m_Decoders[i] == nullptr) {
            return "the Opus decoder couldn't start";
        }
    }
    m_Pcm.resize(PACKET_SAMPLES_MAX * 2);
    m_Out.resize(PACKET_SAMPLES_MAX * 2);
    m_Discard = m_Layout.skip;
    return nullptr;
}

/** Decodes the next packet into m_Out. False: there is none, or none that can be. */
bool PacketStream::DecodeNext() {
    if (m_Next >= m_Packets.size()) {
        return false;
    }
    const OpusPacket& packet = m_Packets[m_Next++];
    const uint8_t* data = m_File.data() + packet.offset;
    size_t size = packet.size;
    const int expected = CountSamples(data, size);
    int frames = 0;
    bool hasRight = false;
    for (int i = 0; i < m_Layout.streams; i++) {
        const bool isLast = i + 1 == m_Layout.streams;
        const int width = i < m_Layout.coupled ? 2 : 1;
        size_t used = size;
        int got = OPUS_INVALID_PACKET;
        if (isLast) {
            got = opus_decode_float(m_Decoders[i].get(), data, opus_int32(size), m_Pcm.data(), PACKET_SAMPLES_MAX, 0);
        } else {
            used = TakeStream(data, size, &m_Part);
            if (used != 0) {
                got = opus_decode_float(m_Decoders[i].get(), m_Part.data(), opus_int32(m_Part.size()), m_Pcm.data(),
                                        PACKET_SAMPLES_MAX, 0);
            }
        }
        if (got < 0) {
            // a bad packet: the decoder fills the gap from what came before
            got = opus_decode_float(m_Decoders[i].get(), nullptr, 0, m_Pcm.data(), expected, 0);
            used = size;
            if (got < 0) {
                return false;
            }
        }
        if (frames == 0) {
            frames = got;
            std::fill_n(m_Out.begin(), size_t(frames) * 2, int16_t(0));
        }
        // the file's first two channels, from where the mapping has them
        for (int c = 0; c < 2 && c < m_Layout.channels; c++) {
            const int place = m_Layout.mapping[c];
            if (place == SILENT) {
                continue;
            }
            const bool isCoupled = place < 2 * m_Layout.coupled;
            if ((isCoupled ? place / 2 : place - m_Layout.coupled) != i) {
                continue;
            }
            const int side = isCoupled ? place % 2 : 0;
            for (int k = 0; k < std::min(frames, got); k++) {
                m_Out[k * 2 + c] = ToSample(m_Pcm[k * width + side] * m_Layout.gain);
            }
            hasRight |= c == 1;
        }
        if (!isLast) {
            if (used >= size) {
                break;
            }
            data += used;
            size -= used;
        }
    }
    if (!hasRight) {
        for (int k = 0; k < frames; k++) {
            m_Out[k * 2 + 1] = m_Out[k * 2];
        }
    }
    const uint32_t drop = std::min(m_Discard, uint32_t(frames));
    m_Have = frames;
    m_At = int(drop);
    m_Discard -= drop;
    m_Position = packet.start + drop;
    return true;
}

size_t PacketStream::Read(int16_t* out, size_t frames) {
    size_t done = 0;
    while (done < frames) {
        if (m_At >= m_Have && !DecodeNext()) {
            break;
        }
        if (m_Position >= m_End) {
            break;
        }
        const size_t count = std::min({size_t(m_Have - m_At), frames - done, size_t(m_End - m_Position)});
        memcpy(out + done * 2, m_Out.data() + m_At * 2, count * 2 * sizeof(int16_t));
        m_At += int(count);
        m_Position += uint32_t(count);
        done += count;
    }
    return done;
}

bool PacketStream::Seek(uint32_t frame) {
    if (frame >= m_Info.length) {
        return false;
    }
    const uint32_t target = frame + m_Layout.skip;
    // the packet that holds it
    const auto isBefore = [](uint32_t sample, const OpusPacket& packet) { return sample < packet.start; };
    const auto after = std::upper_bound(m_Packets.begin(), m_Packets.end(), target, isBefore);
    const size_t holder = size_t(after - m_Packets.begin()) - 1;
    m_Next = holder > PREROLL_PACKETS ? holder - PREROLL_PACKETS : 0;
    for (int i = 0; i < m_Layout.streams; i++) {
        opus_decoder_ctl(m_Decoders[i].get(), OPUS_RESET_STATE);
    }
    m_Discard = target - m_Packets[m_Next].start;
    m_Have = m_At = 0;
    m_Position = m_Packets[m_Next].start;
    return true;
}

}  // namespace

int CountSamples(const uint8_t* packet, size_t size) {
    if (size < 1) {
        return 0;
    }
    const int frames = opus_packet_get_nb_frames(packet, opus_int32(size));
    const int each = opus_packet_get_samples_per_frame(packet, 48000);
    return frames > 0 && each > 0 && frames * each <= PACKET_SAMPLES_MAX ? frames * each : 0;
}

std::unique_ptr<Stream> OpenPackets(std::vector<uint8_t> file, std::vector<OpusPacket> packets,
                                    const OpusLayout& layout, const char** why) {
    auto stream = std::make_unique<PacketStream>();
    *why = stream->Open(std::move(file), std::move(packets), layout);
    if (*why != nullptr) {
        return nullptr;
    }
    return stream;
}

}  // namespace audio
}  // namespace pcc
