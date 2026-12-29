// movie::, the console's library for films, whose player is the game's own (game/src/mov). The Extractor lists what is in
// the file (Paper Cut's reader, port/webm.h). A Decoder is a thread that turns samples into pictures or sound ahead of time:
// the player fills its input buffers and takes its output buffers when the events say so.
//
// A film that can't be read is one that ends at once without a picture. The game then goes on to what follows it.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <vector>

#include "codec.h"
#include "movie/Buffer.h"
#include "movie/Common.h"
#include "nn/os/os_Event.h"
#include "nn/os/os_Thread.h"
#include "os/internal.h"

namespace {

const int32_t FAILED = -1;

/** Tests: PCE_MOVIE_LOG=1 says what is played, and what it costs. */
bool IsLogged() {
    static const bool s_IsLogged = getenv("PCE_MOVIE_LOG") != nullptr;
    return s_IsLogged;
}

// What movie::Buffer's 0x40 bytes hold.
struct BufferState {
    uint8_t* base;
    size_t capacity;
    int32_t offset;
    int32_t size;
    int64_t int64Data;
    uint32_t int32Data;
    uint32_t owned;
};

}  // namespace

namespace movie {

#define STATE reinterpret_cast<BufferState*>(m_Storage)
#define CONST_STATE reinterpret_cast<const BufferState*>(m_Storage)

void SetAllocator(void* (*)(size_t, size_t, void*), void (*)(void*, void*), void* (*)(void*, size_t, void*), void*) {
    // Nothing here allocates from the game's movie heap.
}
void SetCoreMask(uint64_t) {}
int32_t GetThreadPriority() { return 16; }

Buffer::Buffer() {
    static_assert(sizeof(BufferState) <= sizeof(m_Storage), "BufferState fits");
    memset(m_Storage, 0, sizeof(m_Storage));
}

Buffer::Buffer(size_t capacity) : Buffer() {
    STATE->base = static_cast<uint8_t*>(calloc(capacity != 0 ? capacity : 1, 1));
    STATE->capacity = STATE->base != nullptr ? capacity : 0;
    STATE->size = static_cast<int32_t>(STATE->capacity);
    STATE->owned = 1;
}

Buffer::Buffer(void* base, size_t capacity) : Buffer() { SetDataAndCapacity(base, capacity); }

Buffer::Buffer(const Buffer& other) : Buffer() { *this = other; }

Buffer::~Buffer() {
    if (STATE->owned) {
        free(STATE->base);
    }
}

Buffer& Buffer::operator=(const Buffer& other) {
    if (this == &other) {
        return *this;
    }
    if (STATE->owned) {
        free(STATE->base);
    }
    memcpy(m_Storage, other.m_Storage, sizeof(m_Storage));
    // A buffer with memory of its own is copied with it.
    if (STATE->owned) {
        uint8_t* copy = static_cast<uint8_t*>(malloc(STATE->capacity != 0 ? STATE->capacity : 1));
        if (copy != nullptr) {
            memcpy(copy, STATE->base, STATE->capacity);
        } else {
            STATE->capacity = 0;
            STATE->size = 0;
        }
        STATE->base = copy;
    }
    return *this;
}

void* Buffer::Base() const { return CONST_STATE->base; }
size_t Buffer::Capacity() const { return CONST_STATE->capacity; }
int32_t Buffer::Offset() const { return CONST_STATE->offset; }
int32_t Buffer::Size() const { return CONST_STATE->size; }
void Buffer::SetRange(int32_t offset, int32_t size) {
    STATE->offset = offset;
    STATE->size = size;
}
void Buffer::SetDataAndCapacity(void* base, size_t capacity) {
    if (STATE->owned) {
        free(STATE->base);
        STATE->owned = 0;
    }
    STATE->base = static_cast<uint8_t*>(base);
    STATE->capacity = capacity;
    STATE->offset = 0;
    STATE->size = static_cast<int32_t>(capacity);
}
int64_t Buffer::GetInt64Data() const { return CONST_STATE->int64Data; }
uint32_t Buffer::GetUint32Data() const { return CONST_STATE->int32Data; }
void Buffer::SetInt64Data(int64_t value) { STATE->int64Data = value; }
void Buffer::SetInt32Data(int32_t value) { STATE->int32Data = static_cast<uint32_t>(value); }
void Buffer::SetUint32Data(uint32_t value) { STATE->int32Data = value; }

// ---- MediaData: m_Impl is the Track ----

MediaData::MediaData() : m_Impl(nullptr) {}
MediaData::~MediaData() {}

static void Describe(MediaData* data, const Track* track) {
    static_assert(sizeof(MediaData) == sizeof(void*), "MediaData is one pointer");
    memcpy(static_cast<void*>(data), &track, sizeof(track));
}
static const Track* TrackOf(const MediaData* data) {
    const Track* track;
    memcpy(&track, data, sizeof(track));
    return track;
}

bool MediaData::FindString(const char* name, const char** value) const {
    if (m_Impl == nullptr || strcmp(name, "mime") != 0) {
        return false;
    }
    switch (static_cast<const Track*>(m_Impl)->info.codec) {
    case WEBM_CODEC_VP9: *value = "video/x-vnd.on2.vp9"; break;
    case WEBM_CODEC_VORBIS: *value = "audio/vorbis"; break;
    // The game plays no other sound: that of all films but the opening is a silent Opus track.
    case WEBM_CODEC_OPUS: *value = "audio/opus"; break;
    default: *value = ""; break;
    }
    return true;
}

bool MediaData::FindInt32(const char* name, int32_t* value) const {
    if (m_Impl == nullptr) {
        return false;
    }
    const Track& track = *static_cast<const Track*>(m_Impl);
    const bool isPicture = track.info.width != 0;
    if (isPicture && strcmp(name, "width") == 0) {
        *value = track.info.width;
    } else if (isPicture && strcmp(name, "height") == 0) {
        *value = track.info.height;
    } else if (isPicture && strcmp(name, "frame-rate") == 0) {
        *value = track.frameRate;
    } else if (!isPicture && strcmp(name, "channel-count") == 0) {
        *value = track.info.channels;
    } else if (!isPicture && strcmp(name, "sample-rate") == 0) {
        *value = track.info.rate;
    } else {
        return false;
    }
    return true;
}

// ---- Extractor ----

struct Reader {
    std::mutex mutex;  // the player reads from two threads
    Webm* file = nullptr;
    std::vector<Track> tracks;
    std::vector<bool> isSelected;
    int next = 0;  // the frame that Read gives

