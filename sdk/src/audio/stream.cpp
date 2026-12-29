#include "stream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>

#include "nn/fs/fs_File.h"
#include "nn/os/os_Thread.h"
#include "opus.h"
#include "pce/music.h"

namespace pce {
namespace snd {

namespace {

const int STREAM_COUNT = 24;
const int RING_FRAMES = 1 << 15;         // about 0.7 s
const int READY_FRAMES = 48000 / 10;     // decoded before a stream may begin
const int PACKET_FRAMES_MAX = 5760;      // 120 ms, the longest an Opus packet can be
const int PRE_ROLL_PACKETS = 4;          // decoded and dropped before a loop's start, for the decoder to settle
// The files go on for a tenth of a second after the loop's end, with what follows its start. The two never fit exactly, as
// the codec loses a little: over these frames the one gives way to the other.
const int JOIN_FRAMES = 120;
const int FILE_WINDOW = 0x10000;
const int OPEN_READ = 1;

enum StreamState { STREAM_FREE, STREAM_OPENING, STREAM_RUNNING, STREAM_ENDED, STREAM_CLOSING };

struct Stream {
    std::atomic<int> state;
    std::atomic<bool> bad;
    char path[0x200];
    bool loop;
    int64_t loopStart, loopEnd, offset;
    std::string musicPath;
    int64_t musicLoopStart, musicLoopEnd;
    bool loopsAtAll;  // as the game has it, whatever its loop points are

    // The ring between the threads: `written` and `read` only grow.
    float (*ring)[2];
    std::atomic<uint32_t> written, read;
    std::atomic<int> channels;

