// The GameCube game's own music in the place of this one's (the setting "gc_music"), from the player's own disc: an image of it
// or the folder with its files. The streams of the disc are read where they are; which of them a track is, Paper Cut's list says
// (port/gc_music_files.h), and which track a stream of this game is, linked_music.h.
#include "linked_gamecube.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "linked_music.h"
#include "pce/music.h"
#include "port/gc_music_files.h"
#include "port/settings.h"
#include "pouch/pouch.h"

namespace linked {
namespace {

namespace stdfs = std::filesystem;
using namespace pce;

const char FILE_NAME[] = "linked_gamecube.txt";
const char PREFIX[] = "gcdisc:";
const uint32_t MAGIC = 0xC2339F3D;  // of every GameCube disc, at MAGIC_AT
const uint32_t MAGIC_AT = 0x1c, FILES_AT = 0x424;
const uint32_t LIST_MAX = 4 << 20;  // the disc's list of files is much smaller
const int64_t STREAM_MAX = 64 << 20;

uint32_t Read32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3]; }
int16_t Read16(const uint8_t* p) { return static_cast<int16_t>(p[0] << 8 | p[1]); }

/** Where a stream lies: in a file of its own, or in the image. */
struct Place {
    std::string path;
    int64_t offset = 0, size = 0;
};
typedef std::map<std::string, Place> Tracks;  // by the name without ".stm"

std::mutex s_Lock;  // (the music is asked for on the sound's threads)
std::string s_Source;
Tracks s_Tracks;
bool s_IsRead = false;

bool TakeName(const std::string& file, std::string* name) {
    const size_t length = file.size();
    if (length <= 4 || file.compare(length - 4, 4, ".stm") != 0) {
        return false;
    }
    *name = file.substr(0, length - 4);
    return true;
}

bool ReadImage(const std::string& path, Tracks* tracks) {
    std::ifstream file(stdfs::u8path(path), std::ios::binary);
    uint8_t head[FILES_AT + 8];
    if (!file.read(reinterpret_cast<char*>(head), sizeof(head)) || Read32(head + MAGIC_AT) != MAGIC) {
        return false;
    }
    const uint32_t at = Read32(head + FILES_AT), size = Read32(head + FILES_AT + 4);
    if (size < 12 || size > LIST_MAX) {
        return false;
    }
    std::vector<uint8_t> list(size);
    file.seekg(at);
    if (!file.read(reinterpret_cast<char*>(list.data()), size)) {
        return false;
    }
    const uint32_t count = Read32(&list[8]);
    if (count > size / 12) {
        return false;
    }
    const char* const names = reinterpret_cast<const char*>(&list[0]) + 12 * static_cast<size_t>(count);
    const size_t namesSize = size - 12 * static_cast<size_t>(count);
    for (uint32_t i = 1; i < count; i++) {
        const uint8_t* const entry = &list[12 * static_cast<size_t>(i)];
        const uint32_t name = Read32(entry) & 0xffffff;
        std::string plain;
        if (entry[0] == 0 && name < namesSize && TakeName(std::string(names + name, strnlen(names + name, namesSize - name)), &plain)) {
            (*tracks)[plain] = {path, Read32(entry + 4), Read32(entry + 8)};
        }
    }
    return true;
}

void ReadFolder(const std::string& path, Tracks* tracks) {
    for (const char* below : {"", "sound/stream", "files/sound/stream", "stream", "DATA/files/sound/stream"}) {
        std::error_code error;
        for (const auto& entry : stdfs::directory_iterator(stdfs::u8path(path) / below, error)) {
            std::string plain;
            if (TakeName(entry.path().filename().u8string(), &plain)) {
                (*tracks)[plain] = {entry.path().u8string(), 0, static_cast<int64_t>(entry.file_size(error))};
            }
        }
        if (!tracks->empty()) {
            return;
        }
    }
}

