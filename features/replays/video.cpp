// The main thread takes the pictures and has the sound mixed; another one turns both into the video. Each step of the game is one
// picture, and the sound goes on by one step with it: nothing is left out however slow the computer is, as the game waits for the
// writer, and a replay is always the same steps.
#include "video.h"

#include <stdint.h>
#include <stdio.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "pce/audio.h"
#include "pce/gfx.h"
#include "tool_kit/capture.h"
#include "tool_kit/video.h"

namespace pce {
namespace replays {
namespace {

const int PICTURES = 30;  // a second
const size_t WAITING_MAX = 8;  // pictures; when the writer is behind, the game waits for it
const int64_t SOUND_PER_PICTURE = tools::VideoWriter::SOUND_RATE / PICTURES;
const int BLOCKS_THIRDS = tools::VideoWriter::SOUND_RATE * 3 / PICTURES / audio::BLOCK_FRAMES;  // of sound in three pictures

struct Shot {
    int64_t number;
    gfx::Picture picture;
};

/** What the threads share. It is never deleted: they may still run while the program ends. */
struct Shared {
    std::mutex mutex;
    std::condition_variable news;
    std::deque<Shot> shots;
    std::deque<int16_t> sound;
    bool isEnding = false;
};
Shared& Get() {
    static Shared* s_Shared = new Shared;
    return *s_Shared;
}

std::atomic<bool> s_IsWriting{false};
std::atomic<int> s_Result{VIDEO_NOTHING};
bool s_IsFilming = false;
int64_t s_Count = 0;
int s_Blocks = 0;  // of sound, until now

void Listen(const int16_t* samples, int frames) {
    Shared& shared = Get();
    std::lock_guard<std::mutex> lock(shared.mutex);
    shared.sound.insert(shared.sound.end(), samples, samples + frames * 2);
}

/** Writes the picture up to number `end`, and the sound that belongs to it. */
bool WriteUntil(tools::VideoWriter* video, const std::vector<uint8_t>& picture, int64_t end, int64_t* count) {
    std::vector<int16_t> sound;
    for (; *count < end; ++*count) {
        {
            Shared& shared = Get();
            std::lock_guard<std::mutex> lock(shared.mutex);
            const size_t size = std::min(shared.sound.size(), static_cast<size_t>(SOUND_PER_PICTURE * 2));
            sound.assign(shared.sound.begin(), shared.sound.begin() + static_cast<ptrdiff_t>(size));
            shared.sound.erase(shared.sound.begin(), shared.sound.begin() + static_cast<ptrdiff_t>(size));
        }
        if (!video->writePicture(picture.data()) || (!sound.empty() && !video->writeSound(sound.data(), static_cast<int>(sound.size() / 2)))) {
            return false;
        }
    }
    return true;
}

bool Write(const std::string& path, int width, int height) {
    const std::unique_ptr<tools::VideoWriter> video = tools::MakeVideoWriter(path, width, height, PICTURES);
    Shared& shared = Get();
    std::vector<uint8_t> shown(static_cast<size_t>(width) * static_cast<size_t>(height) * 3 / 2);
    int64_t count = 0;
    bool isGood = video != nullptr, hasPicture = false;
    for (;;) {
        Shot shot;
        {
            std::unique_lock<std::mutex> lock(shared.mutex);
            shared.news.wait(lock, [&shared] { return shared.isEnding || !shared.shots.empty(); });
            if (shared.shots.empty()) {
                break;
            }
            shot = std::move(shared.shots.front());
            shared.shots.pop_front();
        }
        shared.news.notify_all();
        if (!isGood) {
            continue;  // until the end is asked for
        }
        if (hasPicture) {
            isGood = WriteUntil(video.get(), shown, shot.number, &count);
        }
        tools::ConvertPicture(shot.picture, width, height, shown.data());
        hasPicture = true;
    }
    return isGood && hasPicture && WriteUntil(video.get(), shown, count + 1, &count) && video->finish();
}

}  // namespace

bool StartVideo(const std::string& path, int height) {
    if (s_IsWriting) {
        return false;
    }
    s_IsWriting = true;
    Shared& shared = Get();
    {
        std::lock_guard<std::mutex> lock(shared.mutex);
        shared.shots.clear();
        shared.sound.clear();
        shared.isEnding = false;
    }
    s_IsFilming = true;
    s_Count = 0;
    s_Blocks = 0;
    audio::SetFilmed(true);
    tools::AddSoundListener(Listen);
    std::thread([path, height] {
        const bool isSaved = Write(path, height * 16 / 9, height);
        fprintf(stderr, "[replay] video %s\n", isSaved ? "saved" : "failed");
        s_Result = isSaved ? VIDEO_SAVED : VIDEO_FAILED;
        s_IsWriting = false;
    }).detach();
    return true;
}

bool IsVideoBusy() { return s_IsWriting; }

void AddVideoFrame() {
    Shared& shared = Get();
    if (!s_IsFilming) {
        return;
    }
    {
        std::unique_lock<std::mutex> lock(shared.mutex);
        shared.news.wait_for(lock, std::chrono::seconds(10), [&shared] { return shared.shots.size() < WAITING_MAX; });
    }
    Shot shot;
    shot.number = s_Count++;
    const int blocks = static_cast<int>(s_Count * BLOCKS_THIRDS / 3);
    audio::MixBlocks(blocks - s_Blocks);
    s_Blocks = blocks;
    if (!gfx::CaptureScreen(&shot.picture) || shot.picture.width <= 0 || shot.picture.height <= 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(shared.mutex);
    shared.shots.push_back(std::move(shot));
    shared.news.notify_all();
}

void StopVideo() {
    if (!s_IsFilming) {
        return;
    }
    s_IsFilming = false;
    audio::SetFilmed(false);
    tools::RemoveSoundListener(Listen);
    Shared& shared = Get();
    std::lock_guard<std::mutex> lock(shared.mutex);
    shared.isEnding = true;
    shared.news.notify_one();
}

VideoResult TakeVideoResult() { return static_cast<VideoResult>(s_Result.exchange(VIDEO_NOTHING)); }

}  // namespace replays
}  // namespace pce