    ~Reader() { webmClose(file); }
    int TrackOfFrame(int frame) const { return file->frames[frame].video ? 0 : 1; }
    /** Goes on to the next frame of a track that somebody plays. */
    void Skip() {
        while (file != nullptr && next < file->frameCount && !isSelected[TrackOfFrame(next)]) {
            next++;
        }
    }
    bool IsAtEnd() const { return file == nullptr || next >= file->frameCount; }
};

#define READER static_cast<Reader*>(m_Impl)

/** Whether the pictures are of a kind and size that the decoder and the game's textures take. */
static bool CanShow(const WebmTrack& video) {
    const int most = 4096;
    return video.codec == WEBM_CODEC_VP9 && video.width >= 16 && video.height >= 16 && video.width <= most &&
           video.height <= most && video.width % 2 == 0 && video.height % 2 == 0;
}

Extractor::Extractor(ContainerType, CacheSize) : m_Impl(new Reader()) {}
Extractor::~Extractor() { delete READER; }
void Extractor::slot2() {}

void Extractor::SetDataSource(const void* data, int32_t size) {
    Reader* reader = READER;
    char why[80] = "no file";
    // The reader keeps memory of its own: the file's belongs to the game.
    uint8_t* copy = data != nullptr && size > 0 ? static_cast<uint8_t*>(malloc(size)) : nullptr;
    if (copy != nullptr) {
        memcpy(copy, data, size);
        reader->file = webmOpen(copy, size, why, sizeof(why));
    }
    if (reader->file != nullptr && !CanShow(reader->file->video)) {
        snprintf(why, sizeof(why), "its pictures are of another kind (%d x %d)", reader->file->video.width, reader->file->video.height);
        webmClose(reader->file);
        reader->file = nullptr;
    }
    Track video, sound;
    if (reader->file == nullptr) {
        fprintf(stderr, "[movie] a film can't be read: %s\n", why);
        // (the player needs one track, and a small size for its textures)
        video.info.codec = WEBM_CODEC_VP9;
        video.info.width = video.info.height = 16;
        video.frameRate = 30;
        video.isEmpty = true;
        reader->tracks.push_back(video);
    } else {
        const Webm& file = *reader->file;
        video.info = file.video;
        sound.info = file.audio;
        sound.info.width = 0;
        for (int i = 0; i < file.frameCount; i++) {
            Track& track = file.frames[i].video ? video : sound;
            track.largestSample = std::max<size_t>(track.largestSample, file.frames[i].size);
        }
        video.frameRate = file.durationNs > 0 ? static_cast<int>((file.videoFrames * 1000000000LL + file.durationNs / 2) / file.durationNs) : 30;
        reader->tracks.push_back(video);
        if (file.audio.number != 0) {
            reader->tracks.push_back(sound);
        }
        if (IsLogged()) {
            fprintf(stderr, "[movie] %d x %d, %d pictures, %d a second, %.1f s, sound %d (%d Hz), largest sample %zu\n", video.info.width,
                    video.info.height, file.videoFrames, video.frameRate, file.durationNs * 1e-9, sound.info.codec, sound.info.rate,
                    video.largestSample);
        }
    }
    reader->isSelected.assign(2, false);
}

int32_t Extractor::GetTrackCount(int32_t* count) {
    *count = static_cast<int32_t>(READER->tracks.size());
    return 0;
}
int32_t Extractor::GetTrackConfiguration(int32_t index, MediaData* data) {
    if (index < 0 || index >= static_cast<int32_t>(READER->tracks.size())) {
        return FAILED;
    }
    Describe(data, &READER->tracks[index]);
    return 0;
}
int32_t Extractor::SelectTrack(int32_t index) {
    std::lock_guard<std::mutex> lock(READER->mutex);
    if (index < 0 || index >= static_cast<int32_t>(READER->tracks.size())) {
        return FAILED;
    }
    READER->isSelected[index] = true;
    // Nothing was read yet: the player starts its decoders when all tracks are chosen.
    READER->next = 0;
    READER->Skip();
    return 0;
}
void Extractor::slot7() {}
int32_t Extractor::SeekTo(int64_t time) {
    std::lock_guard<std::mutex> lock(READER->mutex);
    READER->next = 0;
    READER->Skip();
    // The game only ever goes back to the start.
    while (!READER->IsAtEnd() && READER->file->frames[READER->next].timeNs / 1000 < time) {
        READER->next++;
        READER->Skip();
    }
    return 0;
}
int32_t Extractor::GetTrackIndexForAvailableData(int64_t* index) {
    std::lock_guard<std::mutex> lock(READER->mutex);
    if (READER->IsAtEnd()) {
        return FAILED;
    }
    *index = READER->TrackOfFrame(READER->next);
    return 0;
}
int32_t Extractor::Read(Buffer* buffer) {
    std::lock_guard<std::mutex> lock(READER->mutex);
    if (READER->IsAtEnd() || buffer->Base() == nullptr) {
        return FAILED;
    }
    const WebmFrame& frame = READER->file->frames[READER->next];
    const size_t size = std::min<size_t>(frame.size, buffer->Capacity());
    memcpy(buffer->Base(), frame.data, size);
    buffer->SetRange(0, static_cast<int32_t>(size));
    return 0;
}
int32_t Extractor::Advance() {
    std::lock_guard<std::mutex> lock(READER->mutex);
    if (READER->IsAtEnd()) {
        return FAILED;
    }
    READER->next++;
    READER->Skip();
    return 0;
}
int32_t Extractor::GetSampleTime(int64_t* time) {
    std::lock_guard<std::mutex> lock(READER->mutex);
    if (READER->IsAtEnd()) {
        return FAILED;
    }
    *time = READER->file->frames[READER->next].timeNs / 1000;
    return 0;
}

// ---- Decoder ----

namespace {

// A quarter of a second of pictures ahead, so that a moment without the processor isn't seen.
const int INPUT_COUNT = 4;
const int OUTPUT_COUNT = 8;
// An event that comes while the player is about to clear it would be lost: what it hasn't taken is said again.
const std::chrono::milliseconds REPEAT(20);

enum class State { FREE, OFFERED, FULL, BUSY };

/** A buffer of samples (FREE, OFFERED to the player, FULL, BUSY in the decoder) or of output (FREE, BUSY, FULL, OFFERED). */
struct Slot {
    State state = State::FREE;
    uint8_t* data = nullptr;
    size_t size = 0;
    int64_t time = 0;
    uint32_t flags = 0;
    uint64_t order = 0;
};

class Worker {
public:
    explicit Worker(bool isPictures) : m_IsPictures(isPictures) {}