/** The streams of a linked file or folder. False: it is none of that game's. */
bool ReadSource(const std::string& path, Tracks* tracks) {
    std::error_code error;
    if (stdfs::is_directory(stdfs::u8path(path), error)) {
        ReadFolder(path, tracks);
    } else if (!ReadImage(path, tracks)) {
        return false;
    }
    // (other games have such files too: the town's music has to be there)
    return tracks->count(portGcMusicFile("BGM_STG0_GOR1", nullptr)) != 0;
}

/** Under the lock. */
void ReadKept() {
    if (s_IsRead) {
        return;
    }
    s_IsRead = true;
    const char* const test = getenv("PCE_GC_DISC");  // (a test's own)
    const std::vector<std::string> lines = features::ReadLines(FILE_NAME);
    s_Source = test != nullptr ? test : lines.empty() ? "" : lines[0];
    if (!s_Source.empty() && !ReadSource(s_Source, &s_Tracks)) {
        s_Tracks.clear();
    }
    if (!s_Source.empty()) {
        fprintf(stderr, "[gc music] %s: %d streams\n", s_Source.c_str(), static_cast<int>(s_Tracks.size()));
    }
}

// ---- A stream of the disc ----

/** Two channels of the console's own compression, 14 samples in 8 bytes, brought to the program's 48000 a second. */
class Stream : public audio::MusicFile {
public:
    static std::unique_ptr<audio::MusicFile> Open(const Place& place, float gain) {
        std::ifstream file(stdfs::u8path(place.path), std::ios::binary);
        std::vector<uint8_t> data(static_cast<size_t>(std::clamp<int64_t>(place.size, 0, STREAM_MAX)));
        file.seekg(place.offset);
        if (data.size() < HEAD || !file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
            return nullptr;
        }
        const uint32_t channels = Read32(&data[4]), end = Read32(&data[8]);
        const uint32_t sizes[2] = {Read32(&data[0x10]), Read32(&data[0x14])};
        if (data[0] != 2 || channels < 1 || channels > 2 || end == 0 || sizes[0] > data.size()) {
            return nullptr;
        }
        std::unique_ptr<Stream> stream(new Stream);
        stream->m_Rate = static_cast<double>(static_cast<uint16_t>(Read16(&data[2]))) / 48000.0;
        stream->m_Gain = gain / 32768.0f;
        for (uint32_t i = 0; i < channels; i++) {
            const size_t begin = HEAD + (i == 0 ? 0 : (static_cast<size_t>(sizes[0]) + 31) / 32 * 32);
            const size_t size = std::min<size_t>(end, begin < data.size() ? data.size() - begin : 0);
            Decode(&data[0x5c + 0x60 * i], &data[0] + begin, size, &stream->m_Samples[i]);
        }
        if (channels == 1) {
            stream->m_Samples[1] = stream->m_Samples[0];
        }
        stream->m_Count = static_cast<int64_t>(std::min(stream->m_Samples[0].size(), stream->m_Samples[1].size()));
        return stream->m_Count > 0 && stream->m_Rate > 0.0 ? std::move(stream) : nullptr;
    }

    /** Where it goes on from at its end, in frames of 48000 a second; false: it ends. */
    static bool GetLoop(const Place& place, int64_t* start, int64_t* end) {
        std::ifstream file(stdfs::u8path(place.path), std::ios::binary);
        uint8_t head[16];
        file.seekg(place.offset);
        if (!file.read(reinterpret_cast<char*>(head), sizeof(head)) || Read32(&head[12]) == 0xffffffff) {
            return false;
        }
        const double rate = static_cast<uint16_t>(Read16(&head[2]));
        if (rate <= 0.0) {
            return false;
        }
        *start = static_cast<int64_t>(Read32(&head[12]) / 8 * 14 * 48000.0 / rate);
        *end = static_cast<int64_t>(Read32(&head[8]) / 8 * 14 * 48000.0 / rate);
        return true;
    }

