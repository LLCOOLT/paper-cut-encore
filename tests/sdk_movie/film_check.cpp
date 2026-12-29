// Decodes a film of your own copy of the game without the game (see build.sh).
// usage: film_check FILM.webm [PICTURES.nv12 [SOUND.pcm]]
// Says what the pictures cost; writes them (NV12) and the sound (16 bits, both channels in turn).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#endif

#include <algorithm>
#include <chrono>
#include <vector>

#include "../../sdk/src/movie/codec.h"

/** What all threads of this program had of the processor, in milliseconds. */
double GetProcessorTime() {
#ifdef _WIN32
    FILETIME begin, end, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &begin, &end, &kernel, &user);
    return ((static_cast<uint64_t>(kernel.dwHighDateTime + user.dwHighDateTime) << 32) + kernel.dwLowDateTime + user.dwLowDateTime) / 1e4;
#else
    rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    return (usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) * 1e3 + (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e3;
#endif
}

int main(int argc, char** argv) {
    FILE* in = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (in == nullptr) {
        puts("film_check FILM.webm [PICTURES.nv12 [SOUND.pcm]]");
        return 2;
    }
    fseek(in, 0, SEEK_END);
    const long size = ftell(in);
    rewind(in);
    uint8_t* data = static_cast<uint8_t*>(malloc(size));
    const bool isRead = fread(data, 1, size, in) == static_cast<size_t>(size);
    fclose(in);
    char why[80] = "";
    Webm* film = isRead ? webmOpen(data, size, why, sizeof(why)) : nullptr;
    if (film == nullptr) {
        printf("can't be read: %s\n", why);
        return 1;
    }
    movie::Track picture, tone;
    picture.info = film->video;
    tone.info = film->audio;
    std::unique_ptr<movie::Codec> codecs[2] = {tone.info.codec == WEBM_CODEC_VORBIS ? movie::MakeSound(tone) : nullptr, movie::MakePictures(picture)};
    FILE* out[2] = {argc > 3 ? fopen(argv[3], "wb") : nullptr, argc > 2 ? fopen(argv[2], "wb") : nullptr};
    std::vector<uint8_t> room[2];
    std::vector<double> costs[2];
    long long given[2] = {}, last[2] = {};
    for (int i = 0; i < film->frameCount; i++) {
        const WebmFrame& frame = film->frames[i];
        movie::Codec* codec = codecs[frame.video].get();
        if (codec == nullptr) {
            continue;
        }
        std::vector<uint8_t>& to = room[frame.video];
        to.resize(codec->GetOutputSize());
        const auto start = std::chrono::steady_clock::now();
        codec->Take(frame.data, frame.size, frame.timeNs / 1000, false);
        while (codec->IsReady()) {
            int64_t time = 0;
            const size_t count = codec->Give(to.data(), &time);
            given[frame.video] += count;
            last[frame.video] = time;
            if (out[frame.video] != nullptr) {
                fwrite(to.data(), 1, count, out[frame.video]);
            }
        }
        costs[frame.video].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    printf("processor: %.2f ms for each picture, all threads together\n", GetProcessorTime() / std::max(film->videoFrames, 1));
    for (int i = 1; i >= 0; i--) {
        std::vector<double>& c = costs[i];
        if (c.empty()) {
            continue;
        }
        double sum = 0;
        for (const double cost : c) {
            sum += cost;
        }
        std::sort(c.begin(), c.end());
        printf("%s: %zu samples, %lld bytes, the last at %.3f s; ms each: %.2f, 99 of 100 under %.2f, the longest %.2f\n",
               i ? "pictures" : "sound", c.size(), given[i], last[i] * 1e-6, sum / c.size(), c[c.size() * 99 / 100], c.back());
    }
    for (FILE* file : out) {
        if (file != nullptr) {
            fclose(file);
        }
    }
    webmClose(film);
    return 0;
}