    ~Worker() {
        if (m_HasThread) {
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_IsRunning = false;
                m_IsOver = true;
                m_Turn++;
            }
            m_Wake.notify_all();
            nn::os::WaitThread(&m_Thread);
            nn::os::DestroyThread(&m_Thread);
        }
        if (IsLogged() && m_Count != 0) {
            fprintf(stderr, "[movie] %s: %d samples, %.2f ms each, %.2f ms at most, %d in a hurry\n", m_IsPictures ? "pictures" : "sound", m_Count,
                    m_Spent * 1e-6 / m_Count, m_Longest * 1e-6, m_Hurried);
        }
        for (Slot& slot : m_Inputs) {
            free(slot.data);
        }
        for (Slot& slot : m_Outputs) {
            free(slot.data);
        }
    }

    void SetEvents(DecoderEvents* events) { m_Events = events; }

    void Configure(const Track* track) {
        m_Track = track;
        if (track == nullptr || track->isEmpty || m_HasThread) {
            return;
        }
        m_Codec = m_IsPictures ? MakePictures(*track) : MakeSound(*track);
        m_InputSize = std::max<size_t>(track->largestSample, 1);
        // Without a decoder the samples are taken and nothing comes of them, so that the other track still runs to its end.
        m_OutputSize = m_Codec ? m_Codec->GetOutputSize() : 0;
        bool hasMemory = true;
        for (Slot& slot : m_Inputs) {
            slot.data = static_cast<uint8_t*>(malloc(m_InputSize));
            hasMemory &= slot.data != nullptr;
        }
        for (Slot& slot : m_Outputs) {
            slot.data = m_OutputSize != 0 ? static_cast<uint8_t*>(malloc(m_OutputSize)) : nullptr;
            hasMemory &= slot.data != nullptr || m_OutputSize == 0;
        }
        if (!hasMemory) {
            m_Codec.reset();
        }
        if (!m_Codec) {
            fprintf(stderr, "[movie] no decoder for the %s\n", m_IsPictures ? "pictures" : "sound");
        }
        if (nn::os::CreateThread(&m_Thread, Run, this, m_Stack, sizeof(m_Stack), 16).IsSuccess()) {
            m_HasThread = true;
            nn::os::SetThreadName(&m_Thread, m_IsPictures ? "MoviePictures" : "MovieSound");
            nn::os::StartThread(&m_Thread);
        }
    }