    int Read(float (*out)[2], int count) override {
        int done = 0;
        for (; done < count && m_Frame < GetLength(); done++, m_Frame++) {
            const double at = static_cast<double>(m_Frame) * m_Rate;
            const int64_t i = static_cast<int64_t>(at);
            const float t = static_cast<float>(at - static_cast<double>(i));
            for (int c = 0; c < 2; c++) {
                // (a curve through the four samples round it)
                const float a = Get(c, i - 1), b = Get(c, i), d = Get(c, i + 1), e = Get(c, i + 2);
                out[done][c] = m_Gain * (b + 0.5f * t * (d - a + t * (2.0f * a - 5.0f * b + 4.0f * d - e + t * (3.0f * (b - d) + e - a))));
            }
        }
        return done;
    }
    bool Seek(int64_t frame) override {
        if (frame < 0 || frame > GetLength()) {
            return false;
        }
        m_Frame = frame;
        return true;
    }
    int64_t GetLength() const override { return static_cast<int64_t>(static_cast<double>(m_Count) / m_Rate); }

private:
    static constexpr size_t HEAD = 0x100;

    float Get(int channel, int64_t sample) const { return m_Samples[channel][static_cast<size_t>(std::clamp<int64_t>(sample, 0, m_Count - 1))]; }

    static void Decode(const uint8_t* factors, const uint8_t* data, size_t size, std::vector<int16_t>* out) {
        int32_t last = 0, before = 0;
        out->reserve(size / 8 * 14);
        for (size_t at = 0; at + 8 <= size; at += 8) {
            const int pair = data[at] >> 4 & 7, shift = data[at] & 15;
            const int32_t first = Read16(factors + 4 * pair), second = Read16(factors + 4 * pair + 2);
            for (int i = 0; i < 14; i++) {
                const int nibble = data[at + 1 + static_cast<size_t>(i) / 2] >> (i % 2 == 0 ? 4 : 0) & 15;
                const int32_t step = (nibble >= 8 ? nibble - 16 : nibble) * (1 << shift);
                const int32_t sample = std::clamp((step * 2048 + 1024 + first * last + second * before) >> 11, -32768, 32767);
                before = last;
                last = sample;
                out->push_back(static_cast<int16_t>(sample));
            }
        }
    }

    std::vector<int16_t> m_Samples[2];
    int64_t m_Count = 0, m_Frame = 0;
    double m_Rate = 1.0;
    float m_Gain = 1.0f;
};

enum { OFF, EVERYWHERE, HALF_THE_AREAS };

int GetWhere() {
    static const int* s_Setting = nullptr;
    if (s_Setting == nullptr) {
        s_Setting = portSettingsDeclare("gc_music", EVERYWHERE, OFF, HALF_THE_AREAS);
    }
    return s_Setting != nullptr ? *s_Setting : OFF;
}

/** Whether an area keeps this game's music when it is mixed by area: the same areas as with Paper Mario 64's (pm64_music_pc.c). */
bool KeepsOwn(const std::string& map) {
    static const char* const AREAS[] = {"gor", "tik", "hei", "gon", "win", "tou", "usu", "jin", "dou", "rsh", "pik", "moo", "las", "aji", "bom", "jon"};
    return map.empty() || std::any_of(std::begin(AREAS), std::end(AREAS), [&map](const char* area) { return map.compare(0, 3, area) == 0; });
}

