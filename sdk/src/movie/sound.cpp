// The sound of a film: Vorbis through stb_vorbis (whose code is compiled with the player's own music).

#include <math.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "codec.h"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace movie {
namespace {

// The game's sound thread takes pieces of 8 KB at most (MovieAudioOutputHandler::m_ChunkCapacity).
const size_t PIECE_BYTES = 0x2000;

struct Packet {
    const uint8_t* data;
    size_t size;
};

/** Adds a page of an Ogg stream with these whole packets: stb_vorbis reads no bare ones. False if they don't fit in one. */
bool AddPage(std::vector<uint8_t>* to, uint8_t type, uint32_t number, const Packet* packets, int count) {
    uint8_t lengths[255];
    size_t lengthCount = 0;
    for (int i = 0; i < count; i++) {
        size_t left = packets[i].size;
        if (lengthCount + left / 255 + 1 > sizeof(lengths)) {
            return false;
        }
        for (; left >= 255; left -= 255) {
            lengths[lengthCount++] = 255;
        }
        lengths[lengthCount++] = static_cast<uint8_t>(left);
    }
    // Without a position (-1), so that nothing is cut from the end. The checksum stays 0: it is only looked at when the
    // place in a stream is searched for, and here every page comes in turn.
    uint8_t head[27] = {'O', 'g', 'g', 'S', 0, type};
    memset(head + 6, (type & 2) != 0 ? 0 : 0xff, 8);
    head[14] = 1;
    for (int i = 0; i < 4; i++) {
        head[18 + i] = static_cast<uint8_t>(number >> (8 * i));
    }
    head[26] = static_cast<uint8_t>(lengthCount);
    to->insert(to->end(), head, head + sizeof(head));
    to->insert(to->end(), lengths, lengths + lengthCount);
    for (int i = 0; i < count; i++) {
        to->insert(to->end(), packets[i].data, packets[i].data + packets[i].size);
    }
    return true;
}

class Sound : public Codec {
public:
    explicit Sound(const Track& track) : m_Info(track.info) { Open(); }
    ~Sound() override { Close(); }

    bool IsOpen() const { return m_Vorbis != nullptr; }
    size_t GetOutputSize() const override { return PIECE_BYTES; }

    void Take(const uint8_t* data, size_t size, int64_t time, bool) override {
        m_Samples.clear();
        m_Given = 0;
        m_Time = time;
        m_Page.clear();
        const Packet packet = {data, size};
        if (m_Vorbis == nullptr || !AddPage(&m_Page, 0, m_Number++, &packet, 1)) {
            return;
        }
        size_t at = 0;
        while (at < m_Page.size()) {
            int channels = 0, count = 0;
            float** samples = nullptr;
            const int used = stb_vorbis_decode_frame_pushdata(m_Vorbis, m_Page.data() + at, static_cast<int>(m_Page.size() - at),
                                                              &channels, &samples, &count);
            if (used <= 0) {
                break;
            }
            at += used;
            for (int i = 0; i < count; i++) {
                for (int c = 0; c < m_Info.channels; c++) {
                    const float value = c < channels ? samples[c][i] : 0.0f;
                    m_Samples.push_back(static_cast<int16_t>(lrintf(std::clamp(value, -1.0f, 1.0f) * 32767.0f)));
                }
            }
        }
    }

    bool IsReady() override { return m_Given < m_Samples.size(); }

    size_t Give(uint8_t* to, int64_t* time) override {
        const size_t room = PIECE_BYTES / (sizeof(int16_t) * m_Info.channels) * m_Info.channels;
        const size_t count = std::min(m_Samples.size() - m_Given, room);
        memcpy(to, m_Samples.data() + m_Given, count * sizeof(int16_t));
        *time = m_Time + static_cast<int64_t>(m_Given / m_Info.channels) * 1000000 / m_Info.rate;
        m_Given += count;
        return count * sizeof(int16_t);
    }

    void Reset() override {
        Close();
        Open();
    }

private:
    /** The three headers are in the track's description: the lengths of the first two, then all three. */
    void Open() {
        m_Samples.clear();
        m_Given = 0;
        const uint8_t* at = m_Info.priv;
        const uint8_t* const end = at + m_Info.privSize;
        if (at == nullptr || m_Info.channels < 1 || m_Info.channels > 6 || m_Info.rate <= 0 || at == end || *at++ != 2) {
            return;
        }
        Packet headers[3];
        size_t sum = 0;
        for (int i = 0; i < 2; i++) {
            headers[i].size = 0;
            uint8_t part;
            do {
                if (at == end) {
                    return;
                }
                part = *at++;
                headers[i].size += part;
            } while (part == 255);
            sum += headers[i].size;
        }
        if (sum > static_cast<size_t>(end - at)) {
            return;
        }
        headers[2].size = end - at - sum;
        for (Packet& header : headers) {
            header.data = at;
            at += header.size;
        }
        std::vector<uint8_t> stream;
        if (!AddPage(&stream, 2, 0, headers, 1) || !AddPage(&stream, 0, 1, headers + 1, 2)) {
            return;
        }
        m_Number = 2;
        int used = 0, error = 0;
        m_Vorbis = stb_vorbis_open_pushdata(stream.data(), static_cast<int>(stream.size()), &used, &error, nullptr);
    }
    void Close() {
        if (m_Vorbis != nullptr) {
            stb_vorbis_close(m_Vorbis);
            m_Vorbis = nullptr;
        }
    }

    const WebmTrack m_Info;
    stb_vorbis* m_Vorbis = nullptr;
    uint32_t m_Number = 0;
    std::vector<uint8_t> m_Page;
    std::vector<int16_t> m_Samples;
    size_t m_Given = 0;
    int64_t m_Time = 0;
};

}  // namespace

std::unique_ptr<Codec> MakeSound(const Track& track) {
    std::unique_ptr<Sound> sound(new Sound(track));
    return sound->IsOpen() ? std::move(sound) : nullptr;
}

}  // namespace movie