    const Track* GetTrack() const { return m_Track; }

    void Start() {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_IsRunning = true;
            m_Started = pce::os::MonotonicNanoseconds();
            if (!m_HasThread) {
                AddEnd(m_Outputs[0]);
            }
        }
        m_Wake.notify_all();
        Tell();
    }

    void Stop() {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_IsRunning = false;
            m_Turn++;
        }
        m_Wake.notify_all();
    }

    /** Forgets all samples and begins again; nothing is told until Start. */
    void Flush() {
        std::unique_lock<std::mutex> lock(m_Mutex);
        m_IsRunning = false;
        m_Turn++;
        m_Wake.notify_all();
        m_Wake.wait(lock, [this] { return !m_IsBusy; });
        if (m_Codec) {
            m_Codec->Reset();
        }
        for (Slot& slot : m_Inputs) {
            slot.state = State::FREE;
        }
        for (Slot& slot : m_Outputs) {
            slot.state = State::FREE;
        }
        m_IsEnded = false;
        m_IsStarved = false;
        m_Shown = 0;
    }

    int32_t OfferInput(int32_t* index, int32_t* remaining) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (!CanTakeSamples()) {
            return FAILED;
        }
        int found = -1, left = 0;
        for (int i = 0; i < INPUT_COUNT; i++) {
            if (m_Inputs[i].state == State::FREE) {
                left += found >= 0;
                found = found < 0 ? i : found;
            }
        }
        if (found < 0) {
            return FAILED;
        }
        m_Inputs[found].state = State::OFFERED;
        *index = found;
        *remaining = left;
        return 0;
    }

    int32_t GetInput(int32_t index, Buffer* buffer) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (index < 0 || index >= INPUT_COUNT || m_Inputs[index].state != State::OFFERED || m_Inputs[index].data == nullptr) {
            return FAILED;
        }
        buffer->SetDataAndCapacity(m_Inputs[index].data, m_InputSize);
        return 0;
    }

    int32_t TakeInput(int32_t index, int32_t size, int64_t time, uint32_t flags) {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (index < 0 || index >= INPUT_COUNT || m_Inputs[index].state != State::OFFERED) {
                return FAILED;
            }
            Slot& slot = m_Inputs[index];
            slot.state = State::FULL;
            slot.size = size > 0 ? size : 0;
            slot.time = time;
            slot.flags = flags;
            slot.order = m_NextOrder++;
        }
        m_Wake.notify_all();
        return 0;
    }

    int32_t OfferOutput(int32_t* index, int64_t* time, uint32_t* flags, int32_t* remaining) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        const int found = m_IsRunning ? FindFirst(m_Outputs, OUTPUT_COUNT) : -1;
        if (found < 0) {
            return FAILED;
        }
        Slot& slot = m_Outputs[found];
        slot.state = State::OFFERED;
        *index = found;
        *time = slot.time;
        *flags = slot.flags;
        *remaining = CountOf(m_Outputs, OUTPUT_COUNT, State::FULL);
        return 0;
    }

    int32_t CopyOutput(int32_t index, Buffer* buffer) {
        const Slot* slot;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (index < 0 || index >= OUTPUT_COUNT || m_Outputs[index].state != State::OFFERED || m_Outputs[index].size == 0 ||
                buffer->Base() == nullptr) {
                return FAILED;
            }
            slot = &m_Outputs[index];
        }
        // (without the lock: nobody else touches a buffer that the player has)
        const size_t size = std::min(slot->size, buffer->Capacity());
        memcpy(buffer->Base(), slot->data, size);
        buffer->SetRange(0, static_cast<int32_t>(size));
        if (IsLogged() && m_IsPictures && m_Copied++ % 150 == 0) {
            fprintf(stderr, "[movie] picture of %.2f s, %.2f s after the start\n", slot->time * 1e-6,
                    (pce::os::MonotonicNanoseconds() - m_Started) * 1e-9);
        }
        return 0;
    }

    int32_t ReleaseOutput(int32_t index) {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (index < 0 || index >= OUTPUT_COUNT || m_Outputs[index].state != State::OFFERED) {
                return FAILED;
            }
            m_Outputs[index].state = State::FREE;
        }
        m_Wake.notify_all();
        return 0;
    }