bool Find(const std::string& stream, audio::MusicReplacement* replacement) {
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        ReadKept();
        if (s_Tracks.empty() || GetWhere() == OFF) {
            return false;
        }
    }
    if (GetWhere() == HALF_THE_AREAS && (pouch::g_PouchData == nullptr || KeepsOwn(pouch::g_PouchData->mapName.c_str()))) {
        return false;
    }
    const size_t slash = stream.find_last_of("/\\");
    std::string name = stream.substr(slash == std::string::npos ? 0 : slash + 1);
    name = name.substr(0, name.find('.'));
    if (name.size() > 5 && name.compare(name.size() - 5, 5, "_opus") == 0) {
        name.resize(name.size() - 5);
    }
    // A battle's opening and its music start together here. The disc's song takes the place of the second, and the first is quiet.
    bool isOpening = false;
    for (const char* tail : {"_Intro_Enemy", "_Intro_Mario", "_Intro", "_intro_enemy", "_intro_mario", "_intro"}) {
        const size_t length = strlen(tail);
        if (!isOpening && name.compare(0, 8, "BGM_BTL_") == 0 && name.size() > length && name.compare(name.size() - length, length, tail) == 0) {
            name.resize(name.size() - length);
            isOpening = true;
        }
    }
    const char* const track = name.compare(0, 4, "BGM_") == 0 && pouch::g_PouchData != nullptr ? GetTrackOf(name, pouch::g_PouchData->mapName.c_str()) : nullptr;
    int volume = 0;
    const char* const file = track != nullptr ? portGcMusicFile(track, &volume) : nullptr;
    const std::lock_guard<std::mutex> lock(s_Lock);
    const auto found = file != nullptr ? s_Tracks.find(file) : s_Tracks.end();
    if (found == s_Tracks.end()) {
        return false;
    }
    if (isOpening) {
        replacement->path = "silence:";  // (linked_music.cpp's)
        replacement->loopStart = replacement->loopEnd = 0;
        return true;
    }
    replacement->path = PREFIX + std::to_string(volume) + ":" + file;
    replacement->loopStart = replacement->loopEnd = 0;
    Stream::GetLoop(found->second, &replacement->loopStart, &replacement->loopEnd);
    printf("[gc music] %s (%s): %s\n", name.c_str(), track, file);
    return true;
}

std::unique_ptr<audio::MusicFile> Open(const std::string& path) {
    const size_t colon = path.find(':', strlen(PREFIX));
    if (colon == std::string::npos) {
        return nullptr;
    }
    Place place;
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        const auto found = s_Tracks.find(path.substr(colon + 1));
        if (found == s_Tracks.end()) {
            return nullptr;
        }
        place = found->second;
    }
    // (the disc's own balance of its tracks, about 90 being the usual)
    const float gain = std::clamp(static_cast<float>(atoi(path.c_str() + strlen(PREFIX))) / 90.0f, 0.3f, 1.4f);
    return Stream::Open(place, gain);
}

const bool s_IsAdded = [] {
    audio::AddMusicOpener(PREFIX, Open);
    audio::AddMusicFinder(Find);
    static const char* const WHERE[] = {"Off", "Everywhere", "In about half the areas"};
    portSettingsDeclare("gc_music", EVERYWHERE, OFF, HALF_THE_AREAS);
    portSettingsAddChoice("Audio", "GameCube music",
                          "The GameCube game's own music, from your linked disc of it, wherever this game plays the same piece. In about half "
                          "the areas: the rest keep this game's.",
                          0, "gc_music", WHERE, 3,
                          "gamecube music original soundtrack old disc nostalgic");
    portSettingsSetShown("gc_music", [] { return GetGameCubeTracks() > 0 ? 1 : 0; });
    return true;
}();

/** A change of the switch or of the disc is heard now. */
features::EachFrame s_Frame([] {
    static int s_Last = -1;
    const int now = GetWhere() != OFF ? GetGameCubeTracks() * 2 + (GetWhere() == HALF_THE_AREAS) : 0;
    if (s_Last >= 0 && now != s_Last) {
        RestartMusic();
    }
    s_Last = now;
});

}  // namespace

std::string GetGameCubeSource() {
    const std::lock_guard<std::mutex> lock(s_Lock);
    ReadKept();
    return s_Source;
}

int GetGameCubeTracks() {
    const std::lock_guard<std::mutex> lock(s_Lock);
    ReadKept();
    return static_cast<int>(s_Tracks.size());
}

bool LinkGameCube(const std::string& path, std::string* error) {
    Tracks tracks;
    if (!ReadSource(path, &tracks)) {
        *error = "This isn't a disc of the GameCube game: pick its image (.iso or .gcm) or the folder with its files.";
        return false;
    }
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_IsRead = true;
    s_Source = path;
    s_Tracks = tracks;
    features::WriteLines(FILE_NAME, {path});
    return true;
}

void UnlinkGameCube() {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_IsRead = true;
    s_Source.clear();
    s_Tracks.clear();
    features::WriteLines(FILE_NAME, {});
}

}  // namespace linked