    // The reading thread's.
    std::unique_ptr<audio::MusicFile> music;
    nn::fs::FileHandle file;
    bool isOpen;
    uint64_t fileSize;
    OpusFile opus;
    OpusDecoder* decoder;
    uint8_t* window;
    uint64_t windowStart;
    size_t windowSize;
    uint64_t packet;      // where the next packet is
    int64_t next;         // the frame its first sample is, before the pre-skip is taken off
    int64_t wanted;       // the next frame that goes to the ring
    uint64_t loopPacket;  // the packet to go back to for the loop, and its first frame
    int64_t loopPacketFrame;
    float tail[JOIN_FRAMES][2];  // what comes after the loop's end
    int tailCount, tailUsed;
};
Stream s_Streams[STREAM_COUNT];
std::atomic<uint32_t> s_Underruns;

// Bytes of the file by way of a window that is read in one piece.
const uint8_t* FileBytes(Stream* s, uint64_t offset, size_t size) {
    if (offset >= s->windowStart && offset + size <= s->windowStart + s->windowSize) {
        return s->window + (offset - s->windowStart);
    }
    if (offset + size > s->fileSize || size > FILE_WINDOW) {
        return nullptr;
    }
    size_t count = s->fileSize - offset < FILE_WINDOW ? static_cast<size_t>(s->fileSize - offset) : FILE_WINDOW;
    s->windowSize = 0;
    if (nn::fs::ReadFile(s->file, static_cast<int64_t>(offset), s->window, count).IsFailure()) {
        return nullptr;
    }
    s->windowStart = offset;
    s->windowSize = count;
    return s->window;
}

// The size of the packet at `at`, 0 when there is none.
uint32_t PacketSize(Stream* s, uint64_t at) {
    if (at + OPUS_PACKET_HEADER > s->opus.end) {
        return 0;
    }
    const uint8_t* b = FileBytes(s, at, OPUS_PACKET_HEADER);
    if (b == nullptr) {
        return 0;
    }
    uint32_t size = static_cast<uint32_t>(b[0]) << 24 | b[1] << 16 | b[2] << 8 | b[3];
    return size <= OPUS_PACKET_MAX && at + OPUS_PACKET_HEADER + size <= s->opus.end ? size : 0;
}

int PacketFrames(const uint8_t* packet, uint32_t size) {
    int frames = opus_packet_get_nb_samples(packet, static_cast<opus_int32>(size), 48000);
    return frames > 0 && frames <= PACKET_FRAMES_MAX ? frames : 0;
}

// Remembers the packet to go back to, as the packets go by.
void NoteLoopPacket(Stream* s, int frames) {
    int64_t begin = s->loopStart + s->opus.preSkip - PRE_ROLL_PACKETS * static_cast<int64_t>(frames);
    if (s->loop && s->next <= (begin > 0 ? begin : 0)) {
        s->loopPacket = s->packet;
        s->loopPacketFrame = s->next;
    }
}

// Goes to the packets around frame `frame`, without decoding.
bool SkipTo(Stream* s, int64_t frame) {
    while (true) {
        uint32_t size = PacketSize(s, s->packet);
        const uint8_t* data = size != 0 ? FileBytes(s, s->packet + OPUS_PACKET_HEADER, size) : nullptr;
        int frames = data != nullptr ? PacketFrames(data, size) : 0;
        if (frames == 0) {
            return false;
        }
        NoteLoopPacket(s, frames);
        if (s->next + (PRE_ROLL_PACKETS + 1) * static_cast<int64_t>(frames) > frame + s->opus.preSkip) {
            return true;
        }
        s->packet += OPUS_PACKET_HEADER + size;
        s->next += frames;
    }
}

/** Opens the player's file. False: it can't be read, and the game's stream plays. */
bool OpenMusic(Stream* s) {
    s->music = audio::OpenMusicFile(s->musicPath);
    if (s->music == nullptr) {
        fprintf(stderr, "[audio] can't read %s\n", s->musicPath.c_str());
        return false;
    }
    s->loop = s->loopsAtAll;
    s->loopStart = s->musicLoopStart;
    s->loopEnd = s->musicLoopEnd;
    const int64_t length = s->music->GetLength();
    if (s->loopEnd <= 0 || (length > 0 && s->loopEnd > length)) {
        s->loopEnd = length > 0 ? length : INT64_MAX;
    }
    if (s->loopStart >= s->loopEnd) {
        s->loopStart = 0;
    }
    s->channels = 2;
    s->tailCount = s->tailUsed = 0;
    s->wanted = s->offset;
    if (s->loop && s->wanted >= s->loopEnd) {
        s->wanted = s->loopStart + (s->wanted - s->loopStart) % (s->loopEnd - s->loopStart);
    }
    if (s->wanted != 0 && !s->music->Seek(s->wanted)) {
        s->wanted = 0;
    }
    return true;
}

/** Decodes a piece of the player's file into the ring. False when it is over. */
bool DecodeMusic(Stream* s) {
    static float s_Frames[PACKET_FRAMES_MAX / 2][2];
    int64_t count = PACKET_FRAMES_MAX / 2;
    if (s->loop && s->loopEnd - s->wanted < count) {
        count = s->loopEnd - s->wanted;
    }
    const int got = count > 0 ? s->music->Read(s_Frames, static_cast<int>(count)) : 0;
    uint32_t written = s->written.load(std::memory_order_relaxed);
    for (int i = 0; i < got; i++, written++) {
        memcpy(s->ring[written % RING_FRAMES], s_Frames[i], sizeof(s_Frames[i]));
    }
    s->written.store(written, std::memory_order_release);
    s->wanted += got;
    if (got == count && !(s->loop && s->wanted >= s->loopEnd)) {
        return true;
    }
    // At the end, which can come earlier than the file says. A loop without a single frame would never end.
    if (!s->loop || s->wanted <= s->loopStart || !s->music->Seek(s->loopStart)) {
        return false;
    }
    s->wanted = s->loopStart;
    return true;
}

bool Open(Stream* s) {
    // The memory of a stream stays for the next that uses it. It does not come from the game's heaps.
    if (s->ring == nullptr) {
        s->ring = static_cast<float(*)[2]>(malloc(RING_FRAMES * sizeof(*s->ring)));
        s->window = static_cast<uint8_t*>(malloc(FILE_WINDOW));
        s->decoder = static_cast<OpusDecoder*>(malloc(opus_decoder_get_size(2)));
        if (s->ring == nullptr || s->window == nullptr || s->decoder == nullptr) {
            return false;
        }
    }
    if (!s->musicPath.empty() && OpenMusic(s)) {
        return true;
    }
    int64_t size = 0;
    if (nn::fs::OpenFile(&s->file, s->path, OPEN_READ).IsFailure()) {
        return false;
    }
    s->isOpen = true;
    if (nn::fs::GetFileSize(&size, s->file).IsFailure() || size <= 0) {
        return false;
    }
    s->fileSize = static_cast<uint64_t>(size);
    s->windowStart = s->windowSize = 0;
    uint8_t header[0x40] = {};
    Source start = Source::Memory(header, sizeof(header));
    if (nn::fs::ReadFile(s->file, 0, header, sizeof(header)).IsFailure()) {
        return false;
    }
    start.size = sizeof(header);
    if (!ReadOpusFile(start, &s->opus)) {
        return false;
    }
    // ReadOpusFile saw only the header, so it cut the end off at the header's.
    uint32_t dataSize;
    memcpy(&dataSize, header + s->opus.packets - 4, 4);
    s->opus.end = s->opus.packets + dataSize;
    s->opus.end = s->opus.end < s->fileSize ? s->opus.end : s->fileSize;
    if (opus_decoder_init(s->decoder, 48000, s->opus.channels) != OPUS_OK) {
        return false;
    }
    s->channels = s->opus.channels;
    s->packet = s->opus.packets;
    s->next = 0;
    s->loopPacket = s->packet;
    s->loopPacketFrame = 0;
    s->tailCount = s->tailUsed = 0;
    s->wanted = s->offset;
    if (s->loop && s->wanted >= s->loopEnd) {
        s->wanted = s->loopStart + (s->wanted - s->loopStart) % (s->loopEnd - s->loopStart);
    }
    return s->wanted == 0 || SkipTo(s, s->wanted);
}

void GoBack(Stream* s) {
    opus_decoder_ctl(s->decoder, OPUS_RESET_STATE);
    s->packet = s->loopPacket;
    s->next = s->loopPacketFrame;
    s->wanted = s->loopStart;
    s->tailUsed = 0;
}

// Decodes one packet into the ring. False when the stream is over.
bool DecodePacket(Stream* s) {
    if (s->music != nullptr) {
        return DecodeMusic(s);
    }
    uint32_t size = PacketSize(s, s->packet);
    const uint8_t* data = size != 0 ? FileBytes(s, s->packet + OPUS_PACKET_HEADER, size) : nullptr;
    int frames = data != nullptr ? PacketFrames(data, size) : 0;
    if (frames == 0) {
        // A file may end right at the loop's end.
        if (s->loop && s->wanted >= s->loopEnd) {
            GoBack(s);
            return true;
        }
        return false;
    }
    NoteLoopPacket(s, frames);
    // Only the reading thread decodes.
    static float s_Pcm[PACKET_FRAMES_MAX * 2];
    int channels = s->opus.channels;
    int got = opus_decode_float(s->decoder, data, static_cast<opus_int32>(size), s_Pcm, PACKET_FRAMES_MAX, 0);
    if (got != frames) {
        // Damaged: a gap of the same length.
        memset(s_Pcm, 0, sizeof(float) * frames * channels);
    }
    int64_t first = s->next - s->opus.preSkip;
    s->packet += OPUS_PACKET_HEADER + size;
    s->next += frames;

    uint32_t written = s->written.load(std::memory_order_relaxed);
    int from = s->wanted > first ? static_cast<int>(s->wanted - first < frames ? s->wanted - first : frames) : 0;
    int64_t end = s->loop ? s->loopEnd - first : frames;
    int to = end < frames ? static_cast<int>(end > 0 ? end : 0) : frames;
    for (int i = from; i < to; i++) {
        float left = s_Pcm[i * channels], right = s_Pcm[i * channels + channels - 1];
        if (s->tailUsed < s->tailCount) {
            const float* tail = s->tail[s->tailUsed++];
            float part = static_cast<float>(s->tailUsed) / (s->tailCount + 1);
            left = tail[0] + (left - tail[0]) * part;
            right = tail[1] + (right - tail[1]) * part;
        }
        float* frame = s->ring[written++ % RING_FRAMES];
        frame[0] = left;
        frame[1] = right;
        s->wanted++;
    }
    s->written.store(written, std::memory_order_release);
    if (s->loop && s->wanted >= s->loopEnd) {
        if (end >= 0) {
            s->tailCount = s->tailUsed = 0;
        }
        for (int i = to; i < frames && s->tailCount < JOIN_FRAMES; i++) {
            float* tail = s->tail[s->tailCount++];
            tail[0] = s_Pcm[i * channels];
            tail[1] = s_Pcm[i * channels + channels - 1];
        }
        // Not a second look at the end within a decoded packet: the tail is new now.
        s->tailUsed = s->tailCount;
        if (s->tailCount == JOIN_FRAMES) {
            GoBack(s);
        }
    }
    return true;
}

void Close(Stream* s) {
    s->music.reset();
    if (s->isOpen) {
        nn::fs::CloseFile(s->file);
        s->isOpen = false;
    }
}

// Does some work for each stream, the emptiest first in effect: each gets a few packets in turn. True if there is more.
bool UpdateStreams() {
    bool more = false;
    for (Stream& s : s_Streams) {
        int state = s.state;
        if (state == STREAM_CLOSING) {
            Close(&s);
            s.state = STREAM_FREE;
            continue;
        }
        if (state == STREAM_OPENING) {
            if (!Open(&s)) {
                fprintf(stderr, "[sound] cannot play the stream %s\n", s.path);
                Close(&s);
                s.bad = true;
                s.state.compare_exchange_strong(state, STREAM_ENDED);
                continue;
            }
            if (!s.state.compare_exchange_strong(state, STREAM_RUNNING)) {
                more = true;
                continue;
            }
            state = STREAM_RUNNING;
        }
        if (state != STREAM_RUNNING) {
            continue;
        }
        for (int i = 0; i < 4; i++) {
            uint32_t filled = s.written - s.read;
            if (filled > RING_FRAMES - PACKET_FRAMES_MAX) {
                break;
            }
            if (!DecodePacket(&s)) {
                Close(&s);
                s.state.compare_exchange_strong(state, STREAM_ENDED);
                break;
            }
            more |= i == 3;
        }
    }
    return more;
}

// ---- waves to load ----

struct Request {
    int slot;
    uint32_t generation;
};
const uint32_t REQUEST_COUNT = 1024;
Request s_Requests[REQUEST_COUNT];
uint32_t s_RequestFirst, s_RequestCount;
std::mutex s_RequestMutex;
std::condition_variable s_RequestEvent;

bool LoadNext() {
    Request request;
    {
        std::lock_guard<std::mutex> lock(s_RequestMutex);
        if (s_RequestCount == 0) {
            return false;
        }
        request = s_Requests[s_RequestFirst];
        s_RequestFirst = (s_RequestFirst + 1) % REQUEST_COUNT;
        s_RequestCount--;
    }
    FinishWaveLoad(request.slot, request.generation, LoadWaveOfSlot(request.slot, request.generation));
    return true;
}

// ---- threads ----

std::atomic<bool> s_Exit;
bool s_Running, s_Loads;
std::mutex s_StreamMutex;
std::condition_variable s_StreamEvent, s_StreamDone;
nn::os::ThreadType s_StreamThread, s_LoadThread;
// The decoder keeps its work on the stack.
alignas(0x1000) uint8_t s_StreamStack[0x80000];
alignas(0x1000) uint8_t s_LoadStack[0x20000];

void RunStreams(void*) {
    while (!s_Exit) {
        if (!UpdateStreams()) {
            std::unique_lock<std::mutex> lock(s_StreamMutex);
            s_StreamDone.notify_all();
            s_StreamEvent.wait_for(lock, std::chrono::milliseconds(20));
        }
    }
}

void RunLoads(void*) {
    while (!s_Exit) {
        if (!LoadNext()) {
            std::unique_lock<std::mutex> lock(s_RequestMutex);
            s_RequestEvent.wait_for(lock, std::chrono::milliseconds(200),
                                    [] { return s_RequestCount != 0 || s_Exit.load(); });
        }
    }
}

}  // namespace

int OpenStream(const StreamStart& start) {
    if (strlen(start.path) >= sizeof(Stream::path)) {
        return -1;
    }
    for (int i = 0; i < STREAM_COUNT; i++) {
        Stream& s = s_Streams[i];
        if (s.state != STREAM_FREE) {
            continue;
        }
        strcpy(s.path, start.path);
        s.musicPath = start.musicPath != nullptr ? start.musicPath : "";
        s.musicLoopStart = start.musicLoopStart;
        s.musicLoopEnd = start.musicLoopEnd;
        s.loopsAtAll = start.loop;
        s.loop = start.loop && start.loopStart >= 0 && start.loopStart < start.loopEnd;
        s.loopStart = start.loopStart;
        s.loopEnd = start.loopEnd;
        s.offset = start.offset > 0 ? start.offset : 0;
        s.written = 0;
        s.read = 0;
        s.channels = 0;
        s.bad = false;
        s.state = STREAM_OPENING;
        s_StreamEvent.notify_one();
        return i;
    }
    return -1;
}

void CloseStream(int stream) {
    if (stream >= 0) {
        s_Streams[stream].state = STREAM_CLOSING;
        s_StreamEvent.notify_one();
    }
}

bool IsStreamReady(int stream) {
    const Stream& s = s_Streams[stream];
    int state = s.state;
    return state == STREAM_ENDED || (state == STREAM_RUNNING && s.written - s.read >= READY_FRAMES);
}

bool IsStreamBad(int stream) { return s_Streams[stream].bad; }

int GetStreamChannels(int stream) { return s_Streams[stream].channels; }

int ReadStream(int stream, float* const* out, int count, bool* ended) {
    Stream& s = s_Streams[stream];
    // The state first: once it says "ended", nothing more is written.
    bool over = s.state == STREAM_ENDED;
    uint32_t read = s.read.load(std::memory_order_relaxed);
    uint32_t filled = s.written.load(std::memory_order_acquire) - read;
    int channels = s.channels;
    int got = filled < static_cast<uint32_t>(count) ? static_cast<int>(filled) : count;
    for (int i = 0; i < got; i++) {
        const float* frame = s.ring[(read + i) % RING_FRAMES];
        for (int c = 0; c < channels; c++) {
            out[c][i] = frame[c];
        }
    }
    s.read.store(read + got, std::memory_order_release);
    *ended = over && got < count;
    if (got < count && !over) {
        s_Underruns++;
    }
    return got;
}

uint32_t GetStreamUnderruns() { return s_Underruns; }

void RequestWave(int slot, uint32_t generation) {
    {
        std::lock_guard<std::mutex> lock(s_RequestMutex);
        // There is one request for each sound at most, so there is always room.
        s_Requests[(s_RequestFirst + s_RequestCount) % REQUEST_COUNT] = {slot, generation};
        s_RequestCount += s_RequestCount < REQUEST_COUNT;
    }
    s_RequestEvent.notify_one();
}

void StartReaders(bool loads) {
    if (s_Running) {
        return;
    }
    s_Exit = false;
    // Below the sound thread, above the game's own loading.
    if (nn::os::CreateThread(&s_StreamThread, RunStreams, nullptr, s_StreamStack, sizeof(s_StreamStack), 10).IsFailure()) {
        return;
    }
    nn::os::SetThreadName(&s_StreamThread, "SoundStream");
    nn::os::StartThread(&s_StreamThread);
    s_Running = true;
    s_Loads = loads && nn::os::CreateThread(&s_LoadThread, RunLoads, nullptr, s_LoadStack, sizeof(s_LoadStack), 16).IsSuccess();
    if (s_Loads) {
        nn::os::SetThreadName(&s_LoadThread, "SoundLoad");
        nn::os::StartThread(&s_LoadThread);
    }
}

void StopReaders() {
    if (!s_Running) {
        return;
    }
    s_Exit = true;
    s_StreamEvent.notify_all();
    s_RequestEvent.notify_all();
    nn::os::WaitThread(&s_StreamThread);
    nn::os::DestroyThread(&s_StreamThread);
    if (s_Loads) {
        nn::os::WaitThread(&s_LoadThread);
        nn::os::DestroyThread(&s_LoadThread);
    }
    s_Running = false;
    UpdateStreams();
}

void LoadWaves() {
    while (LoadNext()) {
    }
}

void WaitForStream(int stream) {
    const Stream& s = s_Streams[stream];
    for (int i = 0; i < 1000; i++) {
        int state = s.state;
        if (!s_Running || (state != STREAM_OPENING && state != STREAM_RUNNING) ||
            (state == STREAM_RUNNING && s.written - s.read >= READY_FRAMES)) {
            return;
        }
        std::unique_lock<std::mutex> lock(s_StreamMutex);
        s_StreamEvent.notify_all();
        s_StreamDone.wait_for(lock, std::chrono::milliseconds(2));
    }
}

void PumpReaders() {
    LoadWaves();
    while (UpdateStreams()) {
    }
}

}  // namespace snd
}  // namespace pce
