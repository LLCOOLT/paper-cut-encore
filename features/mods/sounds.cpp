// The sounds of the mods: mods/NAME/sounds/SOUND.wav (or .ogg, .opus, .mp3, .flac) plays wherever the game plays its short sound SOUND, as loud, from
// where and for as long as the game says. In which folder under "sounds" it is doesn't matter, nor do large and small letters. How a
// file is read, and which are refused, is Paper Cut's code (port/sound_pack.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "mods.h"
#include "pce/music.h"
#include "port/music_files.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "port/sound_pack.h"

/** The linked GameCube disc's sound for this one of the game's (paper_cut/disc_sounds.cpp). Null: none, or not wanted. */
std::shared_ptr<const pce::audio::SoundReplacement> pce_FindDiscSound(const char* name);

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const size_t SECONDS_MAX = 120;  // of a file that isn't a WAV
const int SAMPLE_RATE = 32000;  // of what Paper Cut's reader gives

std::string ToSmall(std::string text) {
    for (char& c : text) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return text;
}

typedef std::map<std::string, stdfs::path> Files;  // by the sounds' names in small letters

/** The files of the mods in the list `number`. Sounds may start until the very end: nothing here is destroyed. */
std::shared_ptr<const Files> GetFiles(int* number = nullptr) {
    static std::mutex* const s_Lock = new std::mutex;
    static auto* const s_Files = new std::shared_ptr<const Files>;
    static int s_Number = 0;
    std::lock_guard<std::mutex> lock(*s_Lock);
    if (s_Number != GetListNumber()) {
        s_Number = GetListNumber();
        const auto files = std::make_shared<Files>();
        for (const Mod& mod : GetMods()) {
            std::error_code error;
            const stdfs::path folder = mod.folder / "sounds";
            if (!AreModsUsed() || !mod.isOn || !stdfs::is_directory(folder, error)) {
                continue;
            }
            for (stdfs::recursive_directory_iterator it(folder, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
                std::error_code ignored;
                if (it->is_regular_file(ignored) && portMusicFileExt(it->path().filename().u8string().c_str()) >= 0) {
                    files->emplace(ToSmall(it->path().stem().u8string()), it->path());  // (the upper mod's stays)
                }
            }
        }
        if (!files->empty()) {
            fprintf(stderr, "[mods] %d sounds\n", static_cast<int>(files->size()));
        }
        *s_Files = files;
    }
    if (number != nullptr) {
        *number = s_Number;
    }
    return *s_Files;
}

/**
 * The mods' file for a sound. A mod made for the GameCube game names its files by that game's sounds ("SFX_COIN_GET1"): which of them
 * stands for which of this game's is Paper Cut's table for the remake's sounds, read the other way round.
 */
const stdfs::path* FindFile(const Files& files, const char* name) {
    const auto own = files.find(ToSmall(name));
    if (own != files.end()) {
        return &own->second;
    }
    static const auto& s_Old = *[] {
        auto* const old = new std::multimap<uint64_t, std::string>;
        for (int i = 0; i < kPortRemakeSfxPairCount; i++) {
            const char* const remake = kPortRemakeSfxPairs[i].remake;
            old->emplace(strncmp(remake, "#h", 2) == 0 ? strtoull(remake + 2, nullptr, 16) : rtNameHash(remake, strlen(remake)), ToSmall(kPortRemakeSfxPairs[i].gc));
        }
        return old;
    }();
    const auto range = files.empty() ? std::make_pair(s_Old.end(), s_Old.end()) : s_Old.equal_range(rtNameHash(name, strlen(name)));
    for (auto it = range.first; it != range.second; ++it) {
        const auto file = files.find(it->second);
        if (file != files.end()) {
            return &file->second;
        }
    }
    return nullptr;
}

void Append(std::string* bytes, uint32_t value, int size) {
    for (int i = 0; i < size; i++) {
        bytes->push_back(static_cast<char>(value >> (8 * i)));
    }
}

/** A file of another kind as the bytes of a WAV, which is what Paper Cut's reader takes; empty: it can't be read or is too long. */
std::string DecodeToWav(const stdfs::path& path) {
    PortMusicDecoder file = {};
    if (portMusicFileOpenPlain(path.u8string().c_str(), &file) == 0) {
        return std::string();
    }
    const bool isGood = file.rate >= 4000 && file.rate <= 192000;
    std::vector<short> samples;
    const size_t most = isGood ? static_cast<size_t>(file.rate) * 2 * SECONDS_MAX : 0;
    short piece[2048 * 2];
    for (int count = 1; isGood && samples.size() < most && (count = file.read(file.d, piece, 2048)) > 0;) {
        samples.insert(samples.end(), piece, piece + count * 2);
    }
    file.close(file.d);
    std::string wav;
    if (samples.empty() || samples.size() >= most) {
        return wav;
    }
    const uint32_t size = static_cast<uint32_t>(samples.size() * sizeof(short)), rate = static_cast<uint32_t>(file.rate);
    wav = "RIFF";
    Append(&wav, 36 + size, 4);
    wav += "WAVEfmt ";
    Append(&wav, 16, 4);
    Append(&wav, 1, 2);
    Append(&wav, 2, 2);
    Append(&wav, rate, 4);
    Append(&wav, rate * 4, 4);
    Append(&wav, 4, 2);
    Append(&wav, 16, 2);
    wav += "data";
    Append(&wav, size, 4);
    wav.append(reinterpret_cast<const char*>(samples.data()), size);
    return wav;
}

int HasFile(const char* name) { return FindFile(*GetFiles(), name) != nullptr; }

/** The bytes of the file, which the caller frees. */
unsigned char* ReadFile(const char* name, size_t* size) {
    const std::shared_ptr<const Files> files = GetFiles();
    const stdfs::path* const path = FindFile(*files, name);
    std::string read;
    if (path != nullptr && portMusicFileExt(path->filename().u8string().c_str()) != 0) {
        read = DecodeToWav(*path);
    } else if (path != nullptr) {
        std::ifstream file(*path, std::ios::binary);
        read.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    unsigned char* bytes = !read.empty() ? static_cast<unsigned char*>(malloc(read.size())) : nullptr;
    if (bytes != nullptr) {
        memcpy(bytes, read.data(), read.size());
        *size = read.size();
    }
    return bytes;
}

std::mutex s_HeardMutex;
std::set<std::string, std::less<>> s_Heard;

std::shared_ptr<const audio::SoundReplacement> Find(const char* name) {
    {
        std::lock_guard<std::mutex> lock(s_HeardMutex);
        if (s_Heard.find(name) == s_Heard.end()) {
            s_Heard.insert(name);
        }
    }
    if (HasFile(name) == 0) {
        return pce_FindDiscSound(name);
    }
    static std::mutex* const s_Lock = new std::mutex;
    static auto* const s_Known = new std::map<std::string, std::shared_ptr<const audio::SoundReplacement>>;
    static PortSoundPackSource s_Source = {HasFile, ReadFile, 0};
    std::lock_guard<std::mutex> lock(*s_Lock);
    int number = 0;
    GetFiles(&number);
    if (s_Source.generation != static_cast<unsigned>(number)) {
        s_Source.generation = static_cast<unsigned>(number);
        portSoundPackSetSource(&s_Source);
        s_Known->clear();
    }
    const auto known = s_Known->find(name);
    if (known != s_Known->end()) {
        return known->second;
    }
    unsigned count = 0, loopStart = 0, loopEnd = 0;
    std::shared_ptr<audio::SoundReplacement> sound;
    if (const short* samples = portSoundPackWave(name, &count, &loopStart, &loopEnd)) {
        sound = std::make_shared<audio::SoundReplacement>();
        sound->sampleRate = SAMPLE_RATE;
        sound->loopStart = loopStart;
        sound->loopEnd = loopEnd;
        for (int c = 0; c < 2; c++) {
            sound->samples[c].resize(count);
            for (unsigned i = 0; i < count; i++) {
                sound->samples[c][i] = samples[i * 2 + c];
            }
        }
        if (sound->samples[0] == sound->samples[1]) {
            sound->samples[1].clear();  // so that it comes from one place, as the game's do
        }
    }
    (*s_Known)[name] = sound;
    return sound;
}

const bool s_IsSet = (audio::SetSoundFinder(Find), true);

}  // namespace

std::vector<std::string> GetHeardSounds() {
    std::lock_guard<std::mutex> lock(s_HeardMutex);
    return std::vector<std::string>(s_Heard.begin(), s_Heard.end());
}

}  // namespace mods
}  // namespace pce
