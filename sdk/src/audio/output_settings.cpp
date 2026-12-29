// What the player has chosen for the sound output (pce/audio.h) and for the music (pce/music.h), kept between the features,
// the mixer and the host.

#include <string.h>

#include <atomic>
#include <mutex>
#include <utility>
#include <vector>

#include "pce/audio.h"
#include "pce/music.h"
#include "pce/testing.h"

namespace pce {
namespace audio {
namespace {

std::atomic<bool> s_IsMuted{false}, s_IsMutedInBackground{false};
std::atomic<float> s_Loudness{1.0f};
std::atomic<Speakers> s_Speakers{Speakers_Device};
std::atomic<std::unique_ptr<MusicFile> (*)(const std::string&)> s_Open{nullptr};
std::atomic<std::shared_ptr<const SoundReplacement> (*)(const char*)> s_FindSound{nullptr};

struct Finder {
    std::mutex mutex;
    std::function<bool(const std::string&, MusicReplacement*)> find;
    std::vector<std::function<bool(const std::string&, MusicReplacement*)>> others;
    std::vector<std::pair<const char*, std::unique_ptr<MusicFile> (*)(const std::string&)>> openers;
};
Finder& GetFinder() {
    static Finder* finder = new Finder;
    return *finder;
}

}  // namespace

void SetMuted(bool isMuted) { s_IsMuted = isMuted; }
bool IsMuted() { return s_IsMuted; }
void SetLoudness(float loudness) { s_Loudness = loudness; }
float GetLoudness() { return s_Loudness; }
void SetMutedInBackground(bool isMuted) { s_IsMutedInBackground = isMuted; }
bool IsMutedInBackground() { return s_IsMutedInBackground; }
void SetSpeakers(Speakers speakers) { s_Speakers = speakers; }
Speakers GetSpeakers() { return s_Speakers; }

void SetMusicFinder(std::function<bool(const std::string&, MusicReplacement*)> find) {
    std::lock_guard<std::mutex> lock(GetFinder().mutex);
    GetFinder().find = std::move(find);
}

void AddMusicFinder(std::function<bool(const std::string&, MusicReplacement*)> find) {
    std::lock_guard<std::mutex> lock(GetFinder().mutex);
    GetFinder().others.push_back(std::move(find));
}

void SetSoundFinder(std::shared_ptr<const SoundReplacement> (*find)(const char* name)) { s_FindSound = find; }

std::shared_ptr<const SoundReplacement> FindSound(const char* name) {
    const auto find = s_FindSound.load();
    return find != nullptr && name != nullptr ? find(name) : nullptr;
}

bool FindMusic(const std::string& stream, MusicReplacement* replacement) {
    std::lock_guard<std::mutex> lock(GetFinder().mutex);
    bool isFound = GetFinder().find && GetFinder().find(stream, replacement);
    for (size_t i = 0; !isFound && i < GetFinder().others.size(); i++) {
        isFound = GetFinder().others[i](stream, replacement);
    }
    testing::Say("stream", std::u16string(stream.begin(), stream.end()) + (isFound ? u" replaced" : u""));
    return isFound;
}

void SetMusicOpener(std::unique_ptr<MusicFile> (*open)(const std::string& path)) { s_Open = open; }

void AddMusicOpener(const char* prefix, std::unique_ptr<MusicFile> (*open)(const std::string& path)) {
    std::lock_guard<std::mutex> lock(GetFinder().mutex);
    GetFinder().openers.emplace_back(prefix, open);
}

std::unique_ptr<MusicFile> OpenMusicFile(const std::string& path) {
    std::unique_ptr<MusicFile> (*reader)(const std::string&) = nullptr;
    {
        std::lock_guard<std::mutex> lock(GetFinder().mutex);
        for (const auto& opener : GetFinder().openers) {
            if (strncmp(path.c_str(), opener.first, strlen(opener.first)) == 0) {
                reader = opener.second;
            }
        }
    }
    if (reader != nullptr) {
        return reader(path);
    }
    const auto open = s_Open.load();
    return open != nullptr ? open(path) : nullptr;
}

}  // namespace audio
}  // namespace pce
