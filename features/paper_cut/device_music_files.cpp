// The player's own music files, read by Paper Cut's reader (port/music_files.h): WAV, OGG, MP3, FLAC and Ogg Opus, with the
// loops their tags give. What it doesn't know (M4A, WMA) the host's reader takes, where the system can play it.
#include "device_music_files.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>

#include "pce/audio.h"
#include "port/audio_mix.h"
#include "port/music.h"
#include "port/music_files.h"

namespace pce {
namespace paper_cut {
namespace {

const int RATE = audio::SAMPLE_RATE;

bool Open(const std::string& path, PortMusicDecoder* file) {
    memset(file, 0, sizeof(*file));
    if (portMusicFileOpenPlain(path.c_str(), file) == 0) {
        return false;
    }
    if (file->rate < 4000 || file->rate > 192000) {
        file->close(file->d);
        return false;
    }
    portMusicFileLoopSidecar(path.c_str(), file);
    portMusicFileLoopDone(file);
    return true;
}

/** Another rate becomes the mixer's 48000 by Paper Cut's own filter. */
class File : public audio::MusicFile {
public:
    explicit File(const PortMusicDecoder& file) : m_File(file), m_Speed(static_cast<double>(file.rate) / RATE) {
        portResamplerInit(&m_Resampler, m_Speed);
    }
    ~File() override { m_File.close(m_File.d); }

    int Read(float (*out)[2], int count) override {
        int done = 0;
        while (done < count) {
            if (m_File.rate == RATE) {
                if (m_At == m_Count && !fill()) {
                    break;
                }
                for (; m_At < m_Count && done < count; m_At++, done++) {
                    out[done][0] = m_Part[m_At * 2] / 32768.0f;
                    out[done][1] = m_Part[m_At * 2 + 1] / 32768.0f;
                }
                continue;
            }
            while (m_Between >= 1.0) {
                if (m_At == m_Count && !fill()) {
                    return done;
                }
                portResamplerPush(&m_Resampler, m_Part + m_At++ * 2);
                m_Between -= 1.0;
            }
            short pair[2];
            portResamplerOut(&m_Resampler, m_Between, pair);
            out[done][0] = pair[0] / 32768.0f;
            out[done][1] = pair[1] / 32768.0f;
            done++;
            m_Between += m_Speed;
        }
        return done;
    }

    bool Seek(int64_t frame) override {
        const int64_t length = m_File.length;
        const double place = static_cast<double>(frame) * m_Speed;
        const int64_t at = static_cast<int64_t>(place);
        // The filter hears what comes before the place, or a loop would begin with a click.
        const int64_t before = m_File.rate == RATE ? 0 : std::min<int64_t>(at, 2 * PORT_RS_HALF);
        if (frame < 0 || (length != 0 && at >= length) || m_File.seek(m_File.d, static_cast<unsigned>(at - before)) == 0) {
            return false;
        }
        m_At = m_Count = 0;
        if (m_File.rate != RATE) {
            portResamplerInit(&m_Resampler, m_Speed);
            m_Between = static_cast<double>(before) + (place - static_cast<double>(at)) + 1.0;
        }
        return true;
    }

    int64_t GetLength() const override { return static_cast<int64_t>(static_cast<double>(m_File.length) / m_Speed); }

private:
    bool fill() {
        m_At = 0;
        m_Count = std::max(m_File.read(m_File.d, m_Part, FRAMES), 0);
        return m_Count > 0;
    }

    static const int FRAMES = 1024;
    PortMusicDecoder m_File;
    double m_Speed;            // frames of the file for one of the mixer's
    double m_Between = 1.0;    // how far the next frame is past the last one that the filter got
    PortResampler m_Resampler;
    short m_Part[FRAMES * 2];
    int m_At = 0, m_Count = 0;
};

}  // namespace

std::unique_ptr<audio::MusicFile> OpenMusicFile(const std::string& path) {
    PortMusicDecoder file;
    return Open(path, &file) ? std::unique_ptr<audio::MusicFile>(new File(file)) : audio::OpenHostMusicFile(path);
}

bool GetMusicLoop(const std::string& path, int64_t* start, int64_t* end) {
    PortMusicDecoder file;
    if (!Open(path, &file)) {
        return false;
    }
    file.close(file.d);
    unsigned from = file.loopStart, to = file.loopEnd;
    if (gPortMusicLoopOverride != nullptr) {
        gPortMusicLoopOverride(path.c_str(), &from, &to);  // what the player's loop finder found comes first
    }
    if (to <= from || (file.length != 0 && to > file.length)) {
        return false;
    }
    *start = static_cast<int64_t>(from) * RATE / file.rate;
    *end = static_cast<int64_t>(to) * RATE / file.rate;
    return true;
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

int (*gPortMusicLoopOverride)(const char* path, unsigned* loopStart, unsigned* loopEnd) = nullptr;

int portMusicDecodeAll(const char* path, short** pcm, unsigned* frames, int* rate, unsigned* loopStart, unsigned* loopEnd,
                       unsigned maxFrames) {
    *pcm = nullptr;
    *frames = 0;
    PortMusicDecoder file;
    if (path == nullptr || !pce::paper_cut::Open(path, &file)) {
        return 0;
    }
    short* samples = nullptr;
    unsigned count = 0, room = 0;
    while (count < maxFrames) {
        if (count + 4096 > room) {
            room = room == 0 ? std::max(file.length, 1u << 20) + 4096 : room * 2;
            short* const more = static_cast<short*>(realloc(samples, static_cast<size_t>(room) * 2 * sizeof(short)));
            if (more == nullptr) {
                break;
            }
            samples = more;
        }
        const int read = file.read(file.d, samples + static_cast<size_t>(count) * 2, 4096);
        if (read <= 0) {
            break;
        }
        count += static_cast<unsigned>(read);
    }
    *rate = file.rate;
    *loopStart = file.loopStart;
    *loopEnd = file.loopEnd;
    file.close(file.d);
    if (count == 0) {
        free(samples);
        return 0;
    }
    *pcm = samples;  // given back with free by who asked
    *frames = std::min(count, maxFrames);
    return 1;
}

}  // extern "C"