private:
    static int CountOf(const Slot* slots, int count, State state) {
        return static_cast<int>(std::count_if(slots, slots + count, [state](const Slot& slot) { return slot.state == state; }));
    }
    /** The full one that came first. */
    static int FindFirst(const Slot* slots, int count) {
        int found = -1;
        for (int i = 0; i < count; i++) {
            if (slots[i].state == State::FULL && (found < 0 || slots[i].order < slots[found].order)) {
                found = i;
            }
        }
        return found;
    }

    /** After the end of the film no more samples are asked for: the player would answer each time with the end again. */
    bool CanTakeSamples() const { return m_IsRunning && m_HasThread && !m_IsEnded; }

    void AddEnd(Slot& slot) {
        slot.state = State::FULL;
        slot.size = 0;
        slot.time = 0;
        slot.flags = BufferFlag_EndOfStream;
        slot.order = m_NextOrder++;
    }

    /** Signals the events for what is there and not taken. Not to be called with the lock. */
    void Tell() {
        bool hasInput, hasOutput;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            hasInput = CanTakeSamples() && CountOf(m_Inputs, INPUT_COUNT, State::FREE) != 0;
            hasOutput = m_IsRunning && FindFirst(m_Outputs, OUTPUT_COUNT) >= 0;
        }
        if (m_Events != nullptr && hasInput) {
            nn::os::SignalEvent(m_Events->m_InputAvailableEvent);
        }
        if (m_Events != nullptr && hasOutput) {
            nn::os::SignalEvent(m_Events->m_OutputAvailableEvent);
        }
    }

    /** Waits for an empty output buffer; -1 if the film was stopped or begun again meanwhile. */
    int WaitForOutput(std::unique_lock<std::mutex>& lock, uint32_t turn) {
        for (;;) {
            if (m_Turn != turn) {
                return -1;
            }
            for (int i = 0; i < OUTPUT_COUNT; i++) {
                if (m_Outputs[i].state == State::FREE) {
                    return i;
                }
            }
            if (m_Wake.wait_for(lock, REPEAT) == std::cv_status::timeout) {
                lock.unlock();
                Tell();
                lock.lock();
            }
        }
    }

    static void Run(void* worker) { static_cast<Worker*>(worker)->Run(); }

    void Run() {
        std::unique_lock<std::mutex> lock(m_Mutex);
        while (!m_IsOver) {
            const int index = m_IsRunning ? FindFirst(m_Inputs, INPUT_COUNT) : -1;
            if (index < 0) {
                if (!m_IsRunning) {
                    m_Wake.wait(lock);
                } else if (m_Wake.wait_for(lock, REPEAT) == std::cv_status::timeout) {
                    lock.unlock();
                    Tell();
                    lock.lock();
                }
                continue;
            }
            const uint32_t turn = m_Turn;
            Slot& input = m_Inputs[index];
            if (input.flags == BufferFlag_EndOfStream) {
                if (!m_IsEnded) {
                    m_IsEnded = true;
                    const int end = WaitForOutput(lock, turn);
                    if (end < 0) {
                        continue;
                    }
                    AddEnd(m_Outputs[end]);
                }
                input.state = State::FREE;
                lock.unlock();
                Tell();
                lock.lock();
                continue;
            }
            input.state = State::BUSY;
            m_IsBusy = true;
            Decode(lock, input, turn);
            m_IsBusy = false;
            if (m_Turn == turn) {
                input.state = State::FREE;
            }
            lock.unlock();
            m_Wake.notify_all();
            Tell();
            lock.lock();
        }
    }

    /** All that comes of one sample, into output buffers. */
    void Decode(std::unique_lock<std::mutex>& lock, const Slot& input, uint32_t turn) {
        if (!m_Codec) {
            return;
        }
        // Nothing left to show, though the film runs: from then on quick pictures, until some are ahead again.
        const int ahead = OUTPUT_COUNT - CountOf(m_Outputs, OUTPUT_COUNT, State::FREE);
        m_IsStarved = m_IsPictures && m_Shown > OUTPUT_COUNT && (ahead == 0 || (m_IsStarved && ahead < OUTPUT_COUNT / 2));
        m_Hurried += m_IsStarved;
        lock.unlock();
        const int64_t start = pce::os::MonotonicNanoseconds();
        m_Codec->Take(input.data, input.size, input.time, m_IsStarved);
        int64_t spent = pce::os::MonotonicNanoseconds() - start;
        lock.lock();
        while (m_Codec->IsReady()) {
            const int index = WaitForOutput(lock, turn);
            if (index < 0) {
                return;
            }
            Slot& output = m_Outputs[index];
            output.state = State::BUSY;
            lock.unlock();
            const int64_t given = pce::os::MonotonicNanoseconds();
            output.size = m_Codec->Give(output.data, &output.time);
            spent += pce::os::MonotonicNanoseconds() - given;
            lock.lock();
            if (m_Turn != turn) {
                output.state = State::FREE;
                return;
            }
            output.flags = 0;
            output.order = m_NextOrder++;
            output.state = State::FULL;
            m_Shown++;
            lock.unlock();
            Tell();
            lock.lock();
        }
        m_Count++;
        m_Spent += spent;
        m_Longest = std::max(m_Longest, spent);
    }

    const bool m_IsPictures;
    const Track* m_Track = nullptr;
    DecoderEvents* m_Events = nullptr;
    std::unique_ptr<Codec> m_Codec;
    size_t m_InputSize = 0, m_OutputSize = 0;

    std::mutex m_Mutex;
    std::condition_variable m_Wake;
    Slot m_Inputs[INPUT_COUNT], m_Outputs[OUTPUT_COUNT];
    uint64_t m_NextOrder = 0;
    // Goes up when what is being decoded is no longer wanted.
    uint32_t m_Turn = 0;
    bool m_IsRunning = false, m_IsEnded = false, m_IsBusy = false, m_IsOver = false;
    bool m_IsStarved = false;
    int64_t m_Shown = 0;

    int m_Count = 0, m_Hurried = 0, m_Copied = 0;
    int64_t m_Started = 0;
    int64_t m_Spent = 0, m_Longest = 0;

    bool m_HasThread = false;
    nn::os::ThreadType m_Thread;
    alignas(16) uint8_t m_Stack[0x1000];  // (threads have stacks of the system here)
};

}  // namespace

#define WORKER static_cast<Worker*>(m_Impl)

Decoder::Decoder(DecoderType type, DecoderOutputFormat, DecoderMode, int32_t) : m_Impl(new Worker(type != DecoderType_AudioVorbis)) {}
Decoder::~Decoder() { delete WORKER; }
int32_t Decoder::Configure(MediaData* data) {
    WORKER->Configure(TrackOf(data));
    return 0;
}
int32_t Decoder::RegisterClientEvents(DecoderEvents* events) {
    WORKER->SetEvents(events);
    return 0;
}
int32_t Decoder::GetOutputFormat(MediaData* data) {
    Describe(data, WORKER->GetTrack());
    return 0;
}
int32_t Decoder::Start() {
    WORKER->Start();
    return 0;
}
int32_t Decoder::Stop() {
    WORKER->Stop();
    return 0;
}
void Decoder::slot7() {}
int32_t Decoder::Flush() {
    WORKER->Flush();
    return 0;
}
int32_t Decoder::DequeueInputBuffer(int32_t* index, int32_t* remaining) { return WORKER->OfferInput(index, remaining); }
int32_t Decoder::GetInputBuffer(int32_t index, Buffer* buffer) { return WORKER->GetInput(index, buffer); }
int32_t Decoder::SendInputBufferForDecode(int32_t index, int32_t, int32_t size, int64_t time, uint32_t flags) {
    return WORKER->TakeInput(index, size, time, flags);
}
int32_t Decoder::DequeueOutputBuffer(int32_t* index, int64_t* time, uint32_t* flags, int32_t* remaining) {
    return WORKER->OfferOutput(index, time, flags, remaining);
}
int32_t Decoder::GetOutputBuffer(int32_t index, Buffer* buffer) { return WORKER->CopyOutput(index, buffer); }
void Decoder::slot14() {}
int32_t Decoder::ReleaseOutputBufferIndex(int32_t index) { return WORKER->ReleaseOutput(index); }
int32_t Decoder::GetErrorStatus() { return 0; }

}  // namespace movie
